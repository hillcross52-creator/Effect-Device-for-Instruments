#include "effect_clip.h"

#include "dsp_common.h"

void effect_clip_init(effect_clip_t *fx)
{
    fx->drive = 3.0f;
    fx->target_drive = fx->drive;
    fx->threshold = 0.6f;
    fx->target_threshold = fx->threshold;
    fx->level = 0.8f;
    fx->target_level = fx->level;
    fx->smooth_coeff = 0.995f;
    fx->mode = CLIP_MODE_HARD;
}

void effect_clip_set_mode(effect_clip_t *fx, clip_mode_t mode)
{
    fx->mode = mode;
}

void effect_clip_set_drive(effect_clip_t *fx, float drive)
{
    fx->target_drive = dsp_clipf(drive, 0.1f, 32.0f);
}

void effect_clip_set_threshold(effect_clip_t *fx, float threshold)
{
    fx->target_threshold = dsp_clipf(threshold, 0.01f, 1.0f);
}

void effect_clip_set_level(effect_clip_t *fx, float level)
{
    fx->target_level = dsp_clipf(level, 0.0f, 2.0f);
}

float effect_clip_process_sample(effect_clip_t *fx, float x)
{
    fx->drive = dsp_one_pole_smooth(fx->drive, fx->target_drive, fx->smooth_coeff);
    fx->threshold = dsp_one_pole_smooth(fx->threshold, fx->target_threshold, fx->smooth_coeff);
    fx->level = dsp_one_pole_smooth(fx->level, fx->target_level, fx->smooth_coeff);

    float y = x * fx->drive;
    switch (fx->mode) {
    case CLIP_MODE_SOFT_TANH:
        y = dsp_softclip_tanh(y, 1.0f);
        break;
    case CLIP_MODE_SOFT_CUBIC:
        y = dsp_clipf(y, -1.0f, 1.0f);
        y = y - (y * y * y) / 3.0f;
        y *= 1.5f;
        break;
    case CLIP_MODE_HARD:
    default:
        y = dsp_hardclip(y, fx->threshold);
        break;
    }

    return dsp_clipf(y * fx->level, -1.0f, 1.0f);
}
