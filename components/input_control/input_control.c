#include "input_control.h"

#include <stdbool.h>
#include <stdint.h>
#include "board_pins.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define US_PER_MS 1000LL
#define INPUT_EVENT_QUEUE_LEN 16

typedef struct {
    gpio_num_t gpio;
    bool stable_level;
    bool raw_level;
    bool long_sent;
    int64_t changed_us;
    int64_t press_start_us;
} button_state_t;

static button_state_t s_encoder_btn = {.gpio = PIN_ENCODER_BTN};
static button_state_t s_mode_btn = {.gpio = PIN_BUTTON_MODE};
static button_state_t s_back_btn = {.gpio = PIN_BUTTON_BACK};
static uint8_t s_encoder_state;
static int8_t s_encoder_accum;
static QueueHandle_t s_event_queue;

static bool gpio_valid(gpio_num_t gpio)
{
    return gpio >= 0 && gpio < GPIO_NUM_MAX;
}

static bool read_active_low(gpio_num_t gpio)
{
    return gpio_valid(gpio) && gpio_get_level(gpio) == 0;
}

static esp_err_t configure_input(gpio_num_t gpio)
{
    if (!gpio_valid(gpio)) {
        return ESP_OK;
    }
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&cfg);
}

static void button_init_state(button_state_t *button)
{
    bool pressed = read_active_low(button->gpio);
    button->stable_level = pressed;
    button->raw_level = pressed;
    button->long_sent = false;
    button->changed_us = esp_timer_get_time();
    button->press_start_us = button->changed_us;
}

esp_err_t input_control_init(void)
{
    if (!s_event_queue) {
        s_event_queue = xQueueCreate(INPUT_EVENT_QUEUE_LEN, sizeof(input_event_t));
        if (!s_event_queue) {
            return ESP_ERR_NO_MEM;
        }
    }

#if INPUT_CONTROL_ENABLE_ENCODER
    ESP_ERROR_CHECK(configure_input(PIN_ENCODER_A));
    ESP_ERROR_CHECK(configure_input(PIN_ENCODER_B));
    ESP_ERROR_CHECK(configure_input(PIN_ENCODER_BTN));
    s_encoder_state = ((gpio_get_level(PIN_ENCODER_A) != 0) << 1) | (gpio_get_level(PIN_ENCODER_B) != 0);
    s_encoder_accum = 0;
    button_init_state(&s_encoder_btn);
#endif
#if INPUT_CONTROL_ENABLE_BUTTONS
    ESP_ERROR_CHECK(configure_input(PIN_BUTTON_MODE));
    ESP_ERROR_CHECK(configure_input(PIN_BUTTON_BACK));
    button_init_state(&s_mode_btn);
    button_init_state(&s_back_btn);
#endif
    return ESP_OK;
}

esp_err_t input_control_post_event(input_event_t event)
{
    if (event == INPUT_EVENT_NONE) {
        return ESP_OK;
    }
    if (!s_event_queue) {
        return ESP_ERR_INVALID_STATE;
    }
    return xQueueSend(s_event_queue, &event, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

static input_event_t poll_button(button_state_t *button, input_event_t short_event, input_event_t long_event)
{
    if (!gpio_valid(button->gpio)) {
        return INPUT_EVENT_NONE;
    }

    int64_t now = esp_timer_get_time();
    bool raw = read_active_low(button->gpio);
    if (raw != button->raw_level) {
        button->raw_level = raw;
        button->changed_us = now;
    }

    if ((now - button->changed_us) < (INPUT_CONTROL_DEBOUNCE_MS * US_PER_MS)) {
        return INPUT_EVENT_NONE;
    }

    if (button->stable_level != raw) {
        button->stable_level = raw;
        if (raw) {
            button->press_start_us = now;
            button->long_sent = false;
        } else if (!button->long_sent) {
            return short_event;
        }
    }

    if (button->stable_level && long_event != INPUT_EVENT_NONE && !button->long_sent &&
        (now - button->press_start_us) >= (INPUT_CONTROL_LONG_PRESS_MS * US_PER_MS)) {
        button->long_sent = true;
        return long_event;
    }
    return INPUT_EVENT_NONE;
}

static input_event_t poll_encoder_rotation(void)
{
#if INPUT_CONTROL_ENABLE_ENCODER
    static const int8_t transition_table[16] = {
        0, -1, 1, 0,
        1, 0, 0, -1,
        -1, 0, 0, 1,
        0, 1, -1, 0,
    };

    uint8_t state = ((gpio_get_level(PIN_ENCODER_A) != 0) << 1) | (gpio_get_level(PIN_ENCODER_B) != 0);
    uint8_t transition = (uint8_t)((s_encoder_state << 2) | state);
    s_encoder_state = state;
    s_encoder_accum += transition_table[transition & 0x0F];

    if (s_encoder_accum >= 4) {
        s_encoder_accum = 0;
        return INPUT_EVENT_ENCODER_CW;
    }
    if (s_encoder_accum <= -4) {
        s_encoder_accum = 0;
        return INPUT_EVENT_ENCODER_CCW;
    }
#endif
    return INPUT_EVENT_NONE;
}

input_event_t input_control_poll(void)
{
    input_event_t event = INPUT_EVENT_NONE;
    if (s_event_queue && xQueueReceive(s_event_queue, &event, 0) == pdTRUE) {
        return event;
    }

    event = poll_encoder_rotation();
    if (event != INPUT_EVENT_NONE) {
        return event;
    }
#if INPUT_CONTROL_ENABLE_ENCODER
    event = poll_button(&s_encoder_btn, INPUT_EVENT_ENCODER_PRESS, INPUT_EVENT_ENCODER_LONG_PRESS);
    if (event != INPUT_EVENT_NONE) {
        return event;
    }
#endif
#if INPUT_CONTROL_ENABLE_BUTTONS
    event = poll_button(&s_mode_btn, INPUT_EVENT_MODE_PRESS, INPUT_EVENT_NONE);
    if (event != INPUT_EVENT_NONE) {
        return event;
    }
    event = poll_button(&s_back_btn, INPUT_EVENT_BACK_PRESS, INPUT_EVENT_NONE);
    if (event != INPUT_EVENT_NONE) {
        return event;
    }
#endif
    return INPUT_EVENT_NONE;
}
