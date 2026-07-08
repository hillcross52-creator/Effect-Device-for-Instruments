#include "dsp_common.h"

#include <math.h>
#include <stdint.h>

float dsp_clipf(float x, float min_val, float max_val)
{
    if (x < min_val) {
        return min_val;
    }
    if (x > max_val) {
        return max_val;
    }
    return x;
}

float dsp_softclip_tanh(float x, float drive)
{
    drive = dsp_clipf(drive, 0.01f, 32.0f);
    return tanhf(drive * x) / tanhf(drive);
}

float dsp_hardclip(float x, float threshold)
{
    threshold = dsp_clipf(threshold, 0.01f, 1.0f);
    return dsp_clipf(x, -threshold, threshold) / threshold;
}

float dsp_db_to_linear(float db)
{
    return powf(10.0f, db / 20.0f);
}

float dsp_linear_to_db(float linear)
{
    if (linear <= 0.000001f) {
        return -120.0f;
    }
    return 20.0f * log10f(linear);
}

float dsp_one_pole_smooth(float current, float target, float coeff)
{
    coeff = dsp_clipf(coeff, 0.0f, 0.999999f);
    return current + (1.0f - coeff) * (target - current);
}

int16_t dsp_float_to_i16(float x)
{
    x = dsp_clipf(x, -1.0f, 1.0f);
    if (x >= 0.0f) {
        return (int16_t)(x * 32767.0f + 0.5f);
    }
    return (int16_t)(x * 32768.0f - 0.5f);
}

float dsp_i16_to_float(int16_t x)
{
    if (x < 0) {
        return (float)x / 32768.0f;
    }
    return (float)x / 32767.0f;
}
