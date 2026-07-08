#pragma once

typedef enum {
    APP_MODE_TEST_TONE = 0,
    APP_MODE_PASSTHROUGH,
    APP_MODE_EFFECT,
    APP_MODE_BYPASS
} app_mode_t;

typedef struct {
    float input_peak_db;
    float output_peak_db;
} app_audio_meter_t;
