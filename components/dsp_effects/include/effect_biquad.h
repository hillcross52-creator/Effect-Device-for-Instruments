#pragma once

typedef enum {
    BIQUAD_LOWPASS = 0,
    BIQUAD_HIGHPASS,
    BIQUAD_PEAKING,
    BIQUAD_LOWSHELF,
    BIQUAD_HIGHSHELF,
} effect_biquad_type_t;

typedef struct {
    float b0;
    float b1;
    float b2;
    float a1;
    float a2;
    float z1;
    float z2;
} effect_biquad_t;

void effect_biquad_reset(effect_biquad_t *bq);
void effect_biquad_set_identity(effect_biquad_t *bq);
void effect_biquad_set_lowpass(effect_biquad_t *bq, float sample_rate, float freq_hz, float q);
void effect_biquad_set_highpass(effect_biquad_t *bq, float sample_rate, float freq_hz, float q);
void effect_biquad_set_peaking(effect_biquad_t *bq, float sample_rate, float freq_hz, float q, float gain_db);
void effect_biquad_set_lowshelf(effect_biquad_t *bq, float sample_rate, float freq_hz, float slope, float gain_db);
void effect_biquad_set_highshelf(effect_biquad_t *bq, float sample_rate, float freq_hz, float slope, float gain_db);
float effect_biquad_process(effect_biquad_t *bq, float x);
