/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SYI_AMBIENCE_H
#define SYI_AMBIENCE_H

#include "csdl.h"
#include <math.h>
#include <string.h>

/* Shared real-time building blocks for the plate, halls and bloom. */
typedef struct {
    cs_float *data;
    int size, pos;
} AmbDelay;

static inline double amb_clamp(double x, double lo, double hi)
{
    return x >= lo ? (x <= hi ? x : hi) : lo;
}

/* Configure each line before binding the entire bank to one AUXCH. */
static inline void amb_size(AmbDelay *d, double max_samples)
{
    d->size = (max_samples >= 0 && max_samples <= INT32_MAX - 4)
              ? (int)ceil(fmax(2, max_samples)) + 3 : 0;
}

static inline int32_t amb_alloc(CSOUND *csound, AUXCH *aux, AmbDelay *lines, int count)
{
    size_t samples = 0;
    for (int i = 0; i < count; ++i) {
        if (lines[i].size < 5 || (size_t)lines[i].size > SIZE_MAX/sizeof(cs_float) - samples)
            return csound->InitError(csound, "reverb: invalid delay storage size");
        samples += lines[i].size;
    }
    const size_t bytes = samples * sizeof(cs_float);
    if (!aux->auxp || aux->size < bytes) csound->AuxAlloc(csound, bytes, aux);
    if (!aux->auxp) return csound->InitError(csound, "reverb: cannot allocate delay storage");
    memset(aux->auxp, 0, bytes);
    cs_float *buffer = aux->auxp;
    for (int i = 0; i < count; ++i) {
        lines[i].data = buffer;
        lines[i].pos = 0;
        buffer += lines[i].size;
    }
    return OK;
}

/* All taps are measured from the next write position. */
static inline double amb_tap(const AmbDelay *d, int samples)
{
    int i = d->pos - samples;
    return d->data[i < 0 ? i + d->size : i];
}

static inline double amb_read(const AmbDelay *d, double samples)
{
    samples = amb_clamp(samples, 2, d->size - 3);
    const int n = (int)samples;
    const double t = samples - n, b = amb_tap(d, n);
    if (t == 0) return b;
    /* Cubic Lagrange interpolant at t for offsets -1, 0, 1, 2. */
    const double a = amb_tap(d, n-1), c = amb_tap(d, n+1), e = amb_tap(d, n+2);
    return b + t * ((c-b) + (t-1) * ((c-2*b+a)/2 + (t+1)*(e-3*c+3*b-a)/6));
}

static inline void amb_write(AmbDelay *d, double x)
{
    d->data[d->pos] = fabs(x) < 1e-30 ? 0 : (cs_float)x;
    if (++d->pos == d->size) d->pos = 0;
}

static inline double amb_allpass(AmbDelay *d, double x, double samples, double g)
{
    const double y = amb_read(d, samples) - g*x;
    amb_write(d, x + g*y);
    return y;
}

static inline double amb_lp(double x, double *state, double alpha)
{
    const double y = *state + alpha*(x - *state);
    return *state = fabs(y) < 1e-30 ? 0 : y;
}

static inline double amb_alpha(double hz, double sr)
{
    return 1 - exp(-6.283185307179586 * hz / sr);
}

static inline double amb_gain(double seconds, double rt60)
{
    return exp(-6.907755278982137 * seconds / rt60);
}

typedef struct { double phase; } AmbLFO;

static inline void amb_osc_init(AmbLFO *o, double cycles)
{
    o->phase = cycles - floor(cycles);
}

static inline double amb_osc(AmbLFO *o, double hz, double sr)
{
    const double y = sin(6.283185307179586 * o->phase);
    o->phase += hz / sr;
    if (o->phase >= 1) o->phase -= 1;
    return y;
}

/* Parallel return filters stay warm during mode changes. Coloration is
   outside feedback, so quantization cannot sustain a limit cycle. */
typedef struct {
    double b, a1, a2, z1[2], z2[2];
} AmbLowpass;

typedef struct {
    AmbLowpass filter[4];
    double weight[5], smooth, full_scale;
    int started;
} AmbColor;

static inline void amb_color_init(AmbColor *c, double sr, double full_scale)
{
    static const double cutoff[] = {11000, 7500, 3200, 6800};
    memset(c, 0, sizeof(*c));
    c->full_scale = full_scale;
    c->smooth = 1 - exp(-1 / (0.01 * sr));
    for (int i = 0; i < 4; ++i) {
        /* Bilinear transform of a two-pole Butterworth lowpass. */
        const double g = tan(3.141592653589793 * fmin(0.45, cutoff[i]/sr));
        const double q = 1.4142135623730951 * g, norm = 1 / (1 + q + g*g);
        c->filter[i].b = g*g * norm;
        c->filter[i].a1 = 2 * (g*g - 1) * norm;
        c->filter[i].a2 = (1 - q + g*g) * norm;
    }
}

static inline void amb_color(AmbColor *c, double mode, double *left, double *right)
{
    const int target = (int)(amb_clamp(mode, 0, 4) + 0.5);
    if (!c->started) {
        c->weight[target] = 1;
        c->started = 1;
    }
    for (int i = 0; i < 5; ++i) {
        c->weight[i] += c->smooth * ((i == target) - c->weight[i]);
        if (c->weight[i] < 1e-12) c->weight[i] = 0;
    }
    double *out[] = {left, right};
    for (int ch = 0; ch < 2; ++ch) {
        const double x = *out[ch] / c->full_scale;
        double sum = c->weight[0] * *out[ch];
        for (int i = 0; i < 4; ++i) {
            AmbLowpass *f = &c->filter[i];
            double y = f->b*x + f->z1[ch];
            f->z1[ch] = 2*f->b*x - f->a1*y + f->z2[ch];
            f->z2[ch] = f->b*x - f->a2*y;
            if (fabs(f->z1[ch]) < 1e-30) f->z1[ch] = 0;
            if (fabs(f->z2[ch]) < 1e-30) f->z2[ch] = 0;
            if (c->weight[i+1] == 0) continue;
            if (i == 0) y = round(y * 32768) / 32768;
            if (i == 1) y = round(y * 2048) / 2048;
            if (i == 3) y = tanh(2*y) * 0.5;
            sum += c->weight[i+1] * y * c->full_scale;
        }
        *out[ch] = sum;
    }
}

#endif
