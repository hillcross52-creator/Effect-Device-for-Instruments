#pragma once

#include <stdint.h>
#include <stddef.h>
#include "driver/gpio.h"
#include "driver/i2s_types.h"
#include "esp_codec_dev.h"
#include "esp_err.h"

typedef struct {
    int i2s_port;
    uint32_t sample_rate;
    uint8_t bits_per_sample;
    uint32_t dma_frame_num;
    uint32_t dma_desc_num;
    gpio_num_t mclk_gpio;
    gpio_num_t bclk_gpio;
    gpio_num_t ws_gpio;
    gpio_num_t dout_gpio;
    gpio_num_t din_gpio;
} audio_i2s_config_t;

esp_err_t audio_i2s_init(const audio_i2s_config_t *config);
esp_err_t audio_i2s_init_with_codec(esp_codec_dev_handle_t spk, esp_codec_dev_handle_t mic);
esp_err_t audio_i2s_start(void);
esp_err_t audio_i2s_stop(void);
esp_err_t audio_i2s_read(int16_t *buffer, size_t samples, size_t *samples_read, uint32_t timeout_ms);
esp_err_t audio_i2s_write(const int16_t *buffer, size_t samples, size_t *samples_written, uint32_t timeout_ms);
