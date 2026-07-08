#include "effect_distortion.h"

#include <math.h>
#include <string.h>
#include "dsp_common.h"

#define DIST_SMOOTH_COEFF 0.9992f
#define DIST_MODE_MUTE_MS 12.0f

static float map_drive_gain(float drive_0_100)
{
    drive_0_100 = dsp_clipf(drive_0_100, 0.0f, 100.0f);
    return dsp_db_to_linear(drive_0_100 * 48.0f / 100.0f);
}

static float map_level_gain(float level_0_100)
{
    level_0_100 = dsp_clipf(level_0_100, 0.0f, 100.0f);
    return dsp_db_to_linear(-30.0f + level_0_100 * 36.0f / 100.0f);
}

static float map_tone_freq(float tone_0_100)
{
    tone_0_100 = dsp_clipf(tone_0_100, 0.0f, 100.0f);
    return 3200.0f + tone_0_100 * 4800.0f / 100.0f;
}

static float dc_block_process(effect_dc_blocker_t *dc, float x)
{
    float y = x - dc->x1 + dc->r * dc->y1;
    dc->x1 = x;
    dc->y1 = y;
    return y;
}

static float asym_clip(float x, float pos, float neg)
{
    if (x > pos) {
        return pos;
    }
    if (x < -neg) {
        return -neg;
    }
    return x;
}

static float soft_limiter(float x)
{
    const float limit = 0.95f;
    if (x > limit) {
        float over = x - limit;
        x = limit + over / (1.0f + over * 8.0f);
    } else if (x < -limit) {
        float over = -limit - x;
        x = -limit - over / (1.0f + over * 8.0f);
    }
    return dsp_clipf(x, -1.0f, 1.0f);
}

void effect_distortion_init(effect_distortion_t *fx, float sample_rate)
{
    if (!fx) {
        return;
    }
    memset(fx, 0, sizeof(*fx));
    fx->sample_rate = sample_rate;
    fx->dc.r = 0.995f;
    fx->smooth_coeff = DIST_SMOOTH_COEFF;
    fx->input_gain_cur = 1.0f;
    fx->input_gain_target = 1.0f;
    fx->drive_cur = map_drive_gain(35.0f);
    fx->drive_target = fx->drive_cur;
    fx->tone_cur = 55.0f;
    fx->tone_target = 55.0f;
    fx->level_cur = map_level_gain(65.0f);
    fx->level_target = fx->level_cur;
    fx->pre_hpf_hz = 120.0f;
    fx->post_lpf_hz = map_tone_freq(fx->tone_cur);
    fx->cab_enable = true;
    fx->limiter_enable = true;
    fx->mode = DIST_MODE_SOFT;
    fx->pending_mode = fx->mode;
    fx->mode_mute_samples = (unsigned int)(sample_rate * DIST_MODE_MUTE_MS / 1000.0f);
    if (fx->mode_mute_samples < 1U) {
        fx->mode_mute_samples = 1U;
    }
    effect_biquad_set_highpass(&fx->pre_hpf, sample_rate, fx->pre_hpf_hz, 0.707f);
    effect_biquad_set_lowpass(&fx->pre_lpf, sample_rate, 8000.0f, 0.707f);
    effect_biquad_set_lowpass(&fx->post_lpf, sample_rate, fx->post_lpf_hz, 0.707f);
    effect_cab_init(&fx->cab, sample_rate);
}

void effect_distortion_set_input_gain_db(effect_distortion_t *fx, float db)
{
    if (fx) {
        fx->input_gain_target = dsp_db_to_linear(dsp_clipf(db, -24.0f, 24.0f));
    }
}

void effect_distortion_set_drive(effect_distortion_t *fx, float drive_0_100)
{
    if (fx) {
        fx->drive_target = map_drive_gain(drive_0_100);
    }
}

void effect_distortion_set_tone(effect_distortion_t *fx, float tone_0_100)
{
    if (fx) {
        fx->tone_target = dsp_clipf(tone_0_100, 0.0f, 100.0f);
    }
}

void effect_distortion_set_level(effect_distortion_t *fx, float level_0_100)
{
    if (fx) {
        fx->level_target = map_level_gain(level_0_100);
    }
}

void effect_distortion_set_mode(effect_distortion_t *fx, distortion_mode_t mode)
{
    if (!fx || mode < 0 || mode >= DIST_MODE_COUNT) {
        return;
    }
    if (mode != fx->mode) {
        fx->pending_mode = mode;
        fx->mode_mute_count = fx->mode_mute_samples;
    }
}

void effect_distortion_set_cab_enabled(effect_distortion_t *fx, bool enabled)
{
    if (fx) {
        fx->cab_enable = enabled;
        effect_cab_set_enabled(&fx->cab, enabled);
    }
}

