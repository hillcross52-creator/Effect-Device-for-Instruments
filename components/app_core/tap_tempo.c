#include "tap_tempo.h"

static float clamp_bpm(float bpm)
{
    if (bpm < 30.0f) {
        return 30.0f;
    }
    if (bpm > 240.0f) {
        return 240.0f;
    }
    return bpm;
}

void tap_tempo_init(tap_tempo_t *tap, float default_bpm)
{
    if (!tap) {
        return;
    }
    tap->last_tap_ms = 0;
    for (int i = 0; i < 4; ++i) {
        tap->intervals[i] = 0.0f;
    }
    tap->count = 0;
    tap->index = 0;
    tap->bpm = clamp_bpm(default_bpm);
}

bool tap_tempo_tap(tap_tempo_t *tap, uint32_t now_ms, float *out_bpm)
{
    if (!tap) {
        return false;
    }

    if (tap->last_tap_ms == 0) {
        tap->last_tap_ms = now_ms;
        return false;
    }

    uint32_t interval_ms = now_ms - tap->last_tap_ms;
    tap->last_tap_ms = now_ms;
    if (interval_ms < 250 || interval_ms > 2000) {
        tap->count = 0;
        tap->index = 0;
        return false;
    }

    tap->intervals[tap->index] = (float)interval_ms;
    tap->index = (tap->index + 1) % 4;
    if (tap->count < 4) {
        tap->count++;
    }

    float total = 0.0f;
    for (int i = 0; i < tap->count; ++i) {
        total += tap->intervals[i];
    }
    float avg_ms = total / (float)tap->count;
    tap->bpm = clamp_bpm(60000.0f / avg_ms);
    if (out_bpm) {
        *out_bpm = tap->bpm;
    }
    return true;
}
