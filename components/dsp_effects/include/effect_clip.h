#pragma once

typedef enum {
    CLIP_MODE_HARD = 0,
    CLIP_MODE_SOFT_TANH,
    CLIP_MODE_SOFT_CUBIC
} clip_mode_t;

typedef struct {
    float drive;
    float target_drive;
    float threshold;
    float target_threshold;
    float level;
    float target_level;
    float smooth_coeff;
    clip_mode_t mode;
} effect_clip_t;

void effect_clip_init(effect_clip_t *fx);
void effect_clip_set_mode(effect_clip_t *fx, clip_mode_t mode);
void effect_clip_set_drive(effect_clip_t *fx, float drive);
void effect_clip_set_threshold(effect_clip_t *fx, float threshold);
void effect_clip_set_level(effect_clip_t *fx, float level);
float effect_clip_process_sample(effect_clip_t *fx, float x);
