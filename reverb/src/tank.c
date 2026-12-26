/* SPDX-License-Identifier: Apache-2.0 */
/* Independent plate and swelling reverberators. See ../research/TANK.md. */
#include "ambience.h"

static double follow(double *state, double target, double step)
{
    *state += step * (target - *state);
    return *state;
}

enum { INPUTS = 4, ARM = 4, PLATE_LINES = INPUTS + 2 * ARM };
enum { TANK_MOVING, TANK_LONG, TANK_FIXED, TANK_RETURN };

typedef struct {
    OPDS h;
    cs_float *left, *right, *input, *decay, *damping, *bandwidth, *diffusion, *depth, *color;
    AUXCH memory;
    AmbDelay line[PLATE_LINES];
    double length[PLATE_LINES], scale, sr, smooth;
    int taps[2][7];
    AmbLFO osc[2];
    AmbColor tone;
    double input_lp, tank_lp[2];
    double gain, damp, band, scatter, excursion;
    int started;
} Plate;

static int32_t plate_init(CSOUND *csound, Plate *p)
{
    /* Dattorro (1997), Fig. 1. Each arm is stored in signal order. */
    static const int samples[] = {
        142, 107, 379, 277,
        672, 4453, 1800, 3720,
        908, 4217, 2656, 3163
    };
    static const int offsets[2][7] = {
        { 259, 2693, 1711, 2087, 2143, 367, 1171 },
        { 389, 3529, 1297, 2731, 2017, 293, 157 }
    };
    p->sr = GetLocalSr(&p->h);
    if (!(p->sr >= 8000 && p->sr <= 384000))
        return csound->InitError(csound, "dplate: sample rate outside 8000..384000 Hz");
    p->scale = p->sr / 29761.0;
    p->smooth = -expm1(-1.0 / (.03 * p->sr));
    for (int i = 0; i < PLATE_LINES; ++i) {
        p->length[i] = round(samples[i] * p->scale);
        amb_size(&p->line[i], p->length[i] + .001 * p->sr);
    }
    for (int side = 0; side < 2; ++side)
        for (int j = 0; j < 7; ++j)
            p->taps[side][j] = (int)round(p->scale * offsets[side][j]);
    p->input_lp = p->tank_lp[0] = p->tank_lp[1] = 0;
    amb_osc_init(&p->osc[0], 0);
    amb_osc_init(&p->osc[1], .25);
    amb_color_init(&p->tone, p->sr, csound->Get0dBFS(csound));
    p->started = 0;
    return amb_alloc(csound, &p->memory, p->line, PLATE_LINES);
}

/* Signed pickup positions in reference samples, relative to the two arms.
   Read before writing, including the internal state of the fixed allpass. */
static double pickup(const AmbDelay *primary, const AmbDelay *opposite, const int *t)
{
    return amb_tap(&primary[TANK_LONG], t[0])
         + amb_tap(&primary[TANK_LONG], t[1])
         - amb_tap(&primary[TANK_FIXED], t[2])
         + amb_tap(&primary[TANK_RETURN], t[3])
         - amb_tap(&opposite[TANK_LONG], t[4])
         - amb_tap(&opposite[TANK_FIXED], t[5])
         - amb_tap(&opposite[TANK_RETURN], t[6]);
}

