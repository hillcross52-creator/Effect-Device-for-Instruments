#include "tuner.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TUNER_MIN_FREQ_HZ 70.0f
#define TUNER_MAX_FREQ_HZ 500.0f
#define TUNER_MIN_RMS     0.005f

static const char *s_note_names[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

static float log2f_local(float x)
{
    return logf(x) / logf(2.0f);
}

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

static float tuner_sample_at(const tuner_t *t, size_t index)
{
    if (!t->filled) {
        return t->buffer[index];
    }
    size_t pos = t->write_pos + index;
    if (pos >= t->size) {
        pos -= t->size;
    }
    return t->buffer[pos];
}

static void tuner_set_no_signal(tuner_t *t)
{
    t->detected_freq = 0.0f;
    t->midi_note = -1;
    t->cents = 0.0f;
    t->confidence = 0.0f;
    strcpy(t->note_name, "--");
}

esp_err_t tuner_init(tuner_t *t, float sample_rate, size_t size)
{
    if (!t || sample_rate <= 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }
    if (size == 0) {
        size = 4096;
    }

    memset(t, 0, sizeof(*t));
    t->buffer = calloc(size, sizeof(float));
    if (!t->buffer) {
        return ESP_ERR_NO_MEM;
    }
    t->sample_rate = sample_rate;
    t->size = size;
    tuner_set_no_signal(t);
    return ESP_OK;
}

void tuner_deinit(tuner_t *t)
{
    if (!t) {
        return;
    }
    free(t->buffer);
    t->buffer = NULL;
    t->size = 0;
    t->write_pos = 0;
    t->filled = false;
    tuner_set_no_signal(t);
}

void tuner_reset(tuner_t *t)
{
    if (!t || !t->buffer) {
        return;
    }
    memset(t->buffer, 0, t->size * sizeof(float));
    t->write_pos = 0;
    t->filled = false;
    tuner_set_no_signal(t);
}

void tuner_push_block(tuner_t *t, const float *input, size_t n)
{
    if (!t || !t->buffer || !input) {
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        t->buffer[t->write_pos] = input[i];
        t->write_pos++;
        if (t->write_pos >= t->size) {
            t->write_pos = 0;
            t->filled = true;
        }
    }
}

bool tuner_analyze(tuner_t *t)
{
    if (!t || !t->buffer || t->sample_rate <= 0.0f) {
        return false;
    }

    size_t n = t->filled ? t->size : t->write_pos;
    if (n < 128) {
        tuner_set_no_signal(t);
        return false;
    }

    float mean = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        mean += tuner_sample_at(t, i);
    }
    mean /= (float)n;

    float zero_lag = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        float x = tuner_sample_at(t, i) - mean;
        zero_lag += x * x;
    }
    if (zero_lag <= 0.000001f) {
        tuner_set_no_signal(t);
        return false;
    }

    float rms = sqrtf(zero_lag / (float)n);
    if (rms < TUNER_MIN_RMS) {
        tuner_set_no_signal(t);
        return false;
    }

    int min_lag = (int)(t->sample_rate / TUNER_MAX_FREQ_HZ);
    int max_lag = (int)(t->sample_rate / TUNER_MIN_FREQ_HZ);
    if (min_lag < 1) {
        min_lag = 1;
    }
    if ((size_t)(max_lag + 1) >= n) {
        max_lag = (int)n - 2;
    }
    if (max_lag <= min_lag + 1) {
        tuner_set_no_signal(t);
        return false;
    }

    float best_corr = 0.0f;
    float best_norm = 0.0f;
    int best_lag = 0;
    int first_good_lag = 0;
    float first_good_corr = 0.0f;
    const float peak_threshold = 0.30f;

    float prev_corr = 0.0f;
    float curr_corr = 0.0f;
    int lag_yield_counter = 0;
    for (int lag = min_lag; lag <= max_lag + 1; ++lag) {
        if (++lag_yield_counter >= 50) {
            lag_yield_counter = 0;
            vTaskDelay(1);
        }
        float corr = 0.0f;
        size_t corr_count = n - (size_t)lag;
        for (size_t i = 0; i < corr_count; ++i) {
            float a = tuner_sample_at(t, i) - mean;
            float b = tuner_sample_at(t, i + (size_t)lag) - mean;
            corr += a * b;
        }
        float corr_norm = clampf_local(corr / zero_lag, 0.0f, 1.0f);
        if (lag <= max_lag && corr_norm > best_norm) {
            best_norm = corr_norm;
            best_corr = corr;
            best_lag = lag;
        }
        if (lag > min_lag + 1) {
            int candidate_lag = lag - 1;
            float candidate_norm = clampf_local(curr_corr / zero_lag, 0.0f, 1.0f);
            if (first_good_lag == 0 && candidate_norm >= peak_threshold && curr_corr > prev_corr && curr_corr >= corr) {
                first_good_lag = candidate_lag;
                first_good_corr = curr_corr;
            }
        }
        prev_corr = curr_corr;
        curr_corr = corr;
    }

    if (first_good_lag > 0) {
        best_lag = first_good_lag;
        best_corr = first_good_corr;
        best_norm = clampf_local(best_corr / zero_lag, 0.0f, 1.0f);
    }

    if (best_lag <= min_lag || best_lag >= max_lag) {
        tuner_set_no_signal(t);
        return false;
    }

    float c0 = 0.0f;
    float c1 = 0.0f;
    float c2 = 0.0f;
    for (size_t i = 0; i < n - (size_t)(best_lag - 1); ++i) {
        float a = tuner_sample_at(t, i) - mean;
        c0 += a * (tuner_sample_at(t, i + (size_t)(best_lag - 1)) - mean);
    }
    for (size_t i = 0; i < n - (size_t)best_lag; ++i) {
        float a = tuner_sample_at(t, i) - mean;
        c1 += a * (tuner_sample_at(t, i + (size_t)best_lag) - mean);
    }
    for (size_t i = 0; i < n - (size_t)(best_lag + 1); ++i) {
        float a = tuner_sample_at(t, i) - mean;
        c2 += a * (tuner_sample_at(t, i + (size_t)(best_lag + 1)) - mean);
    }

    float denom = c0 - 2.0f * c1 + c2;
    float delta = 0.0f;
    if (fabsf(denom) > 0.000001f) {
        delta = 0.5f * (c0 - c2) / denom;
        delta = clampf_local(delta, -0.5f, 0.5f);
    }

    float true_lag = (float)best_lag + delta;
    float freq = t->sample_rate / true_lag;
    float confidence = clampf_local(best_norm, 0.0f, 1.0f);
    if (freq < TUNER_MIN_FREQ_HZ || freq > TUNER_MAX_FREQ_HZ || confidence < 0.1f) {
        tuner_set_no_signal(t);
        return false;
    }

    static const float open_freqs[] = {82.41f, 110.0f, 146.83f, 196.0f, 246.94f, 329.63f};
    static const char *open_names[] = {"E2", "A2", "D3", "G3", "B3", "E4"};
    const char *display_name = NULL;
    float display_cents = 0.0f;
    float best_abs_cents = 100000.0f;
    for (size_t i = 0; i < sizeof(open_freqs) / sizeof(open_freqs[0]); ++i) {
        float cents_to_open = 1200.0f * log2f_local(freq / open_freqs[i]);
        float abs_cents = fabsf(cents_to_open);
        if (abs_cents < best_abs_cents) {
            best_abs_cents = abs_cents;
            display_cents = cents_to_open;
            display_name = open_names[i];
        }
    }

    int midi = (int)lrintf(69.0f + 12.0f * log2f_local(freq / 440.0f));
    float target = 440.0f * powf(2.0f, ((float)midi - 69.0f) / 12.0f);
    float cents = 1200.0f * log2f_local(freq / target);
    int note_index = midi % 12;
    if (note_index < 0) {
        note_index += 12;
    }
    int octave = midi / 12 - 1;

    t->detected_freq = freq;
    t->midi_note = midi;
    t->confidence = confidence;
    if (display_name && best_abs_cents <= 80.0f) {
        t->cents = display_cents;
        snprintf(t->note_name, sizeof(t->note_name), "%s", display_name);
    } else {
        t->cents = cents;
        snprintf(t->note_name, sizeof(t->note_name), "%.2s%d", s_note_names[note_index], octave);
    }
    return true;
}
float tuner_get_frequency(const tuner_t *t)
{
    return t ? t->detected_freq : 0.0f;
}

float tuner_get_cents(const tuner_t *t)
{
    return t ? t->cents : 0.0f;
}

const char *tuner_get_note_name(const tuner_t *t)
{
    return t ? t->note_name : "--";
}

float tuner_get_confidence(const tuner_t *t)
{
    return t ? t->confidence : 0.0f;
}

