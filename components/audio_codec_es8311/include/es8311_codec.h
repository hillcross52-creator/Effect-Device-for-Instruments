#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_err.h"

typedef struct {
    i2c_port_t i2c_port;
    gpio_num_t i2c_sda_gpio;
    gpio_num_t i2c_scl_gpio;
    uint8_t i2c_addr;
    uint32_t sample_rate;
    uint8_t bits_per_sample;
    gpio_num_t mclk_gpio;
    gpio_num_t bclk_gpio;
    gpio_num_t ws_gpio;
    gpio_num_t dout_gpio;
    gpio_num_t din_gpio;
} es8311_codec_config_t;

esp_err_t es8311_codec_init(const es8311_codec_config_t *config);
esp_err_t es8311_codec_deinit(void);
esp_err_t es8311_codec_set_sample_rate(uint32_t sample_rate);
esp_err_t es8311_codec_set_input_gain(uint8_t gain);
esp_err_t es8311_codec_set_output_volume(uint8_t volume);
esp_err_t es8311_codec_mute(bool enable);
esp_err_t es8311_codec_write_reg(uint8_t reg, uint8_t value);
esp_err_t es8311_codec_read_reg(uint8_t reg, uint8_t *value);
