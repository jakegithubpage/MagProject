#include "wifi_manager.h"
#include "nvs_helpers.h"
#include "pins.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "wifi";

#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1

static EventGroupHandle_t s_wifi_events;
static int s_retry = 0;
static const int MAX_RETRY = 8;
static httpd_handle_t s_httpd = NULL;
static bool s_sta_got_ip = false;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry < MAX_RETRY) {
            esp_wifi_connect();
            s_retry++;
            ESP_LOGW(TAG, "Retry STA %d/%d", s_retry, MAX_RETRY);
        } else {
            xEventGroupSetBits(s_wifi_events, WIFI_FAIL_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "GOT IP: " IPSTR, IP2STR(&e->ip_info.ip));
        s_retry = 0;
        s_sta_got_ip = true;
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
    }
}

static esp_err_t root_get(httpd_req_t *req)
{
    const char *html =
        "<!DOCTYPE html><html><head><meta name=viewport content=\"width=device-width,initial-scale=1\">"
        "<title>Maglock WiFi</title></head><body style=\"font-family:sans-serif;max-width:400px;margin:2em auto\">"
        "<h2>Maglock Setup</h2>"
        "<form method=POST action=/save>"
        "SSID<br><input name=ssid style=\"width:100%\"><br><br>"
        "Password<br><input name=pass type=password style=\"width:100%\"><br><br>"
        "<button type=submit>Save & Connect</button></form></body></html>";
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t save_post(httpd_req_t *req)
{
    char buf[256];
    int n = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (n <= 0) {
        return ESP_FAIL;
    }
    buf[n] = '\0';

    char ssid[64] = {0};
    char pass[64] = {0};
    /* crude parse: ssid=...&pass=... */
    char *p = strstr(buf, "ssid=");
    if (p) {
        p += 5;
        char *end = strchr(p, '&');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len >= sizeof(ssid)) {
            len = sizeof(ssid) - 1;
        }
        memcpy(ssid, p, len);
    }
    p = strstr(buf, "pass=");
    if (p) {
        p += 5;
        size_t len = strlen(p);
        if (len >= sizeof(pass)) {
            len = sizeof(pass) - 1;
        }
        memcpy(pass, p, len);
    }

    /* URL-decode + -> space (minimal) */
    for (char *c = ssid; *c; c++) {
        if (*c == '+') {
            *c = ' ';
        }
    }
    for (char *c = pass; *c; c++) {
        if (*c == '+') {
            *c = ' ';
        }
    }

    if (ssid[0] == '\0') {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID required");
        return ESP_FAIL;
    }

    nvs_save_wifi(ssid, pass);
    const char *ok =
        "<html><body><h3>Saved. Rebooting...</h3></body></html>";
    httpd_resp_send(req, ok, HTTPD_RESP_USE_STRLEN);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

static void start_portal(void)
{
    ESP_LOGI(TAG, "Starting SoftAP portal (Maglock-Setup)");

    esp_netif_create_default_wifi_ap();
    wifi_config_t ap = {0};
    strncpy((char *)ap.ap.ssid, "Maglock-Setup", sizeof(ap.ap.ssid));
    ap.ap.ssid_len = strlen("Maglock-Setup");
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 8;
    if (httpd_start(&s_httpd, &cfg) == ESP_OK) {
        httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = root_get };
        httpd_uri_t save = { .uri = "/save", .method = HTTP_POST, .handler = save_post };
        httpd_register_uri_handler(s_httpd, &root);
        httpd_register_uri_handler(s_httpd, &save);
    }
    ESP_LOGI(TAG, "Connect to WiFi 'Maglock-Setup' then open http://192.168.4.1");
}

static void start_sta(const char *ssid, const char *pass)
{
    ESP_LOGI(TAG, "STA connect SSID=%s", ssid);

    esp_netif_create_default_wifi_sta();
    wifi_config_t sta = {0};
    strncpy((char *)sta.sta.ssid, ssid, sizeof(sta.sta.ssid) - 1);
    strncpy((char *)sta.sta.password, pass, sizeof(sta.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    ESP_ERROR_CHECK(esp_wifi_start());
}

void wifi_manager_start(void)
{
    s_wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               &wifi_event_handler, NULL));

    char ssid[64] = {0};
    char pass[64] = {0};

    if (nvs_load_wifi(ssid, sizeof(ssid), pass, sizeof(pass)) == ESP_OK) {
        start_sta(ssid, pass);
        EventBits_t bits = xEventGroupWaitBits(
            s_wifi_events, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE, pdFALSE, pdMS_TO_TICKS(30000));

        if (bits & WIFI_CONNECTED_BIT) {
            ESP_LOGI(TAG, "Connected to AP");
            return;
        }
        ESP_LOGW(TAG, "STA failed — starting portal");
        esp_wifi_stop();
    } else {
        ESP_LOGW(TAG, "No Wi-Fi credentials in NVS");
    }

    start_portal();
    /* Portal path: device stays in AP until user saves and it reboots */
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}