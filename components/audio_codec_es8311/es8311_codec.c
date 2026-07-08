#include "es8311_codec.h"

#include <string.h>
#include "driver/i2c.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ES8311_REG_RESET        0x00
#define ES8311_REG_CLK_MANAGER1 0x01
#define ES8311_REG_CLK_MANAGER2 0x02
#define ES8311_REG_CLK_MANAGER3 0x03
#define ES8311_REG_SDPIN        0x09
#define ES8311_REG_SDPOUT       0x0A
#define ES8311_REG_SYSTEM       0x0D
#define ES8311_REG_ADC          0x14
#define ES8311_REG_ADC_GAIN     0x17
#define ES8311_REG_DAC          0x31
#define ES8311_REG_DAC_VOLUME   0x32

#define ES8311_I2C_TIMEOUT_MS   100

static const char *TAG = "es8311";

static es8311_codec_config_t s_cfg;
static bool s_installed;

static esp_err_t es8311_i2c_install(const es8311_codec_config_t *config)
{
    i2c_config_t i2c_cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = config->i2c_sda_gpio,
        .scl_io_num = config->i2c_scl_gpio,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
        .clk_flags = 0,
    };

    ESP_RETURN_ON_ERROR(i2c_param_config(config->i2c_port, &i2c_cfg), TAG, "i2c_param_config failed");
    esp_err_t err = i2c_driver_install(config->i2c_port, I2C_MODE_MASTER, 0, 0, 0);
    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "I2C driver already installed on port %d", config->i2c_port);
        return ESP_OK;
    }
    return err;
}

esp_err_t es8311_codec_write_reg(uint8_t reg, uint8_t value)
{
    ESP_RETURN_ON_FALSE(s_installed, ESP_ERR_INVALID_STATE, TAG, "codec not initialized");
    uint8_t data[2] = {reg, value};
    return i2c_master_write_to_device(s_cfg.i2c_port, s_cfg.i2c_addr, data, sizeof(data), pdMS_TO_TICKS(ES8311_I2C_TIMEOUT_MS));
}

esp_err_t es8311_codec_read_reg(uint8_t reg, uint8_t *value)
{
    ESP_RETURN_ON_FALSE(s_installed, ESP_ERR_INVALID_STATE, TAG, "codec not initialized");
    ESP_RETURN_ON_FALSE(value != NULL, ESP_ERR_INVALID_ARG, TAG, "value is NULL");
    return i2c_master_write_read_device(s_cfg.i2c_port, s_cfg.i2c_addr, &reg, 1, value, 1, pdMS_TO_TICKS(ES8311_I2C_TIMEOUT_MS));
}

static esp_err_t es8311_write_checked(uint8_t reg, uint8_t value, const char *stage)
{
    esp_err_t err = es8311_codec_write_reg(reg, value);
    ESP_RETURN_ON_ERROR(err, TAG, "%s failed: reg 0x%02x", stage, reg);
    return ESP_OK;
}

esp_err_t es8311_codec_init(const es8311_codec_config_t *config)
{
    ESP_RETURN_ON_FALSE(config != NULL, ESP_ERR_INVALID_ARG, TAG, "config is NULL");
    ESP_RETURN_ON_FALSE(config->bits_per_sample == 16 || config->bits_per_sample == 24,
                        ESP_ERR_INVALID_ARG, TAG, "unsupported bits_per_sample");

    s_cfg = *config;

    ESP_LOGI(TAG, "I2C init: port=%d sda=%d scl=%d addr=0x%02x",
             config->i2c_port, config->i2c_sda_gpio, config->i2c_scl_gpio, config->i2c_addr);
    ESP_RETURN_ON_ERROR(es8311_i2c_install(config), TAG, "I2C install failed");
    s_installed = true;

    ESP_LOGI(TAG, "Codec reset");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_RESET, 0x1F, "reset assert"), TAG, "reset assert failed");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_RESET, 0x80, "reset release"), TAG, "reset release failed");
    vTaskDelay(pdMS_TO_TICKS(20));

    ESP_LOGI(TAG, "Clock config for %lu Hz, %u-bit I2S", config->sample_rate, config->bits_per_sample);
    /*
     * TODO: Verify these values against the exact ES8311 board clock tree.
     * The sequence follows common ES8311 bring-up examples for codec slave,
     * standard I2S, MCLK supplied by ESP32-P4 I2S. Boards with a different
     * MCLK/LRCLK ratio may need CLK_MANAGER registers adjusted.
     */
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_CLK_MANAGER1, 0x30, "clock manager 1"), TAG, "clk1 failed");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_CLK_MANAGER2, 0x10, "clock manager 2"), TAG, "clk2 failed");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_CLK_MANAGER3, 0x10, "clock manager 3"), TAG, "clk3 failed");

    uint8_t i2s_word_len = (config->bits_per_sample == 24) ? 0x00 : 0x0C;
    ESP_LOGI(TAG, "I2S serial format");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_SDPIN, i2s_word_len, "ADC serial format"), TAG, "sdpin failed");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_SDPOUT, i2s_word_len, "DAC serial format"), TAG, "sdpout failed");

    ESP_LOGI(TAG, "ADC/DAC enable");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_SYSTEM, 0x00, "system power"), TAG, "system failed");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_ADC, 0x00, "ADC enable"), TAG, "adc failed");
    ESP_RETURN_ON_ERROR(es8311_write_checked(ES8311_REG_DAC, 0x00, "DAC enable"), TAG, "dac failed");

    ESP_RETURN_ON_ERROR(es8311_codec_set_input_gain(0x10), TAG, "input gain failed");
    ESP_RETURN_ON_ERROR(es8311_codec_set_output_volume(200), TAG, "volume failed");
    ESP_RETURN_ON_ERROR(es8311_codec_mute(false), TAG, "unmute failed");
    ESP_LOGI(TAG, "ES8311 init complete");
    return ESP_OK;
}

esp_err_t es8311_codec_deinit(void)
{
    if (!s_installed) {
        return ESP_OK;
    }
    (void)es8311_codec_mute(true);
    esp_err_t err = i2c_driver_delete(s_cfg.i2c_port);
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_installed = false;
    return err;
}

esp_err_t es8311_codec_set_sample_rate(uint32_t sample_rate)
{
    ESP_RETURN_ON_FALSE(sample_rate == 44100 || sample_rate == 48000,
                        ESP_ERR_NOT_SUPPORTED, TAG, "sample rate requires board-specific clock table");
    s_cfg.sample_rate = sample_rate;
    ESP_LOGI(TAG, "sample rate set request: %lu Hz; verify clock registers for this board", sample_rate);
    return ESP_OK;
}

esp_err_t es8311_codec_set_input_gain(uint8_t gain)
{
    return es8311_write_checked(ES8311_REG_ADC_GAIN, gain & 0x1F, "input gain");
}

esp_err_t es8311_codec_set_output_volume(uint8_t volume)
{
    return es8311_write_checked(ES8311_REG_DAC_VOLUME, volume, "output volume");
}

esp_err_t es8311_codec_mute(bool enable)
{
    uint8_t value = enable ? 0x20 : 0x00;
    return es8311_write_checked(ES8311_REG_DAC, value, enable ? "mute" : "unmute");
}
