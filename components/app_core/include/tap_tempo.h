#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t last_tap_ms;
    float intervals[4];
    int count;
    int index;
    float bpm;
} tap_tempo_t;

void tap_tempo_init(tap_tempo_t *tap, float default_bpm);
bool tap_tempo_tap(tap_tempo_t *tap, uint32_t now_ms, float *out_bpm);
