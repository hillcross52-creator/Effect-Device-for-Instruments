#pragma once

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "driver/i2s_types.h"
#include "driver/uart.h"
#include "bsp/esp-bsp.h"

/* ESP32-P4 Function EV Board is the default target board.
 * The onboard ES8311, GT911 touch and 7-inch MIPI-DSI LCD are initialized by
 * components/board_support through espressif/esp32_p4_function_ev_board BSP.
 */

#define AUDIO_USE_BSP_CODEC_INIT     1
#define AUDIO_USE_CUSTOM_I2S_STREAM  1

#define BOARD_I2C_PORT              I2C_NUM_0
#define BOARD_I2C_SDA_GPIO          GPIO_NUM_7
#define BOARD_I2C_SCL_GPIO          GPIO_NUM_8
#define BOARD_I2C_FREQ_HZ           400000

#define BOARD_ES8311_I2C_ADDR       0x18

/* TODO: For production, verify these I2S pins against the installed BSP header
 * and official Function EV Board audio examples. The codec init is handled by
 * BSP by default; these pins are only used when AUDIO_USE_CUSTOM_I2S_STREAM=1.
 */
#define BOARD_I2S_PORT              I2S_NUM_0
#define BOARD_I2S_MCLK_GPIO         BSP_I2S_MCLK
#define BOARD_I2S_BCLK_GPIO         BSP_I2S_SCLK
#define BOARD_I2S_WS_GPIO           BSP_I2S_LCLK
#define BOARD_I2S_DOUT_GPIO         BSP_I2S_DOUT
#define BOARD_I2S_DIN_GPIO          BSP_I2S_DSIN

#define BOARD_PEDAL_GPIO            GPIO_NUM_21

/* External encoder/buttons are optional. The primary Function EV Board input is
 * GT911 touch via LVGL virtual buttons.
 */
#define PIN_ENCODER_A               GPIO_NUM_NC
#define PIN_ENCODER_B               GPIO_NUM_NC
#define PIN_ENCODER_BTN             GPIO_NUM_NC
#define PIN_BUTTON_MODE             GPIO_NUM_0
#define PIN_BUTTON_BACK             GPIO_NUM_NC

#define PIN_VOICE_UART_TX           GPIO_NUM_40
#define PIN_VOICE_UART_RX           GPIO_NUM_41
#define BOARD_VOICE_UART_PORT       UART_NUM_1
#define BOARD_VOICE_UART_BAUD_RATE  115200

#define INPUT_CONTROL_ENABLE_ENCODER    0
#define INPUT_CONTROL_ENABLE_BUTTONS    1
#define INPUT_CONTROL_LONG_PRESS_MS     800
#define INPUT_CONTROL_DEBOUNCE_MS       30

