#pragma once

#include "app_types.h"

const char *app_mode_to_string(app_mode_t mode);
void app_set_mode(app_mode_t mode);
app_mode_t app_get_mode(void);
void app_next_mode(void);
void app_meter_update(float input_peak, float output_peak);
app_audio_meter_t app_meter_get(void);
