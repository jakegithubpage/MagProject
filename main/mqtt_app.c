#include "mqtt_app.h"
#include "maglock.h"
#include "pins.h"
#include "mqtt_client.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "mqtt";

/* Embedded PEMs (top-level CMake target_add_binary_data) */
extern const uint8_t device_cert_pem_start[] asm("_binary_device_cert_pem_start");
extern const uint8_t device_cert_pem_end[]   asm("_binary_device_cert_pem_end");
extern const uint8_t device_key_pem_start[]  asm("_binary_device_private_key_start");
extern const uint8_t device_key_pem_end[]    asm("_binary_device_private_key_end");
extern const uint8_t server_cert_pem_start[] asm("_binary_AmazonRootCA1_pem_start");
extern const uint8_t server_cert_pem_end[]   asm("_binary_AmazonRootCA1_pem_end");

static esp_mqtt_client_handle_t s_client = NULL;
static bool s_connected = false;

/* TODO: set to your IoT Core → Settings endpoint (hostname only) */
#define MQTT_BROKER_HOST  "azzzpzx0pjb4h-ats.iot.us-east-2.amazonaws.com"
#define MQTT_BROKER_PORT  443

static void publish_status(void)
{
    if (!s_client || !s_connected) {
        return;
    }
    char body[48];
    snprintf(body, sizeof(body), "{\"locked\":%s}",
             maglock_is_locked() ? "true" : "false");
    esp_mqtt_client_publish(s_client, MQTT_TOPIC_STATUS, body, 0, 1, 0);
    ESP_LOGI(TAG, "status %s", body);
}

static void handle_cmd(const char *data, int len)
{
    char buf[128];
    if (len >= (int)sizeof(buf)) {
        len = sizeof(buf) - 1;
    }
    memcpy(buf, data, len);
    buf[len] = '\0';
    ESP_LOGI(TAG, "cmd: %s", buf);

    if (strstr(buf, "unlock") || strstr(buf, "UNLOCK")) {
        maglock_set_locked(false);
        publish_status();
    } else if (strstr(buf, "lock") || strstr(buf, "LOCK")) {
        maglock_set_locked(true);
        publish_status();
    } else {
        ESP_LOGW(TAG, "unknown cmd");
    }
}

static void mqtt_event_handler(void *arg, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t e = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        s_connected = true;
        ESP_LOGI(TAG, "Connected");
        esp_mqtt_client_subscribe(s_client, MQTT_TOPIC_CMD, 1);
        ESP_LOGI(TAG, "Subscribed %s", MQTT_TOPIC_CMD);
        publish_status();
        break;

    case MQTT_EVENT_DISCONNECTED:
        s_connected = false;
        ESP_LOGW(TAG, "Disconnected");
        break;

    case MQTT_EVENT_DATA: {
        char topic[96] = {0};
        if (e->topic && e->topic_len > 0 && e->topic_len < (int)sizeof(topic)) {
            memcpy(topic, e->topic, e->topic_len);
            topic[e->topic_len] = '\0';
        }
        if (strcmp(topic, MQTT_TOPIC_CMD) == 0) {
            handle_cmd(e->data, e->data_len);
        }
        break;
    }

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT_EVENT_ERROR");
        break;

    default:
        break;
    }
}

void mqtt_app_start(void)
{
    static const char *alpn_protos[] = { "x-amzn-mqtt-ca", NULL };

    esp_mqtt_client_config_t cfg = {
        .broker = {
            .address = {
                .hostname = MQTT_BROKER_HOST,
                .port = MQTT_BROKER_PORT,
                .transport = MQTT_TRANSPORT_OVER_SSL,
            },
            .verification = {
                .certificate = (const char *)server_cert_pem_start,
                .certificate_len = 0,
                .alpn_protos = alpn_protos,
            },
        },
        .credentials = {
            .client_id = DEVICE_ID,
            .authentication = {
                .certificate = (const char *)device_cert_pem_start,
                .certificate_len = 0,
                .key = (const char *)device_key_pem_start,
                .key_len = 0,
            },
        },
    };

    s_client = esp_mqtt_client_init(&cfg);
    ESP_ERROR_CHECK(esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID,
                                                    mqtt_event_handler, NULL));
    ESP_ERROR_CHECK(esp_mqtt_client_start(s_client));
    ESP_LOGI(TAG, "MQTT start %s:%d client=%s",
             MQTT_BROKER_HOST, MQTT_BROKER_PORT, DEVICE_ID);
}