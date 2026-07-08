#include "audio_i2s.h"

#include <string.h>
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

typedef struct {
    int16_t left;
    int16_t right;
} stereo_i16_t;

static const char *TAG = "audio_i2s";

static i2s_chan_handle_t s_tx_chan;
static i2s_chan_handle_t s_rx_chan;
static esp_codec_dev_handle_t s_codec_spk;
static esp_codec_dev_handle_t s_codec_mic;
static bool s_use_codec;
static bool s_started;
static audio_i2s_config_t s_cfg;

esp_err_t audio_i2s_init(const audio_i2s_config_t *config)
{
    ESP_RETURN_ON_FALSE(config != NULL, ESP_ERR_INVALID_ARG, TAG, "config is NULL");
    ESP_RETURN_ON_FALSE(config->bits_per_sample == 16, ESP_ERR_NOT_SUPPORTED, TAG, "first version supports 16-bit audio");

    s_cfg = *config;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(config->i2s_port, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = config->dma_desc_num;
    chan_cfg.dma_frame_num = config->dma_frame_num;
    chan_cfg.auto_clear = true;

    ESP_LOGI(TAG, "Creating I2S full-duplex channels");
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, &s_tx_chan, &s_rx_chan), TAG, "i2s_new_channel failed");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(config->sample_rate),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = config->mclk_gpio,
            .bclk = config->bclk_gpio,
            .ws = config->ws_gpio,
            .dout = config->dout_gpio,
            .din = config->din_gpio,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_tx_chan, &std_cfg), TAG, "init tx failed");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_rx_chan, &std_cfg), TAG, "init rx failed");
    ESP_LOGI(TAG, "I2S init complete: %lu Hz, %u bit, stereo bus", config->sample_rate, config->bits_per_sample);
    return ESP_OK;
}

esp_err_t audio_i2s_init_with_codec(esp_codec_dev_handle_t spk, esp_codec_dev_handle_t mic)
{
    ESP_RETURN_ON_FALSE(spk || mic, ESP_ERR_INVALID_ARG, TAG, "at least one codec handle required");
    s_codec_spk = spk;
    s_codec_mic = mic;
    s_use_codec = true;
    ESP_LOGI(TAG, "I2S codec mode: spk=%p mic=%p", spk, mic);
    return ESP_OK;
}

esp_err_t audio_i2s_start(void)
{
    if (s_use_codec) {
        s_started = true;
        return ESP_OK;
    }
    ESP_RETURN_ON_FALSE(s_tx_chan && s_rx_chan, ESP_ERR_INVALID_STATE, TAG, "I2S not initialized");
    if (s_started) {
        return ESP_OK;
    }
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_rx_chan), TAG, "enable rx failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_tx_chan), TAG, "enable tx failed");
    s_started = true;
    return ESP_OK;
}

esp_err_t audio_i2s_stop(void)
{
    if (!s_started) {
        return ESP_OK;
    }
    if (s_use_codec) {
        s_started = false;
        return ESP_OK;
    }
    ESP_RETURN_ON_ERROR(i2s_channel_disable(s_tx_chan), TAG, "disable tx failed");
    ESP_RETURN_ON_ERROR(i2s_channel_disable(s_rx_chan), TAG, "disable rx failed");
    s_started = false;
    return ESP_OK;
}

