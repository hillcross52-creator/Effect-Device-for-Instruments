#pragma once

#include <stddef.h>
#include "app_state.h"

#define APP_SAMPLE_RATE_HZ        48000
#define APP_BITS_PER_SAMPLE       16
#define APP_AUDIO_BLOCK_SAMPLES   64
#define APP_AUDIO_TASK_STACK      8192
#define APP_AUDIO_TASK_PRIORITY   20
#define APP_AUDIO_TASK_CORE       1
#define APP_CONTROL_TASK_STACK    6144
#define APP_CONTROL_TASK_PRIORITY 8
#define APP_CONTROL_TASK_PERIOD_MS 25

#define APP_DEFAULT_MODE APP_MODE_TEST_TONE

#define APP_ENABLE_NOISE_GATE 1
#define APP_ENABLE_DRIVE      1
#define APP_ENABLE_TONE       1
#define APP_ENABLE_TREMOLO    1
#define APP_ENABLE_DELAY      1
#define APP_ENABLE_OUTPUT     1
