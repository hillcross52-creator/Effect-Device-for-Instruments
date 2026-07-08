#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

typedef struct {
    float sample_rate;
    float *buffer;
    size_t size;
    size_t write_pos;
    bool filled;

    float detected_freq;
    int midi_note;
    float cents;
    float confidence;
    char note_name[16];
} tuner_t;

esp_err_t tuner_init(tuner_t *t, float sample_rate, size_t size);
void tuner_deinit(tuner_t *t);
void tuner_reset(tuner_t *t);
void tuner_push_block(tuner_t *t, const float *input, size_t n);
bool tuner_analyze(tuner_t *t);
float tuner_get_frequency(const tuner_t *t);
float tuner_get_cents(const tuner_t *t);
const char *tuner_get_note_name(const tuner_t *t);
float tuner_get_confidence(const tuner_t *t);
