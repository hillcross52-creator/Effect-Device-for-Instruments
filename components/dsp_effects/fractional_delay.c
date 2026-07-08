#include "fractional_delay.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static size_t wrap_index(long index, size_t size)
{
    while (index < 0) {
        index += (long)size;
    }
    while ((size_t)index >= size) {
        index -= (long)size;
    }
    return (size_t)index;
}

esp_err_t fractional_delay_init(fractional_delay_t *d, float sample_rate, float max_delay_sec)
{
    if (!d || sample_rate <= 0.0f || max_delay_sec <= 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(d, 0, sizeof(*d));
    d->size = (size_t)(sample_rate * max_delay_sec) + 2;
    if (d->size < 4) {
        return ESP_ERR_INVALID_ARG;
    }

    d->buffer = calloc(d->size, sizeof(float));
    if (!d->buffer) {
        return ESP_ERR_NO_MEM;
    }

    d->sample_rate = sample_rate;
    d->write_index = 0;
    d->interp = FD_INTERP_LINEAR;
    return ESP_OK;
}

void fractional_delay_deinit(fractional_delay_t *d)
{
    if (!d) {
        return;
    }
    free(d->buffer);
    d->buffer = NULL;
    d->size = 0;
    d->write_index = 0;
    d->sample_rate = 0.0f;
    d->interp = FD_INTERP_LINEAR;
}

void fractional_delay_clear(fractional_delay_t *d)
{
    if (!d || !d->buffer || d->size == 0) {
        return;
    }
    memset(d->buffer, 0, d->size * sizeof(float));
    d->write_index = 0;
}

void fractional_delay_write(fractional_delay_t *d, float x)
{
    if (!d || !d->buffer || d->size == 0) {
        return;
    }
    d->buffer[d->write_index] = x;
    d->write_index++;
    if (d->write_index >= d->size) {
        d->write_index = 0;
    }
}

static float fractional_delay_read_linear(const fractional_delay_t *d, float read_pos)
{
    int i0 = (int)floorf(read_pos);
    int i1 = i0 + 1;
    float frac = read_pos - (float)i0;
    float y0 = d->buffer[wrap_index(i0, d->size)];
    float y1 = d->buffer[wrap_index(i1, d->size)];
    return y0 + frac * (y1 - y0);
}

static float fractional_delay_read_lagrange3(const fractional_delay_t *d, float read_pos)
{
    int i1 = (int)floorf(read_pos);
    float frac = read_pos - (float)i1;
    float xm1 = d->buffer[wrap_index(i1 - 1, d->size)];
    float x0 = d->buffer[wrap_index(i1, d->size)];
    float x1 = d->buffer[wrap_index(i1 + 1, d->size)];
    float x2 = d->buffer[wrap_index(i1 + 2, d->size)];

    float c0 = (-frac * (frac - 1.0f) * (frac - 2.0f)) / 6.0f;
    float c1 = ((frac + 1.0f) * (frac - 1.0f) * (frac - 2.0f)) / 2.0f;
    float c2 = (-(frac + 1.0f) * frac * (frac - 2.0f)) / 2.0f;
    float c3 = ((frac + 1.0f) * frac * (frac - 1.0f)) / 6.0f;
    return xm1 * c0 + x0 * c1 + x1 * c2 + x2 * c3;
}

float fractional_delay_read(const fractional_delay_t *d, float delay_samples)
{
    if (!d || !d->buffer || d->size == 0) {
        return 0.0f;
    }

    if (delay_samples < 0.0f) {
        delay_samples = 0.0f;
    }
    float max_delay = (float)(d->size - 2);
    if (delay_samples > max_delay) {
        delay_samples = max_delay;
    }

    float read_pos = (float)d->write_index - delay_samples;
    while (read_pos < 0.0f) {
        read_pos += (float)d->size;
    }
    while (read_pos >= (float)d->size) {
        read_pos -= (float)d->size;
    }

    if (d->interp == FD_INTERP_LAGRANGE3) {
        return fractional_delay_read_lagrange3(d, read_pos);
    }
    return fractional_delay_read_linear(d, read_pos);
}

float fractional_delay_process(fractional_delay_t *d, float x, float delay_samples)
{
    float y = fractional_delay_read(d, delay_samples);
    fractional_delay_write(d, x);
    return y;
}
