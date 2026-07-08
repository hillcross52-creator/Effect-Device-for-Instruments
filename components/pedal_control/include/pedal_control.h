#pragma once

#include "driver/gpio.h"
#include "esp_err.h"

typedef enum {
    PEDAL_EVENT_NONE = 0,
    PEDAL_EVENT_SHORT_PRESS,
    PEDAL_EVENT_LONG_PRESS
} pedal_event_t;

esp_err_t pedal_control_init(gpio_num_t pedal_gpio);
pedal_event_t pedal_control_poll(void);
