/* SPDX-License-Identifier: Apache-2.0 */
/* Two stereo feedback delay networks. Design notes in ../research/HALLS.md. */
#include "ambience.h"

enum {
    PATHS = 8, DIFFUSERS = 4, REFLECTIONS = 16,
    EARLY = PATHS, LATE = EARLY + 2 * DIFFUSERS, HISTORY = LATE + PATHS,
    LINE_COUNT = HISTORY + 2
};

typedef struct {
    AmbLFO oscillator;
    uint32_t seed;
    double phase, start, target;
    double length, diffuser, tap[2];
    double bass_state, treble_state;
} Path;

typedef struct {
    double bass, middle, treble, rate, depth, shape, spread;
} Controls;

typedef struct {
    OPDS h;
    cs_float *out_l, *out_r, *in_l, *in_r, *rt, *tone, *high_or_spin;
    cs_float *rate_or_wander, *depth_or_shape, *size_or_spread, *color_or_size, *color;
    AUXCH aux;
    AmbDelay line[LINE_COUNT];
    Path path[PATHS];
    AmbColor finish;
    Controls current;
    double early[2][DIFFUSERS], sr, loop_time, bass_split, treble_split, slew;
    int started;
} Hall;

static const double speeds[PATHS] = {0.61, 1.13, 0.83, 1.47, 0.71, 1.29, 1.01, 0.49};

static double next_position(Path *path)
{
    path->seed = path->seed * 1664525u + 1013904223u;
    return path->seed / 2147483648.0 - 1.0;
}

static double drift(Path *path, double step)
{
    path->phase += step;
    if (path->phase >= 1.0) {
        path->phase -= 1.0;
        path->start = path->target;
        path->target = next_position(path);
    }
    double t = path->phase;
    return path->start + (path->target - path->start) * t * t * (3 - 2 * t);
}

static int32_t hall_init(CSOUND *csound, Hall *p, int wander)
{
    static const double length_ms[2][PATHS] = {
        {33.17, 51.43, 39.67, 62.51, 47.09, 73.81, 57.37, 83.93},
        {23.71, 32.83, 46.19, 29.27, 57.13, 38.59, 69.23, 51.97}
    };
    static const double late_ms[PATHS] = {5.11, 9.73, 2.83, 7.91, 12.37, 4.01, 6.59, 3.41};
    static const double early_ms[2][DIFFUSERS] = {
        {1.43, 4.73, 8.69, 13.97}, {2.09, 3.37, 7.31, 16.43}
    };
    const double sr = GetLocalSr(&p->h);
    const double size = wander ? *p->color_or_size : *p->size_or_spread;
    if (!(sr >= 8000 && sr <= 384000))
        return csound->InitError(csound, "halls: expected 8000 to 384000 Hz");
    if (!(size >= 0.4 && size <= 2))
        return csound->InitError(csound, "halls: expected iSize between 0.4 and 2");

    p->sr = sr;
    p->slew = amb_alpha(7, sr);
    p->started = 0;
    p->loop_time = 0;
    const double bass = tan(3.141592653589793 * 310 / sr);
    const double treble = tan(3.141592653589793 * fmin(4200, sr * 0.35) / sr);
    p->bass_split = bass / (1 + bass);
    p->treble_split = treble / (1 + treble);
    const double scale = 0.001 * size * sr;
    for (int ch = 0; ch < 2; ++ch) {
        for (int j = 0; j < DIFFUSERS; ++j) {
            double samples = round(scale * early_ms[ch][j] * (wander ? 0.63 : 1));
            p->early[ch][j] = samples;
            amb_size(&p->line[EARLY + ch * DIFFUSERS + j], samples);
        }
        amb_size(&p->line[HISTORY + ch], wander ? 0.4 * sr + 40 : 81 * scale + 40);
    }
    for (int i = 0; i < PATHS; ++i) {
        Path *path = &p->path[i];
        *path = (Path){0};
        path->length = round(scale * length_ms[wander][i]);
        path->diffuser = round(scale * late_ms[i]);
        p->loop_time += (path->length + path->diffuser) / (PATHS * sr);
        amb_size(&p->line[i], path->length + sr * 0.005);
        amb_size(&p->line[LATE + i], path->diffuser);
        double fraction = 0.22 + 0.075 * ((i * 3) % PATHS);
        path->tap[0] = round(path->length * fraction);
        path->tap[1] = round(path->length * (0.92 - 0.7 * fraction));
        amb_osc_init(&path->oscillator, i * 0.38196601125 - floor(i * 0.38196601125));
        path->seed = 0x342941abu + 0x9652c55du * (uint32_t)i;
        path->start = next_position(path);
        path->target = next_position(path);
        path->phase = i / (double)PATHS;
    }
    amb_color_init(&p->finish, sr, csound->Get0dBFS(csound));
    return amb_alloc(csound, &p->aux, p->line, LINE_COUNT);
}

