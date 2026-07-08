#pragma once

#include <stdint.h>

float dsp_clipf(float x, float min_val, float max_val);
float dsp_softclip_tanh(float x, float drive);
float dsp_hardclip(float x, float threshold);
float dsp_db_to_linear(float db);
float dsp_linear_to_db(float linear);
float dsp_one_pole_smooth(float current, float target, float coeff);
int16_t dsp_float_to_i16(float x);
float dsp_i16_to_float(int16_t x);
