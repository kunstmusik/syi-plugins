#include "csdl.h"
#include <float.h>
#include <math.h>
#include <string.h>

#ifdef USE_FLOAT
#define level_split frexpf
#define level_scale ldexpf
#define level_sqrt sqrtf
#define LEVEL_EPSILON FLT_EPSILON
#define LEVEL_MIN_EXP (FLT_MIN_EXP - FLT_MANT_DIG)
#else
#define level_split frexp
#define level_scale ldexp
#define level_sqrt sqrt
#define LEVEL_EPSILON DBL_EPSILON
#define LEVEL_MIN_EXP (DBL_MIN_EXP - DBL_MANT_DIG)
#endif

typedef struct {
    /* Energy is stored in units of 2^(2 * exponent). */
    cs_double energy, correction;
    int exponent;
} DISTANCE_LEVEL;

typedef struct {
    OPDS h;
    cs_float *output;
    const cs_float *input, *cutoff;
    cs_float last_cutoff;
    cs_double feed, feedback1, feedback2, state1, state2, envelope;
    DISTANCE_LEVEL dry, wet;
} DISTANCE_FILTER;

static void rebase_level(DISTANCE_LEVEL *level, int exponent)
{
    const int shift = 2 * (level->exponent - exponent);
    level->energy = level_scale(level->energy, shift);
    level->correction = level_scale(level->correction, shift);
    level->exponent = exponent;
}

static void track_level(DISTANCE_LEVEL *level, cs_double sample, cs_double weight)
{
    const cs_double magnitude = fabs(sample);
    if (magnitude != 0 && (level->exponent || magnitude > 0x1p25 ||
                           (level->energy == 0 && magnitude < 0x1p-25))) {
        int exponent = 0;
        const cs_double mantissa = level_split(sample, &exponent);
        if (exponent - level->exponent > 25 || level->energy == 0) {
            rebase_level(level, exponent > 25 || exponent < -25 ? exponent : 0);
        }
        sample = level_scale(mantissa, exponent - level->exponent);
    }

    /* Accumulate the difference with compensation, including during silence. */
    const cs_double decayed = weight * (level->energy - level->correction);
    const cs_double weighted = (weight * sample) * sample;
    const cs_double change = (weighted - decayed) - level->correction;
    const cs_double total = level->energy + change;
    level->correction = (total - level->energy) - change;
    level->energy = total;

    /* Keep energy ratios representable even when the input levels are far apart. */
    if ((total > 0 && total < 0x1p-50) || total >= 0x1p50) {
        int shift = 0;
        level_split(total, &shift);
        rebase_level(level, level->exponent + shift / 2);
        if (level->exponent < 2 * LEVEL_MIN_EXP)
            *level = (DISTANCE_LEVEL){0};
    }
}

static cs_float match_level(const DISTANCE_LEVEL *wet, const DISTANCE_LEVEL *dry,
                            cs_float filtered)
{
    if (filtered == 0) return filtered;
    const cs_double ratio = wet->energy == 0 ? dry->energy : dry->energy / wet->energy;
    const cs_double gain = level_sqrt(ratio);
    const int shift = dry->exponent - (wet->energy == 0 ? 0 : wet->exponent);
    if (!shift) return (cs_float)(filtered * gain);
    int exponent = 0;
    const cs_double mantissa = level_split(filtered, &exponent);
    return (cs_float)level_scale(mantissa * gain, exponent + shift);
}

static int32_t distance_init(CSOUND *csound, void *opcode)
{
    (void)csound;
    DISTANCE_FILTER *p = opcode;
    /* balance2 defaults to a 10 Hz RMS detector pole. */
    const cs_double omega = (cs_double)(20.0 * p->h.insdshead->pidsr);
    const cs_double half_sine = fabs(sin(0.5 * omega));
    p->envelope = omega < LEVEL_EPSILON ? omega :
                  2.0 * half_sine / (sqrt(1.0 + half_sine * half_sine) + half_sine);
    p->last_cutoff = 0;
    p->state1 = p->state2 = 0;
    p->dry = p->wet = (DISTANCE_LEVEL){0};
    return OK;
}

static int32_t distance_perf(CSOUND *csound, void *opcode)
{
    DISTANCE_FILTER *p = opcode;
    const uint32_t block = GetLocalKsmps(&p->h);
    const uint32_t first = GetKsmpsOffset(&p->h), end = block - GetEarlySmps(&p->h);
    if (first >= end) {
        memset(p->output, 0, block * sizeof(cs_float));
        return OK;
    }
    const cs_float cutoff = *p->cutoff;
    if (!isfinite(cutoff))
        return csound->PerfError(csound, &p->h, "spatial_distance_filter: cutoff must be finite\n");
    const int run_filter = cutoff > 0;
    if (run_filter && cutoff != p->last_cutoff) {
        const cs_double c = 1.0 / tan((cs_double)(p->h.insdshead->pidsr * cutoff));
        p->feed = 1.0 / (1.0 + ROOT2 * c + c * c);
        p->feedback1 = 2.0 * (1.0 - c * c) * p->feed;
        p->feedback2 = (1.0 - ROOT2 * c + c * c) * p->feed;
        p->last_cutoff = cutoff;
    }
    if (first) memset(p->output, 0, first * sizeof(cs_float));
    if (end < block) memset(p->output + end, 0, (block - end) * sizeof(cs_float));

    cs_double state1 = p->state1, state2 = p->state2;
    DISTANCE_LEVEL dry = p->dry, wet = p->wet;
    for (uint32_t i = first; i < end; ++i) {
        const cs_float input = p->input[i];
        cs_float filtered = 0;
        if (run_filter) {
            const cs_double state = csoundUndenormalizeDouble((cs_double)input -
                                        p->feedback1 * state1 - p->feedback2 * state2);
            filtered = (cs_float)(p->feed * state + (p->feed + p->feed) * state1 + p->feed * state2);
            state2 = state1;
            state1 = state;
        }
        track_level(&wet, filtered, p->envelope);
        track_level(&dry, input, p->envelope);
        p->output[i] = match_level(&wet, &dry, filtered);
    }
    p->state1 = state1;
    p->state2 = state2;
    p->dry = dry;
    p->wet = wet;
    return OK;
}

int32_t spatial_distance_register(CSOUND *csound)
{
    return csound->AppendOpcode(csound, "spatial_distance_filter", sizeof(DISTANCE_FILTER), 0,
                                "a", "ak", distance_init, distance_perf, NULL);
}
