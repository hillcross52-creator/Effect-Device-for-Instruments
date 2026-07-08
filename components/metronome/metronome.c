#include "metronome.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float clampf_local(float value, float min_value, float max_value)
{
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

static void metronome_update_period(metronome_t *m)
{
    float bpm = clampf_local(m->bpm, 30.0f, 240.0f);
    uint32_t samples = (uint32_t)(m->sample_rate * 60.0f / bpm + 0.5f);
    m->samples_per_beat = samples > 1 ? samples : 1;
}

static void metronome_start_click(metronome_t *m)
{
    bool accent = m->current_beat == 0;
    m->click_freq = accent ? 2000.0f : 1200.0f;
    m->click_phase = 0.0f;
    m->click_remaining = (int)(m->sample_rate * 0.010f);
    if (m->click_remaining < 1) {
        m->click_remaining = 1;
    }

    m->current_beat++;
    if (m->current_beat >= m->beats_per_bar) {
        m->current_beat = 0;
    }
}

void metronome_init(metronome_t *m, float sample_rate)
{
    if (!m) {
        return;
    }
    m->enabled = false;
    m->sample_rate = sample_rate;
    m->bpm = 120.0f;
    m->beats_per_bar = 4;
    m->current_beat = 0;
    m->volume = 0.2f;
    m->sample_counter = 0;
    m->click_remaining = 0;
    m->click_phase = 0.0f;
    m->click_freq = 2000.0f;
    metronome_update_period(m);
}

void metronome_set_enabled(metronome_t *m, bool enabled)
{
    if (!m) {
        return;
    }
    m->enabled = enabled;
    if (enabled) {
        m->sample_counter = 0;
        m->current_beat = 0;
        metronome_start_click(m);
    } else {
        m->click_remaining = 0;
    }
}

void metronome_set_bpm(metronome_t *m, float bpm)
{
    if (!m) {
        return;
    }
    m->bpm = clampf_local(bpm, 30.0f, 240.0f);
    metronome_update_period(m);
}

void metronome_set_beats_per_bar(metronome_t *m, int beats)
{
    if (!m) {
        return;
    }
    if (beats < 1) {
        beats = 1;
    } else if (beats > 12) {
        beats = 12;
    }
    m->beats_per_bar = beats;
    if (m->current_beat >= m->beats_per_bar) {
        m->current_beat = 0;
    }
}

void metronome_set_volume(metronome_t *m, float volume)
{
    if (!m) {
        return;
    }
    m->volume = clampf_local(volume, 0.0f, 1.0f);
}

float metronome_process_sample(metronome_t *m)
{
    if (!m || !m->enabled) {
        return 0.0f;
    }

    if (m->sample_counter >= m->samples_per_beat) {
        m->sample_counter = 0;
        metronome_start_click(m);
    }
    m->sample_counter++;

    if (m->click_remaining <= 0) {
        return 0.0f;
    }

    int total_click_samples = (int)(m->sample_rate * 0.010f);
    if (total_click_samples < 1) {
        total_click_samples = 1;
    }
    float env = (float)m->click_remaining / (float)total_click_samples;
    env *= env;
    float y = sinf(m->click_phase) * env * m->volume;
    y = clampf_local(y, -0.8f, 0.8f);
    m->click_phase += 2.0f * (float)M_PI * m->click_freq / m->sample_rate;
    if (m->click_phase >= 2.0f * (float)M_PI) {
        m->click_phase -= 2.0f * (float)M_PI;
    }
    m->click_remaining--;
    return y;
}