static int32_t lush_init(CSOUND *csound, Hall *p) { return hall_init(csound, p, 0); }
static int32_t wander_init(CSOUND *csound, Hall *p) { return hall_init(csound, p, 1); }

static Controls targets(Hall *p, int wander)
{
    double rt = amb_clamp(*p->rt, 0.15, 60);
    double bass = wander ? 1 : amb_clamp(*p->tone, 0.25, 3);
    double high = wander ? 1 - 0.95 * amb_clamp(*p->tone, 0, 1)
                         : amb_clamp(*p->high_or_spin, 0.05, 1);
    Controls c;
    c.bass = amb_gain(p->loop_time, rt * bass);
    c.middle = amb_gain(p->loop_time, rt);
    c.treble = amb_gain(p->loop_time, rt * high);
    c.rate = amb_clamp(wander ? *p->high_or_spin : *p->rate_or_wander, 0, 3);
    c.depth = amb_clamp(wander ? *p->rate_or_wander : *p->depth_or_shape, 0, 5);
    c.shape = wander ? amb_clamp(*p->depth_or_shape, 0, 1) : 0.61;
    c.spread = wander ? amb_clamp(*p->size_or_spread, 0, 400) * p->sr * 0.001
                      : 0.081 * *p->size_or_spread * p->sr;
    return c;
}

/* First-order shelving section with gains at DC and Nyquist. */
static inline double shelf(double x, double *state, double split, double low, double high)
{
    double delta = split * (x - *state);
    double lp = *state + delta;
    *state = fabs(lp + delta) < 1e-30 ? 0 : lp + delta;
    return high * x + (low - high) * lp;
}

/* Sample two irregular reflection trains. Interpolate between a falling
   envelope and a rising one, normalizing energy before driving the tank. */
static void excite(Hall *p, double feed[PATHS])
{
    static const double time[REFLECTIONS] = {
        0, .031, .114, .186, .236, .344, .369, .458,
        .534, .591, .667, .724, .812, .856, .941, 1
    };
    static const int signs[REFLECTIONS] = {
        1, -1, 1, 1, -1, 1, -1, -1, -1, -1, 1, -1, 1, 1, 1, -1
    };
    double energy = 0;
    for (int j = 0; j < REFLECTIONS; ++j) {
        double t = time[j];
        double weight = 0.06 + (1 - p->current.shape) * (1-t)*(1-t) + p->current.shape * t*t;
        double offset = 3 + 2 * j + t * p->current.spread;
        double x = amb_read(&p->line[HISTORY + (j & 1)], offset);
        if (j < PATHS) feed[j] = 0;
        feed[j % PATHS] += signs[j] * weight * x;
        energy += weight * weight;
    }
    double norm = 1 / sqrt(energy);
    for (int i = 0; i < PATHS; ++i) feed[i] *= norm;
}

static void mix_paths(double x[PATHS], int wander)
{
    if (wander) {
        double sum = 0;
        for (int i = 0; i < PATHS; ++i) sum += x[i];
        for (int i = 0; i < PATHS; ++i) x[i] -= 0.25 * sum;
    } else {
        for (int stride = 1; stride < PATHS; stride *= 2) {
            for (int group = 0; group < PATHS; group += stride * 2) {
                for (int j = group; j < group + stride; ++j) {
                    double a = x[j], b = x[j + stride];
                    x[j] = a + b;
                    x[j + stride] = a - b;
                }
            }
        }
        for (int i = 0; i < PATHS; ++i) x[i] *= 0.35355339059327376;
    }
}

