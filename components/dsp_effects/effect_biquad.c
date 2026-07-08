#include "effect_biquad.h"

#include <math.h>
#include <string.h>
#include "dsp_common.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float clamp_freq(float sample_rate, float freq_hz)
{
    float max_freq = sample_rate * 0.45f;
    if (freq_hz < 10.0f) {
        return 10.0f;
    }
    if (freq_hz > max_freq) {
        return max_freq;
    }
    return freq_hz;
}

static void set_coeffs(effect_biquad_t *bq, float b0, float b1, float b2, float a0, float a1, float a2)
{
    if (!bq || fabsf(a0) < 0.000001f) {
        return;
    }
    bq->b0 = b0 / a0;
    bq->b1 = b1 / a0;
    bq->b2 = b2 / a0;
    bq->a1 = a1 / a0;
    bq->a2 = a2 / a0;
}

void effect_biquad_reset(effect_biquad_t *bq)
{
    if (!bq) {
        return;
    }
    bq->z1 = 0.0f;
    bq->z2 = 0.0f;
}

void effect_biquad_set_identity(effect_biquad_t *bq)
{
    if (!bq) {
        return;
    }
    memset(bq, 0, sizeof(*bq));
    bq->b0 = 1.0f;
}

void effect_biquad_set_lowpass(effect_biquad_t *bq, float sample_rate, float freq_hz, float q)
{
    freq_hz = clamp_freq(sample_rate, freq_hz);
    q = dsp_clipf(q, 0.1f, 10.0f);
    float w0 = 2.0f * (float)M_PI * freq_hz / sample_rate;
    float c = cosf(w0);
    float alpha = sinf(w0) / (2.0f * q);
    set_coeffs(bq, (1.0f - c) * 0.5f, 1.0f - c, (1.0f - c) * 0.5f, 1.0f + alpha, -2.0f * c, 1.0f - alpha);
}

void effect_biquad_set_highpass(effect_biquad_t *bq, float sample_rate, float freq_hz, float q)
{
    freq_hz = clamp_freq(sample_rate, freq_hz);
    q = dsp_clipf(q, 0.1f, 10.0f);
    float w0 = 2.0f * (float)M_PI * freq_hz / sample_rate;
    float c = cosf(w0);
    float alpha = sinf(w0) / (2.0f * q);
    set_coeffs(bq, (1.0f + c) * 0.5f, -(1.0f + c), (1.0f + c) * 0.5f, 1.0f + alpha, -2.0f * c, 1.0f - alpha);
}

void effect_biquad_set_peaking(effect_biquad_t *bq, float sample_rate, float freq_hz, float q, float gain_db)
{
    freq_hz = clamp_freq(sample_rate, freq_hz);
    q = dsp_clipf(q, 0.1f, 10.0f);
    float a = powf(10.0f, gain_db / 40.0f);
    float w0 = 2.0f * (float)M_PI * freq_hz / sample_rate;
    float c = cosf(w0);
    float alpha = sinf(w0) / (2.0f * q);
    set_coeffs(bq, 1.0f + alpha * a, -2.0f * c, 1.0f - alpha * a, 1.0f + alpha / a, -2.0f * c, 1.0f - alpha / a);
}

void effect_biquad_set_lowshelf(effect_biquad_t *bq, float sample_rate, float freq_hz, float slope, float gain_db)
{
    (void)slope;
    effect_biquad_set_peaking(bq, sample_rate, freq_hz, 0.7f, gain_db);
}

void effect_biquad_set_highshelf(effect_biquad_t *bq, float sample_rate, float freq_hz, float slope, float gain_db)
{
    (void)slope;
    effect_biquad_set_peaking(bq, sample_rate, freq_hz, 0.7f, gain_db);
}

float effect_biquad_process(effect_biquad_t *bq, float x)
{
    float y = bq->b0 * x + bq->z1;
    bq->z1 = bq->b1 * x - bq->a1 * y + bq->z2;
    bq->z2 = bq->b2 * x - bq->a2 * y;
    return y;
}
