/* SPDX-License-Identifier: Apache-2.0 */
/* Stereo filter feedback delay network. See ../research/README.md. */
#include "csdl.h"
#include "dvn.h"
#include <math.h>
#include <string.h>

enum { LANES = 8, STAGES = 4 };
static const double inv_sqrt8 = 0.35355339059327376;

/* Milliseconds. Stagger each bank across a different time scale. */
static const double delay_ms[STAGES][LANES] = {
    { 9.173, 24.757, 16.301, 38.113, 20.499, 31.733, 12.967, 46.859 },
    { 0.073,  0.938,  0.361,  1.517,  1.143,  0.577,  1.764,  0.736 },
    { 3.815,  0.289,  5.226,  2.837,  1.824,  4.359,  2.147,  0.971 },
    { 6.361, 10.833,  3.708,  1.051, 12.227,  4.875,  8.159,  2.453 }
};

/* Sign changes between Hadamard transforms break up their symmetries. */
static const int signs[STAGES][LANES] = {
    { 1, -1,  1,  1, -1,  1, -1, -1 },
    {-1,  1,  1, -1,  1,  1,  1, -1 },
    { 1,  1, -1,  1, -1, -1,  1,  1 },
    { 1, -1, -1, -1,  1, -1,  1,  1 }
};

typedef struct {
    cs_float *buffer;
    int length, pos;
    double seconds, state;
    double low, high, target_low, target_high;
} Delay;

typedef struct {
    OPDS h;
    cs_float *out_l, *out_r, *in_l, *in_r, *rt, *rt_high, *motion, *size;
    AUXCH memory;
    Delay bank[STAGES][LANES];
    double mean_loop, split, smooth, last_rt, last_high;
    double drive, target_drive, depth;
    double phase[LANES/2], step[LANES/2];
} ScatterVerb;

static int32_t scatter_init(CSOUND *csound, ScatterVerb *p)
{
    const double sr = GetLocalSr(&p->h), size = *p->size;
    if (!(sr >= 8000 && sr <= 1000000))
        return csound->InitError(csound, "scatterverb: expected 8000 to 1000000 Hz");
    if (!(size >= 0.25 && size <= 2))
        return csound->InitError(csound, "scatterverb: iSize must be between 0.25 and 2");

    size_t samples = 0;
    memset(p->bank, 0, sizeof(p->bank));
    for (int s = 0; s < STAGES; ++s) {
        for (int i = 0; i < LANES; ++i) {
            Delay *d = &p->bank[s][i];
            d->length = (int)fmax(1, round(delay_ms[s][i] * size * sr * 0.001));
            d->seconds = d->length / sr;
            samples += d->length;
        }
    }
    const size_t bytes = samples * sizeof(cs_float);
    if (p->memory.size < bytes) csound->AuxAlloc(csound, bytes, &p->memory);
    if (!p->memory.auxp)
        return csound->InitError(csound, "scatterverb: cannot allocate delay storage");
    memset(p->memory.auxp, 0, bytes);
    cs_float *buffer = p->memory.auxp;
    for (int s = 0; s < STAGES; ++s) {
        for (int i = 0; i < LANES; ++i) {
            Delay *d = &p->bank[s][i];
            d->buffer = buffer;
            buffer += d->length;
        }
    }
    p->mean_loop = samples / (sr * LANES);
    const double g = tan(3.141592653589793 * 3000 / sr);
    p->split = g / (1 + g);
    p->smooth = 1 - exp(-1 / (0.015 * sr));
    p->last_rt = p->last_high = 0;
    static const double hz[] = {0.317, 0.493, 0.721, 1.073};
    for (int i = 0; i < LANES/2; ++i) {
        p->phase[i] = i * 0.25;
        p->step[i] = hz[i] / sr;
    }
    return OK;
}

/* Every leg, including the short scattering delays, contributes to RT60.
   Start at the first performance block's gains, then smooth changes. */
static void update_decay(ScatterVerb *p, double depth)
{
    const double rt = fmin(60, fmax(0.1, *p->rt));
    const double high = fmin(60, fmax(0.1, *p->rt_high));
    if (rt == p->last_rt && high == p->last_high) return;
    const double log_floor = -6.907755278982137; /* log(0.001) */
    for (int s = 0; s < STAGES; ++s) {
        for (int i = 0; i < LANES; ++i) {
            Delay *d = &p->bank[s][i];
            d->target_low = exp(log_floor * d->seconds / rt);
            d->target_high = exp(log_floor * d->seconds / high);
            if (p->last_rt == 0) {
                d->low = d->target_low;
                d->high = d->target_high;
            }
        }
    }
    /* Base the injection level on the longest-lived band, including bright tails. */
    const double loss = 2 * log_floor * p->mean_loop / fmax(rt, high);
    p->target_drive = inv_sqrt8 * sqrt(1 - exp(loss));
    if (p->last_rt == 0) {
        p->drive = p->target_drive;
        p->depth = depth;
    }
    p->last_rt = rt;
    p->last_high = high;
}

