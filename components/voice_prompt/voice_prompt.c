#include "voice_prompt.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "board_pins.h"
#include "driver/uart.h"
#include "esp_log.h"

#define VOICE_PROMPT_ENABLE_UART 0
#define VOICE_PROMPT_UART_PORT   BOARD_VOICE_UART_PORT
#define VOICE_PROMPT_UART_TX_GPIO PIN_VOICE_UART_TX
#define VOICE_PROMPT_UART_RX_GPIO PIN_VOICE_UART_RX
#define VOICE_PROMPT_BAUD_RATE    BOARD_VOICE_UART_BAUD_RATE

static const char *TAG = "voice_prompt";
static bool s_uart_enabled;

static const char *mode_text(app_mode_t mode)
{
    switch (mode) {
    case APP_MODE_TEST_TONE:
        return "test tone mode";
    case APP_MODE_PASSTHROUGH:
        return "passthrough mode";
    case APP_MODE_EFFECT:
        return "effect mode";
    case APP_MODE_BYPASS:
        return "bypass mode";
    default:
        return "unknown mode";
    }
}

static const char *prompt_text(voice_prompt_id_t id)
{
    switch (id) {
    case VOICE_PROMPT_BOOT:
        return "boot complete";
    case VOICE_PROMPT_MODE_TEST_TONE:
        return "current mode: test tone mode";
    case VOICE_PROMPT_MODE_PASSTHROUGH:
        return "current mode: passthrough mode";
    case VOICE_PROMPT_MODE_EFFECT:
        return "current mode: effect mode";
    case VOICE_PROMPT_MODE_BYPASS:
        return "current mode: bypass mode";
    case VOICE_PROMPT_PARAM_CHANGED:
        return "parameter changed";
    case VOICE_PROMPT_ERROR_CODEC:
        return "codec error";
    case VOICE_PROMPT_ERROR_I2S:
        return "i2s error";
    case VOICE_PROMPT_SAVE_PRESET:
        return "preset saved";
    default:
        return "unknown prompt";
    }
}

esp_err_t voice_prompt_init(void)
{
#if VOICE_PROMPT_ENABLE_UART
    uart_config_t cfg = {
        .baud_rate = VOICE_PROMPT_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(VOICE_PROMPT_UART_PORT, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(VOICE_PROMPT_UART_PORT, VOICE_PROMPT_UART_TX_GPIO,
                                 VOICE_PROMPT_UART_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(VOICE_PROMPT_UART_PORT, 1024, 0, 0, NULL, 0));
    s_uart_enabled = true;
    ESP_LOGI(TAG, "UART voice prompt enabled on port %d", VOICE_PROMPT_UART_PORT);
#else
    s_uart_enabled = false;
    ESP_LOGI(TAG, "Voice prompt log backend enabled");
#endif
    return ESP_OK;
}

esp_err_t voice_prompt_say_text(const char *text)
{
    if (!text) {
        return ESP_ERR_INVALID_ARG;
    }

    char line[160];
    int len = snprintf(line, sizeof(line), "[VOICE] %s\n", text);
    if (len < 0) {
        return ESP_FAIL;
    }

    if (s_uart_enabled) {
#if VOICE_PROMPT_ENABLE_UART
        int written = uart_write_bytes(VOICE_PROMPT_UART_PORT, line, strlen(line));
        return written >= 0 ? ESP_OK : ESP_FAIL;
#endif
    }
    ESP_LOGI(TAG, "%s", line);
    return ESP_OK;
}

esp_err_t voice_prompt_play(voice_prompt_id_t id)
{
    return voice_prompt_say_text(prompt_text(id));
}

esp_err_t voice_prompt_say_mode(app_mode_t mode)
{
    return voice_prompt_say_text(mode_text(mode));
}

esp_err_t voice_prompt_say_param(fx_param_id_t param, float value)
{
    const fx_param_desc_t *desc = fx_param_get_desc(param);
    char text[128];
    snprintf(text, sizeof(text), "%s %.2f %s", desc->name, value, desc->unit ? desc->unit : "");
    return voice_prompt_say_text(text);
}


