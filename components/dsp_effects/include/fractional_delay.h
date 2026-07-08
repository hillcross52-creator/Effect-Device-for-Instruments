#pragma once

#include <stddef.h>
#include "esp_err.h"

typedef enum {
    FD_INTERP_LINEAR = 0,
    FD_INTERP_LAGRANGE3,
} fd_interp_t;

typedef struct {
    float *buffer;
    size_t size;
    size_t write_index;
    float sample_rate;
    fd_interp_t interp;
} fractional_delay_t;

esp_err_t fractional_delay_init(fractional_delay_t *d, float sample_rate, float max_delay_sec);
void fractional_delay_deinit(fractional_delay_t *d);
void fractional_delay_clear(fractional_delay_t *d);
void fractional_delay_write(fractional_delay_t *d, float x);
float fractional_delay_read(const fractional_delay_t *d, float delay_samples);
float fractional_delay_process(fractional_delay_t *d, float x, float delay_samples);