void effect_distortion_set_pre_hpf(effect_distortion_t *fx, float freq_hz)
{
    if (fx) {
        fx->pre_hpf_hz = dsp_clipf(freq_hz, 60.0f, 200.0f);
        effect_biquad_set_highpass(&fx->pre_hpf, fx->sample_rate, fx->pre_hpf_hz, 0.707f);
    }
}

void effect_distortion_set_post_lpf(effect_distortion_t *fx, float freq_hz)
{
    if (fx) {
        fx->post_lpf_hz = dsp_clipf(freq_hz, 3200.0f, 8000.0f);
        effect_biquad_set_lowpass(&fx->post_lpf, fx->sample_rate, fx->post_lpf_hz, 0.707f);
    }
}

void effect_distortion_set_limiter_enabled(effect_distortion_t *fx, bool enabled)
{
    if (fx) {
        fx->limiter_enable = enabled;
    }
}

float effect_distortion_get_input_gain_db(const effect_distortion_t *fx)
{
    return fx ? dsp_linear_to_db(fx->input_gain_target) : 0.0f;
}

float effect_distortion_get_drive(const effect_distortion_t *fx)
{
    return fx ? dsp_clipf(dsp_linear_to_db(fx->drive_target) * 100.0f / 48.0f, 0.0f, 100.0f) : 0.0f;
}

float effect_distortion_get_tone(const effect_distortion_t *fx)
{
    return fx ? fx->tone_target : 0.0f;
}

float effect_distortion_get_level(const effect_distortion_t *fx)
{
    return fx ? dsp_clipf((dsp_linear_to_db(fx->level_target) + 30.0f) * 100.0f / 36.0f, 0.0f, 100.0f) : 0.0f;
}

float effect_distortion_process(effect_distortion_t *fx, float x)
{
    x *= fx->input_gain_cur;
    x = dc_block_process(&fx->dc, x);
    x = effect_biquad_process(&fx->pre_hpf, x);
    x = effect_biquad_process(&fx->pre_lpf, x);

    fx->input_gain_cur = dsp_one_pole_smooth(fx->input_gain_cur, fx->input_gain_target, fx->smooth_coeff);
    fx->drive_cur = dsp_one_pole_smooth(fx->drive_cur, fx->drive_target, fx->smooth_coeff);
    fx->level_cur = dsp_one_pole_smooth(fx->level_cur, fx->level_target, fx->smooth_coeff);
    fx->tone_cur = dsp_one_pole_smooth(fx->tone_cur, fx->tone_target, fx->smooth_coeff);

    float target_post_lpf = map_tone_freq(fx->tone_cur);
    if (fabsf(target_post_lpf - fx->post_lpf_hz) > 80.0f) {
        effect_distortion_set_post_lpf(fx, target_post_lpf);
    }

    x *= fx->drive_cur;
    switch (fx->mode) {
    case DIST_MODE_CLEAN:
        break;
    case DIST_MODE_SOFT:
        x = tanhf(x);
        break;
    case DIST_MODE_HARD:
        x = dsp_clipf(x, -0.7f, 0.7f);
        break;
    case DIST_MODE_ASYM:
        x = asym_clip(x, 0.8f, 0.45f);
        break;
    case DIST_MODE_FUZZ:
        x = tanhf(8.0f * x);
        break;
    default:
        break;
    }

    x = effect_biquad_process(&fx->post_lpf, x);
    if (fx->cab_enable) {
        x = effect_cab_process(&fx->cab, x);
    }
    x *= fx->level_cur;
    if (fx->limiter_enable) {
        x = soft_limiter(x);
    }

    if (fx->mode_mute_count > 0U) {
        unsigned int half = fx->mode_mute_samples / 2U;
        if (fx->mode_mute_count == half) {
            fx->mode = fx->pending_mode;
        }
        float gain = 1.0f;
        if (fx->mode_mute_count > half && fx->mode_mute_samples > half) {
            gain = (float)(fx->mode_mute_count - half) / (float)(fx->mode_mute_samples - half);
        } else if (half > 0U) {
            gain = 1.0f - (float)fx->mode_mute_count / (float)half;
        }
        fx->mode_mute_count--;
        x *= dsp_clipf(gain, 0.0f, 1.0f);
    }

    return dsp_clipf(x, -1.0f, 1.0f);
}

float effect_distortion_process_bypass(effect_distortion_t *fx, float x)
{
    if (!fx) {
        return dsp_clipf(x, -1.0f, 1.0f);
    }
    x = dc_block_process(&fx->dc, x);
    if (fx->limiter_enable) {
        x = soft_limiter(x);
    }
    return dsp_clipf(x, -1.0f, 1.0f);
}
const char *effect_distortion_mode_name(distortion_mode_t mode)
{
    static const char *names[DIST_MODE_COUNT] = {
        "Clean Boost", "Soft Clip", "Hard Clip", "Asymmetric", "Fuzz"
    };
    if (mode < 0 || mode >= DIST_MODE_COUNT) {
        return names[0];
    }
    return names[mode];
}

