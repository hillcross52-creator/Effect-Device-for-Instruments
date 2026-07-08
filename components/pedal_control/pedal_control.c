#include "pedal_control.h"

#include <stdbool.h>
#include <stdint.h>
#include "esp_timer.h"

#define PEDAL_DEBOUNCE_US       30000LL
#define PEDAL_LONG_PRESS_US     800000LL

static gpio_num_t s_gpio = GPIO_NUM_NC;
static bool s_last_raw_level = true;
static bool s_stable_level = true;
static bool s_long_sent = false;
static int64_t s_last_change_us = 0;
static int64_t s_press_start_us = 0;

esp_err_t pedal_control_init(gpio_num_t pedal_gpio)
{
    s_gpio = pedal_gpio;
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << pedal_gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&cfg);
    int level = gpio_get_level(s_gpio);
    s_last_raw_level = level != 0;
    s_stable_level = s_last_raw_level;
    s_last_change_us = esp_timer_get_time();
    return err;
}

pedal_event_t pedal_control_poll(void)
{
    if (s_gpio == GPIO_NUM_NC) {
        return PEDAL_EVENT_NONE;
    }

    int64_t now = esp_timer_get_time();
    bool raw_level = gpio_get_level(s_gpio) != 0;
    if (raw_level != s_last_raw_level) {
        s_last_raw_level = raw_level;
        s_last_change_us = now;
    }

    if ((now - s_last_change_us) < PEDAL_DEBOUNCE_US || raw_level == s_stable_level) {
        if (!s_stable_level && !s_long_sent && (now - s_press_start_us) >= PEDAL_LONG_PRESS_US) {
            s_long_sent = true;
            return PEDAL_EVENT_LONG_PRESS;
        }
        return PEDAL_EVENT_NONE;
    }

    s_stable_level = raw_level;
    if (!s_stable_level) {
        s_press_start_us = now;
        s_long_sent = false;
        return PEDAL_EVENT_NONE;
    }

    if (!s_long_sent && (now - s_press_start_us) < PEDAL_LONG_PRESS_US) {
        return PEDAL_EVENT_SHORT_PRESS;
    }
    return PEDAL_EVENT_NONE;
}