static int32_t plate_perf(CSOUND *csound, Plate *p)
{
    (void)csound;
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const double gain = .985 * amb_clamp(*p->decay, 0, 1);
    const double damp = 1 - pow(amb_clamp(*p->damping, 0, .999), 1 / p->scale);
    const double band = 1 - pow(1 - amb_clamp(*p->bandwidth, .001, 1), 1 / p->scale);
    const double scatter = amb_clamp(*p->diffusion, 0, 1);
    const double depth = .001 * p->sr * amb_clamp(*p->depth, 0, 1);
    const double color = *p->color;
    AmbDelay *arm[] = { p->line + INPUTS, p->line + INPUTS + ARM };

    for (uint32_t n = 0; n < block; ++n) {
        if (n < first || n >= end) {
            p->left[n] = p->right[n] = 0;
            continue;
        }
        const double step = p->started ? p->smooth : 1;
        p->started = 1;
        const double g = follow(&p->gain, gain, step);
        const double a = follow(&p->damp, damp, step);
        const double d = follow(&p->scatter, scatter, step);
        const double excursion = follow(&p->excursion, depth, step);
        double x = amb_lp(p->input[n], &p->input_lp, follow(&p->band, band, step));
        for (int i = 0; i < INPUTS; ++i)
            x = amb_allpass(&p->line[i], x, p->length[i], i < 2 ? -0.94*d : -0.81*d);

        double left = .22 * pickup(arm[1], arm[0], p->taps[0]);
        double right = .22 * pickup(arm[0], arm[1], p->taps[1]);
        /* Capture both returns before either arm advances. */
        double back[2];
        for (int i = 0; i < 2; ++i)
            back[i] = amb_tap(&arm[i][TANK_RETURN], (int)p->length[INPUTS + ARM*i + TANK_RETURN]);
        for (int i = 0; i < 2; ++i) {
            AmbDelay *line = arm[i];
            const double *len = p->length + INPUTS + ARM*i;
            const double shift = excursion * amb_osc(&p->osc[i], .83, p->sr);
            const double y = amb_allpass(&line[TANK_MOVING], x + g*back[1-i], len[TANK_MOVING] + shift, .89*d);
            const double z = amb_tap(&line[TANK_LONG], (int)len[TANK_LONG]);
            amb_write(&line[TANK_LONG], y);
            const double filtered = amb_lp(z, &p->tank_lp[i], a);
            const double out = amb_allpass(&line[TANK_FIXED], g*filtered, len[TANK_FIXED], -.66*d);
            amb_write(&line[TANK_RETURN], out);
        }
        amb_color(&p->tone, color, &left, &right);
        p->left[n] = (cs_float)left;
        p->right[n] = (cs_float)right;
    }
    return OK;
}

enum { TAPS = 20, STAGES = 5, LOOPS = 8, PRE = 2 + 2 * STAGES, BLOOM_LINES = PRE + LOOPS };

typedef struct {
    OPDS h;
    cs_float *left, *right, *in_l, *in_r, *rt, *attack, *diffusion, *rate, *depth, *color;
    AUXCH memory;
    AmbDelay line[BLOOM_LINES];
    double length[BLOOM_LINES], sr, smooth, alpha;
    AmbLFO osc[LOOPS];
    AmbColor tone;
    double lp[LOOPS], gain[LOOPS], scatter, speed, excursion;
    double current, next, fade;
    int started;
} Bloom;

static int32_t bloom_init(CSOUND *csound, Bloom *p)
{
    static const double times[2 * STAGES + LOOPS] = {
        .0053, .0117, .0181, .0313, .0489,
        .0071, .0097, .0229, .0281, .0437,
        .0397, .0451, .0513, .0589, .0677, .0733, .0821, .0937
    };
    p->sr = GetLocalSr(&p->h);
    if (!(p->sr >= 8000 && p->sr <= 384000))
        return csound->InitError(csound, "bloomverb: sample rate outside 8000..384000 Hz");
    p->smooth = -expm1(-1.0 / (.04 * p->sr));
    p->alpha = amb_alpha(12500, p->sr);
    for (int i = 0; i < BLOOM_LINES; ++i) {
        p->length[i] = i < 2 ? 4*p->sr : round(times[i-2] * p->sr);
        amb_size(&p->line[i], p->length[i] + .003 * p->sr);
    }
    for (int i = 0; i < LOOPS; ++i) {
        amb_osc_init(&p->osc[i], i * .125);
        p->lp[i] = 0;
    }
    amb_color_init(&p->tone, p->sr, csound->Get0dBFS(csound));
    p->started = 0;
    return amb_alloc(csound, &p->memory, p->line, BLOOM_LINES);
}

/* Staggered, energy-normalized reflections with more power near the end.
   The first tap always uses the current input. */
static double swell(const AmbDelay *history, double x, double span)
{
    static const double position[TAPS] = {
        0, .082, .123, .164, .237, .299, .326, .387, .432, .507,
        .547, .607, .654, .689, .742, .803, .831, .927, .958, 1
    };
    static const int polarity[TAPS] = {
        1,-1,-1,1,-1,1,1,-1,1,-1, 1,1,-1,-1,1,-1,-1,1,-1,1
    };
    if (span < 16)
        return x;
    double sum = x, energy = 1;
    for (int j = 1; j < TAPS; ++j) {
        const double w = 1 + 14 * position[j];
        sum += polarity[j] * w * amb_tap(history, (int)round(span * position[j]));
        energy += w*w;
    }
    return sum / sqrt(energy);
}