esp_err_t audio_i2s_read(int16_t *buffer, size_t samples, size_t *samples_read, uint32_t timeout_ms)
{
    ESP_RETURN_ON_FALSE(buffer != NULL, ESP_ERR_INVALID_ARG, TAG, "buffer is NULL");

    if (s_use_codec) {
        if (!s_codec_mic) {
            if (samples_read) *samples_read = 0;
            return ESP_ERR_INVALID_STATE;
        }
        int ret = esp_codec_dev_read(s_codec_mic, buffer, (int)(samples * sizeof(int16_t)));
        if (ret < 0) {
            ESP_LOGE(TAG, "codec read failed: %d", ret);
            if (samples_read) *samples_read = 0;
            return ESP_FAIL;
        }
        /* esp_codec_dev's i2s data_if read returns 0 (ESP_CODEC_DEV_OK) on success
         * instead of bytes_read — work around the library bug. */
        if (ret == 0) {
            ret = (int)(samples * sizeof(int16_t));
        }
        if (samples_read) *samples_read = (size_t)ret / sizeof(int16_t);
        static int read_log_cnt;
        if (++read_log_cnt % 100 == 1) {
            int16_t peak = 0;
            for (size_t i = 0; i < *samples_read && i < 64; i++) {
                int16_t v = buffer[i] > 0 ? buffer[i] : (int16_t)-buffer[i];
                if (v > peak) peak = v;
            }
            ESP_LOGI(TAG, "mic read: %d samples, peak=%d", (int)*samples_read, (int)peak);
        }
        return ESP_OK;
    }

    ESP_RETURN_ON_FALSE(s_rx_chan != NULL, ESP_ERR_INVALID_STATE, TAG, "rx channel not initialized");

    stereo_i16_t stereo_buf[128];
    size_t done = 0;
    while (done < samples) {
        size_t chunk = samples - done;
        if (chunk > (sizeof(stereo_buf) / sizeof(stereo_buf[0]))) {
            chunk = sizeof(stereo_buf) / sizeof(stereo_buf[0]);
        }

        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(s_rx_chan, stereo_buf, chunk * sizeof(stereo_buf[0]),
                                         &bytes_read, pdMS_TO_TICKS(timeout_ms));
        if (err != ESP_OK) {
            if (samples_read) {
                *samples_read = done;
            }
            return err;
        }

        size_t frames = bytes_read / sizeof(stereo_buf[0]);
        for (size_t i = 0; i < frames; ++i) {
            buffer[done + i] = stereo_buf[i].left;
        }
        done += frames;
        if (frames < chunk) {
            break;
        }
    }

    if (samples_read) {
        *samples_read = done;
    }
    return ESP_OK;
}

esp_err_t audio_i2s_write(const int16_t *buffer, size_t samples, size_t *samples_written, uint32_t timeout_ms)
{
    ESP_RETURN_ON_FALSE(buffer != NULL, ESP_ERR_INVALID_ARG, TAG, "buffer is NULL");

    if (s_use_codec) {
        if (!s_codec_spk) {
            if (samples_written) *samples_written = 0;
            return ESP_ERR_INVALID_STATE;
        }
        int ret = esp_codec_dev_write(s_codec_spk, (void *)buffer, (int)(samples * sizeof(int16_t)));
        if (ret < 0) {
            if (samples_written) *samples_written = 0;
            return ESP_FAIL;
        }
        /* esp_codec_dev returns 0 (ESP_CODEC_DEV_OK) on success, not bytes written */
        if (ret == 0) {
            ret = (int)(samples * sizeof(int16_t));
        }
        if (samples_written) *samples_written = (size_t)ret / sizeof(int16_t);
        return ESP_OK;
    }

    ESP_RETURN_ON_FALSE(s_tx_chan != NULL, ESP_ERR_INVALID_STATE, TAG, "tx channel not initialized");

    stereo_i16_t stereo_buf[128];
    size_t done = 0;
    while (done < samples) {
        size_t chunk = samples - done;
        if (chunk > (sizeof(stereo_buf) / sizeof(stereo_buf[0]))) {
            chunk = sizeof(stereo_buf) / sizeof(stereo_buf[0]);
        }

        for (size_t i = 0; i < chunk; ++i) {
            stereo_buf[i].left = buffer[done + i];
            stereo_buf[i].right = buffer[done + i];
        }

        size_t bytes_written = 0;
        esp_err_t err = i2s_channel_write(s_tx_chan, stereo_buf, chunk * sizeof(stereo_buf[0]),
                                          &bytes_written, pdMS_TO_TICKS(timeout_ms));
        if (err != ESP_OK) {
            if (samples_written) {
                *samples_written = done;
            }
            return err;
        }

        done += bytes_written / sizeof(stereo_buf[0]);
        if (bytes_written < chunk * sizeof(stereo_buf[0])) {
            break;
        }
    }

    if (samples_written) {
        *samples_written = done;
    }
    return ESP_OK;
}


