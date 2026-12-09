#include "maglock.h"
#include "pins.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "maglock";
static bool s_locked = false;

void maglock_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << RELAY_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));

    /* Start unlocked (safe default). Change if you want power-on locked. */
    maglock_set_locked(false);
    ESP_LOGI(TAG, "Relay on GPIO %d (active_level=%d)", RELAY_GPIO, RELAY_ACTIVE_LEVEL);
}

void maglock_set_locked(bool locked)
{
    s_locked = locked;
    int level = locked ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL;
    gpio_set_level(RELAY_GPIO, level);
    ESP_LOGI(TAG, "%s (gpio=%d)", locked ? "LOCKED" : "UNLOCKED", level);
}

bool maglock_is_locked(void)
{
    return s_locked;
}