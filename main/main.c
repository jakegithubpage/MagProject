#include "nvs_helpers.h"
#include "wifi_manager.h"
#include "maglock.h"
#include "mqtt_app.h"
#include "pins.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <time.h>

static const char *TAG = "main";

static void wait_for_time_sync(void)
{
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();

    time_t now = 0;
    struct tm ti = {0};
    for (int i = 0; i < 30 && ti.tm_year < (2020 - 1900); i++) {
        vTaskDelay(pdMS_TO_TICKS(500));
        time(&now);
        localtime_r(&now, &ti);
    }
    ESP_LOGI(TAG, "time ready year=%d", ti.tm_year + 1900);
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_helpers_init());
    maglock_init();

    wifi_manager_start();   /* your existing portal/STA */
    wait_for_time_sync();
    mqtt_app_start();

    ESP_LOGI(TAG, "Maglock ready — cmd topic maglock/%s/cmd", DEVICE_ID);
}