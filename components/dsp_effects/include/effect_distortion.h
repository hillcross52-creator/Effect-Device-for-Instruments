#pragma once

#include <stdbool.h>
#include "effect_biquad.h"
#include "effect_cab.h"

typedef enum {
    DIST_MODE_CLEAN = 0,
    DIST_MODE_SOFT,
    DIST_MODE_HARD,
    DIST_MODE_ASYM,
    DIST_MODE_FUZZ,
    DIST_MODE_COUNT
} distortion_mode_t;

typedef struct {
    float x1;
    float y1;
    float r;
} effect_dc_blocker_t;

typedef struct {
    float sample_rate;
    effect_dc_blocker_t dc;
    effect_biquad_t pre_hpf;
    effect_biquad_t pre_lpf;
    effect_biquad_t post_lpf;
    effect_cab_t cab;
    float input_gain_cur;
    float input_gain_target;
    float drive_cur;
    float drive_target;
    float tone_cur;
    float tone_target;
    float level_cur;
    float level_target;
    float pre_hpf_hz;
    float post_lpf_hz;
    bool cab_enable;
    bool limiter_enable;
    distortion_mode_t mode;
    distortion_mode_t pending_mode;
    unsigned int mode_mute_samples;
    unsigned int mode_mute_count;
    float smooth_coeff;
} effect_distortion_t;

void effect_distortion_init(effect_distortion_t *fx, float sample_rate);
void effect_distortion_set_input_gain_db(effect_distortion_t *fx, float db);
void effect_distortion_set_drive(effect_distortion_t *fx, float drive_0_100);
void effect_distortion_set_tone(effect_distortion_t *fx, float tone_0_100);
void effect_distortion_set_level(effect_distortion_t *fx, float level_0_100);
void effect_distortion_set_mode(effect_distortion_t *fx, distortion_mode_t mode);
void effect_distortion_set_cab_enabled(effect_distortion_t *fx, bool enabled);
void effect_distortion_set_pre_hpf(effect_distortion_t *fx, float freq_hz);
void effect_distortion_set_post_lpf(effect_distortion_t *fx, float freq_hz);
void effect_distortion_set_limiter_enabled(effect_distortion_t *fx, bool enabled);
float effect_distortion_get_input_gain_db(const effect_distortion_t *fx);
float effect_distortion_get_drive(const effect_distortion_t *fx);
float effect_distortion_get_tone(const effect_distortion_t *fx);
float effect_distortion_get_level(const effect_distortion_t *fx);
float effect_distortion_process(effect_distortion_t *fx, float x);
float effect_distortion_process_bypass(effect_distortion_t *fx, float x);
const char *effect_distortion_mode_name(distortion_mode_t mode);