static int32_t bloom_perf(CSOUND *csound, Bloom *p)
{
    (void)csound;
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const double rt = amb_clamp(*p->rt, .5, 60);
    const double attack = amb_clamp(*p->attack, 0, 4) * p->sr;
    const double scatter = amb_clamp(*p->diffusion, 0, 1);
    const double rate = amb_clamp(*p->rate, 0, 2);
    const double depth = .003 * p->sr * amb_clamp(*p->depth, 0, 1);
    const double color = *p->color;
    double gain[LOOPS];
    for (int i = 0; i < LOOPS; ++i)
        gain[i] = amb_gain(p->length[PRE+i] / p->sr, rt);
    for (uint32_t n = 0; n < block; ++n) {
        if (n < first || n >= end) {
            p->left[n] = p->right[n] = 0;
            continue;
        }
        if (!p->started) {
            p->current = p->next = attack;
            p->fade = 1;
            p->scatter = scatter;
            p->speed = rate;
            p->excursion = depth;
            memcpy(p->gain, gain, sizeof(gain));
            p->started = 1;
        }
        if (p->fade >= 1 && attack != p->current) {
            p->next = attack;
            p->fade = 0;
        }
        const double d = follow(&p->scatter, scatter, p->smooth);
        const double hz = follow(&p->speed, rate, p->smooth);
        const double excursion = follow(&p->excursion, depth, p->smooth);
        double input[] = { p->in_l[n], p->in_r[n] };
        for (int side = 0; side < 2; ++side) {
            AmbDelay *history = &p->line[side];
            double x = swell(history, input[side], p->current);
            if (p->fade < 1)
                x += p->fade * (swell(history, input[side], p->next) - x);
            amb_write(history, input[side]);
            for (int j = 0; j < STAGES; ++j) {
                const int idx = 2 + STAGES*side + j;
                x = amb_allpass(&p->line[idx], x, p->length[idx], (j % 2 ? -.72 : .83)*d);
            }
            input[side] = x;
        }
        if (p->fade < 1) {
            p->fade += 1 / (.04 * p->sr);
            if (p->fade >= 1)
                p->current = p->next;
        }

        /* Orthogonal reflection about the common mode. Use distinct signed
           stereo projections for the input and the return. */
        double y[LOOPS], sum = 0;
        for (int i = 0; i < LOOPS; ++i) {
            const double shift = excursion * amb_osc(&p->osc[i], hz * (.61 + .103*i), p->sr);
            const double x = amb_read(&p->line[PRE+i], p->length[PRE+i] + shift);
            y[i] = amb_lp(x, &p->lp[i], p->alpha) * follow(&p->gain[i], gain[i], p->smooth);
            sum += y[i];
        }
        double left = 0, right = 0;
        for (int i = 0; i < LOOPS; ++i) {
            const double feed = (i & 2 ? -.5 : .5) * input[i & 1];
            amb_write(&p->line[PRE+i], feed + y[i] - .25 * sum);
            left += (i & 4 ? -1 : 1) * y[i];
            right += (i & 1 ? -1 : 1) * y[i];
        }
        left *= .48;
        right *= .48;
        amb_color(&p->tone, color, &left, &right);
        p->left[n] = (cs_float)left;
        p->right[n] = (cs_float)right;
    }
    return OK;
}

int32_t tank_register(CSOUND *csound)
{
    static OENTRY opcodes[] = {
        {.opname = "dplate", .dsblksiz = sizeof(Plate), .outypes = "aa",
         .intypes = "akkkkkO", .init = (SUBR)plate_init, .perf = (SUBR)plate_perf},
        {.opname = "bloomverb", .dsblksiz = sizeof(Bloom), .outypes = "aa",
         .intypes = "aakkkkkO", .init = (SUBR)bloom_init, .perf = (SUBR)bloom_perf}
    };
    return csound->AppendOpcodes(csound, opcodes, 2);
}