static int32_t hall_perf(Hall *p, int wander)
{
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const double color = wander ? *p->color : *p->color_or_size;
    Controls target = targets(p, wander);
    Controls *c = &p->current;
    if (!p->started) {
        *c = target;
        p->started = 1;
    }
    for (uint32_t n = 0; n < block; ++n) {
        if (n < first || n >= end) {
            p->out_l[n] = p->out_r[n] = 0;
            continue;
        }
        amb_lp(target.bass, &c->bass, p->slew);
        amb_lp(target.middle, &c->middle, p->slew);
        amb_lp(target.treble, &c->treble, p->slew);
        amb_lp(target.rate, &c->rate, p->slew);
        amb_lp(target.depth, &c->depth, p->slew);
        amb_lp(target.shape, &c->shape, p->slew);
        amb_lp(target.spread, &c->spread, p->slew);

        double input[2] = {p->in_l[n], p->in_r[n]};
        for (int ch = 0; ch < 2; ++ch) {
            double x = isfinite(input[ch]) ? input[ch] : 0;
            for (int j = 0; j < DIFFUSERS; ++j) {
                AmbDelay *d = &p->line[EARLY + ch * DIFFUSERS + j];
                x = amb_allpass(d, x, p->early[ch][j], (j & 1) ? -0.64 : 0.71);
            }
            amb_write(&p->line[HISTORY + ch], x);
        }
        double feed[PATHS], loop[PATHS], left = 0, right = 0;
        excite(p, feed);
        double bass_ratio = c->bass / c->middle;
        for (int i = 0; i < PATHS; ++i) {
            Path *path = &p->path[i];
            AmbDelay *d = &p->line[i];
            double rate = c->rate * speeds[i];
            double motion = wander ? drift(path, rate / p->sr)
                                   : amb_osc(&path->oscillator, rate, p->sr);
            double shift = p->sr * 0.001 * c->depth * motion;
            double x = amb_read(d, path->length + shift * (wander ? 0.22 : 1));
            x = shelf(x, &path->bass_state, p->bass_split, bass_ratio, 1);
            loop[i] = shelf(x, &path->treble_state, p->treble_split, c->middle, c->treble);

            double a = amb_tap(d, (int)path->tap[0]);
            double b = amb_tap(d, (int)path->tap[1]);
            if (wander) {
                double pan = motion * c->depth * 0.2;
                double scale = 1 / sqrt(1 + pan * pan);
                double u = (a + pan * b) * scale;
                b = (b - pan * a) * scale;
                a = u;
            }
            left += (i & 2) ? -a : a;
            right += (i & 4) ? -b : b;
        }
        mix_paths(loop, wander);
        for (int i = 0; i < PATHS; ++i) {
            double x = feed[i] + loop[(i + 3) % PATHS];
            double y = amb_allpass(&p->line[LATE + i], x, p->path[i].diffuser,
                                   (i & 1) ? 0.57 : -0.61);
            amb_write(&p->line[i], y);
        }
        double gain = 0.46 * sqrt(1 - c->middle * c->middle);
        left *= gain;
        right *= gain;
        amb_color(&p->finish, color, &left, &right);
        p->out_l[n] = left;
        p->out_r[n] = right;
    }
    return OK;
}

static int32_t lush_perf(CSOUND *csound, Hall *p)
{
    (void)csound;
    return hall_perf(p, 0);
}

static int32_t wander_perf(CSOUND *csound, Hall *p)
{
    (void)csound;
    return hall_perf(p, 1);
}

int32_t halls_register(CSOUND *csound)
{
    static OENTRY opcodes[] = {
        {.opname = "lushhall", .dsblksiz = sizeof(Hall), .outypes = "aa",
         .intypes = "aakkkkkiO", .init = (SUBR)lush_init, .perf = (SUBR)lush_perf},
        {.opname = "wanderhall", .dsblksiz = sizeof(Hall), .outypes = "aa",
         .intypes = "aakkkkkkiO", .init = (SUBR)wander_init, .perf = (SUBR)wander_perf}
    };
    return csound->AppendOpcodes(csound, opcodes, 2);
}