static inline void mix8(double *x)
{
    for (int stride = 1; stride < LANES; stride *= 2) {
        for (int j = 0; j < LANES; j += 2 * stride) {
            for (int i = j; i < j + stride; ++i) {
                const double a = x[i], b = x[i + stride];
                x[i] = a + b;
                x[i + stride] = a - b;
            }
        }
    }
}

/* Vary the feedback matrix without moving any read heads. A parabolic
   LFO drives t = tan(angle/2), giving a unit-length rotation at any depth. */
static inline void rotate(ScatterVerb *p, double *x)
{
    for (int i = 0; i < LANES/2; ++i) {
        const double u = 4 * p->phase[i] - 2;
        const double t = 0.5 * p->depth * u * (2 - fabs(u));
        const double scale = 1 / (1 + t*t);
        const double c = (1 - t*t) * scale, s = 2 * t * scale;
        const double a = x[2*i], b = x[2*i + 1];
        x[2*i] = c*a - s*b;
        x[2*i + 1] = s*a + c*b;
        p->phase[i] += p->step[i];
        if (p->phase[i] >= 1) p->phase[i] -= 1;
    }
}

static inline void push(Delay *d, double x)
{
    d->buffer[d->pos] = (cs_float)x;
    if (++d->pos == d->length) d->pos = 0;
}

static int32_t scatter_perf(CSOUND *csound, ScatterVerb *p)
{
    (void)csound;
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const double depth = fmin(1, fmax(0, *p->motion));
    update_decay(p, depth);
    for (uint32_t n = 0; n < block; ++n) {
        if (n < first || n >= end) {
            p->out_l[n] = p->out_r[n] = 0;
            continue;
        }
        p->drive += p->smooth * (p->target_drive - p->drive);
        p->depth += p->smooth * (depth - p->depth);
        if (p->depth < 1e-15) p->depth = 0;
        const double l = isfinite(p->in_l[n]) ? p->drive * p->in_l[n] : 0;
        const double r = isfinite(p->in_r[n]) ? p->drive * p->in_r[n] : 0;
        double x[LANES], left = 0, right = 0;
        for (int s = 0; s < STAGES; ++s) {
            for (int i = 0; i < LANES; ++i) {
                Delay *d = &p->bank[s][i];
                const double v = d->buffer[d->pos];
                if (s == 0) {
                    left += (i & 2) ? -v : v;
                    right += (i & 4) ? -v : v;
                } else {
                    push(d, x[i]);
                }
                /* Complementary one-pole low/high shelf with a fixed pole. */
                d->low += p->smooth * (d->target_low - d->low);
                d->high += p->smooth * (d->target_high - d->high);
                const double delta = p->split * (v - d->state);
                const double low = d->state + delta;
                d->state = fabs(low + delta) < 1e-30 ? 0 : low + delta;
                const double wet = d->high * v + (d->low - d->high) * low;
                x[i] = wet * (signs[s][i] * inv_sqrt8);
            }
            mix8(x);
            if (s == 0) {
                rotate(p, x);
                for (int i = 0; i < LANES; ++i)
                    x[i] += (i & 1) ? l - r : l + r;
            }
        }
        /* Close the loop after reading the long delays, with no extra sample. */
        for (int i = 0; i < LANES; ++i)
            push(&p->bank[0][i], fabs(x[i]) < 1e-30 ? 0 : x[i]);
        p->out_l[n] = (cs_float)(2 * inv_sqrt8 * left);
        p->out_r[n] = (cs_float)(2 * inv_sqrt8 * right);
    }
    return OK;
}

static OENTRY localops[] = {
    {.opname = "scatterverb", .dsblksiz = sizeof(ScatterVerb),
     .outypes = "aa", .intypes = "aakkOp", .init = (SUBR)scatter_init,
     .perf = (SUBR)scatter_perf},
    {.opname = "dvnverb", .dsblksiz = sizeof(VelvetVerb),
     .outypes = "aa", .intypes = "aiiii", .init = (SUBR)dvn_init,
     .perf = (SUBR)dvn_perf},
    {.opname = "edvnverb", .dsblksiz = sizeof(VelvetVerb), .flags = TR,
     .outypes = "aa", .intypes = "aiiiii", .init = (SUBR)edvn_init,
     .perf = (SUBR)dvn_perf},
    {.opname = "bdvnverb", .dsblksiz = sizeof(VelvetVerb), .flags = TR,
     .outypes = "aa", .intypes = "aiiiiiioo", .init = (SUBR)bdvn_init,
     .perf = (SUBR)dvn_perf}
};

int32_t tank_register(CSOUND *);
int32_t halls_register(CSOUND *);
int32_t spectral_register(CSOUND *);
int32_t spring_register(CSOUND *);

PUBLIC int32_t csoundModuleCreate(CSOUND *csound)
{
    (void)csound;
    return OK;
}

PUBLIC int32_t csoundModuleInit(CSOUND *csound)
{
    int32_t result = csound->AppendOpcodes(csound, localops, sizeof(localops) / sizeof(*localops));
    result |= tank_register(csound);
    result |= halls_register(csound);
    result |= spectral_register(csound);
    result |= spring_register(csound);
    return result;
}

PUBLIC int32_t csoundModuleInfo(void)
{
    return CSOUND_MODULE_INFO;
}
