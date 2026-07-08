#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool enabled;
    float sample_rate;
    float bpm;
    int beats_per_bar;
    int current_beat;
    float volume;

    uint32_t samples_per_beat;
    uint32_t sample_counter;

    int click_remaining;
    float click_phase;
    float click_freq;
} metronome_t;

void metronome_init(metronome_t *m, float sample_rate);
void metronome_set_enabled(metronome_t *m, bool enabled);
void metronome_set_bpm(metronome_t *m, float bpm);
void metronome_set_beats_per_bar(metronome_t *m, int beats);
void metronome_set_volume(metronome_t *m, float volume);
float metronome_process_sample(metronome_t *m);
