#include "board_support.h"

#include <stdint.h>
#include "bsp/esp-bsp.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_codec_dev.h"

static const char *TAG = "board_support";

static bool s_display_ready;
static bool s_touch_ready;
static bool s_audio_ready;
static lv_display_t *s_display;
static void *s_touch_handle;
static esp_codec_dev_handle_t s_spk_codec;
static esp_codec_dev_handle_t s_mic_codec;

esp_err_t board_support_init_display(void)
{
    if (s_display_ready) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing ESP32-P4 Function EV Board LCD/LVGL through BSP");
    s_display = bsp_display_start();
    if (!s_display) {
        s_display_ready = false;
        ESP_LOGE(TAG, "bsp_display_start failed; UI will use log fallback");
        return ESP_FAIL;
    }

    s_display_ready = true;
    bsp_display_backlight_on();
    ESP_LOGI(TAG, "BSP display ready");
    return ESP_OK;
}

esp_codec_dev_handle_t board_support_get_speaker_codec(void)
{
    return s_spk_codec;
}

esp_codec_dev_handle_t board_support_get_mic_codec(void)
{
    return s_mic_codec;
}

esp_err_t board_support_init_touch(void)
{
    if (s_touch_ready) {
        return ESP_OK;
    }

    if (!s_display_ready) {
        ESP_LOGW(TAG, "Display is not ready; touch fallback remains disabled");
        return ESP_ERR_INVALID_STATE;
    }

    /* The Function EV Board BSP registers GT911 as the LVGL input device during
     * bsp_display_start(). Keep this flag separate so higher layers can report
     * the expected touch path without depending on private BSP handles.
     */
    s_touch_handle = NULL;
    s_touch_ready = true;
    ESP_LOGI(TAG, "BSP touch input is expected through LVGL indev registration");
    return ESP_OK;
}

esp_err_t board_support_init_audio(void)
{
    if (s_audio_ready) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing onboard ES8311 speaker/microphone codec through BSP");
    s_spk_codec = bsp_audio_codec_speaker_init();
    s_mic_codec = bsp_audio_codec_microphone_init();
    if (!s_spk_codec || !s_mic_codec) {
        s_audio_ready = false;
        ESP_LOGE(TAG, "BSP codec init failed: speaker=%p mic=%p", s_spk_codec, s_mic_codec);
        return ESP_FAIL;
    }

    /* Open codec devices with application sample rate */
    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = 16,
        .channel = 1,
        .channel_mask = 0,
        .sample_rate = 48000,
        .mclk_multiple = 256,
    };
    if (esp_codec_dev_open(s_spk_codec, &fs) != 0) {
        ESP_LOGW(TAG, "speaker codec open warning");
    }
    esp_codec_dev_set_out_vol(s_spk_codec, 80);
    if (esp_codec_dev_open(s_mic_codec, &fs) != 0) {
        ESP_LOGW(TAG, "mic codec open warning");
    }
    esp_codec_dev_set_in_gain(s_mic_codec, 30.0f);

    s_audio_ready = true;
    ESP_LOGI(TAG, "BSP ES8311 codec handles opened at %lu Hz, spk_vol=80, mic_gain=30dB", fs.sample_rate);
    return ESP_OK;
}

esp_err_t board_support_init(const board_support_config_t *config)
{
    ESP_RETURN_ON_FALSE(config != NULL, ESP_ERR_INVALID_ARG, TAG, "config is NULL");

    esp_err_t first_error = ESP_OK;
    if (config->enable_lcd) {
        esp_err_t err = board_support_init_display();
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
    }
    if (config->enable_touch) {
        esp_err_t err = board_support_init_touch();
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
    }
    if (config->enable_audio) {
        esp_err_t err = board_support_init_audio();
        if (err != ESP_OK && first_error == ESP_OK) {
            first_error = err;
        }
    }
    return first_error;
}

bool board_support_display_ready(void)
{
    return s_display_ready;
}

bool board_support_touch_ready(void)
{
    return s_touch_ready;
}

bool board_support_audio_ready(void)
{
    return s_audio_ready;
}

lv_display_t *board_support_get_lvgl_display(void)
{
    return s_display;
}

void *board_support_get_touch_handle(void)
{
    return s_touch_handle;
}

bool board_support_lvgl_lock(void)
{
    if (s_display_ready) {
        return bsp_display_lock(0);
    }
    return false;
}

void board_support_lvgl_unlock(void)
{
    if (s_display_ready) {
        bsp_display_unlock();
    }
}



