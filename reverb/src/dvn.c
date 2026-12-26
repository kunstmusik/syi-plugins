/* SPDX-License-Identifier: Apache-2.0 */
/* Classic, extended and binaural DVN. Generate a fixed pair of kernels
   at init, then run the same stereo partitioned convolution for both.
   Algorithm references and UDO provenance are in ../research/DVN.md. */
#include "dvn.h"
#include <math.h>
#include <string.h>

enum { HOP = 256, COLORS = 9, BOX = 128, DC_DELAY = 2*(BOX-1) };

typedef struct {
    double sr, density, brightness, seed;
    int length;
    const FUNC *gain_table, *color_table;
    enum { INDEPENDENT, JITTER, CROSS_MIX } spatial;
    double width_ms;
    const FUNC *width_table;
} Schedule;

/* Preserve dvn_reverb.orc's independent width, jitter and polarity streams.
   Separate products avoid fusing the hash's phase calculation. */
static double noise(double seed, int index)
{
    volatile double offset = seed * 59.173;
    volatile double angle = index * 31.417;
    const double value = fabs(sin(offset + angle) * 12731.348);
    return value - floor(value);
}

static double polarity(double seed, int pulse)
{
    return noise(seed + 17, pulse + 41) < 0.5 ? -1 : 1;
}

/* Fold the UDO's default dcblock2 into the classic kernel. Subtract four
   cascaded boxcar averages from the group-delay-aligned original. */
static void dc_block(cs_float *ir, int length)
{
    double history[4][BOX] = {{0}}, sums[4] = {0}, delay[DC_DELAY] = {0};
    for (int n = 0; n < length; ++n) {
        const double original = delay[n % DC_DELAY];
        double x = ir[n];
        delay[n % DC_DELAY] = x;
        for (int j = 0; j < 4; ++j) {
            sums[j] += x - history[j][n % BOX];
            history[j][n % BOX] = x;
            x = sums[j] / BOX;
        }
        ir[n] = (cs_float)(original - x);
    }
}

static void classic_ir(const Schedule *s, double seed, cs_float *ir, int capacity)
{
    const double end_density = 0.25 * s->density;
    const double width48 = 24 + floor((1 - s->brightness) * 96);
    const int width_end = (int)round(width48 * s->sr / 48000);
    const double leak = pow(1 - 1.0/4096, 48000 / s->sr);
    const int estimate = (int)fmax(2, floor(0.625 * s->density * s->length / s->sr));

    int pos = 0;
    double grid = 0;
    for (int m = 0; grid < s->length; ++m) {
        /* As in the UDO, the preceding onset determines this cell's size. */
        const double t = (double)pos / (s->length - 1);
        const double density = fmax(80, s->density + (end_density - s->density) * t);
        const double step = s->sr / density;
        const int limit = (int)fmin(step, 1 + floor((width_end - 1) * pow(t, 2.4)));
        const int width = 1 + (int)(noise(seed + 5, m * 13 + 1) * limit);
        const int slots = (int)step - width + 1;
        pos = (int)grid + (int)(noise(seed + 11, m * 17 + 3) * slots);
        if (pos >= s->length) break;
        const double gain = exp(log(0.001) * m / (estimate - 1));
        double x = 500 * polarity(seed, m) * gain / (limit * density);
        /* The leaky running sum's impulse is a finite geometric pulse. */
        for (int j = 0; j < width; ++j) {
            ir[pos+j] += (cs_float)x;
            x *= leak;
        }
        grid += step;
    }
    dc_block(ir, capacity);
}

/* Linear, non-wrapping lookup. Ignore any periodic guard point. */
static double sample_table(const FUNC *table, double t)
{
    const double index = t * (table->flen - 1);
    const uint32_t i = (uint32_t)index;
    const double a = table->ftable[i];
    if (i + 1 >= table->flen) return a;
    return a + (index - i) * (table->ftable[i+1] - a);
}

typedef struct {
    double pole, scale;
    int length, last;
} Color;

/* A bank of energy-normalized, double-pole lowpasses plus a unit impulse.
   For h[n]=(n+1)*r^n, sum(h^2)=(1+r^2)/(1-r^2)^3. */
static void make_bank(Color *bank, double sr)
{
    for (int i = 0; i < COLORS-1; ++i) {
        const double f = 250 * pow(0.4 * sr / 250, (double)i / (COLORS-2));
        const double decay = 6.283185307179586 * f / sr;
        const double r = exp(-decay), a = 1 - r*r;
        bank[i] = (Color){r, sqrt(a*a*a / (1 + r*r)), (int)ceil(14 / decay), -1};
    }
    bank[COLORS-1] = (Color){0, 1, 1, -1};
}

/* Greedy EDVN routing. Only the two neighboring colors have nonzero
   weights. Favor a color the longer it has waited since its last pulse. */
static Color *select_color(Color *bank, double brightness, double seed, int m)
{
    const double index = brightness * (COLORS-1);
    int i = (int)index;
    if (i < COLORS-1) {
        const double blend = index - i;
        const double a = m - bank[i].last + 0.1 * noise(seed + 5, 2*m);
        const double b = m - bank[i+1].last + 0.1 * noise(seed + 5, 2*m+1);
        if (b * blend > a * (1 - blend)) ++i;
    }
    bank[i].last = m;
    return &bank[i];
}

/* Binaural DVN, Fagerström et al. (DAFx24), §§2.2, 3 and 4.4.
   Use the same quantized Hann distribution in both constructions. */
static double radius_at(const Schedule *s, double t)
{
    const double scale = s->width_table ? sample_table(s->width_table, t) : 1;
    return scale * s->width_ms * (s->sr / 1000);
}

/* Probability that the absolute offset, rounded to samples, is <= k. */
static double offset_cdf(int k, double radius)
{
    const double pi = 3.141592653589793;
    if (k + 0.5 >= radius) return 1;
    const double x = (k + 0.5) / radius;
    return x + sin(pi*x) / pi;
}

static int jitter_position(const Schedule *s, int pos, double t, int m)
{
    const double radius = radius_at(s, t);
    const double u = 2 * noise(s->seed + 29, 23*m + 7) - 1;
    int lo = 0, hi = (int)round(radius);
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (fabs(u) <= offset_cdf(mid, radius)) hi = mid;
        else lo = mid + 1;
    }
    /* Reflect rather than piling displaced pulses on the two endpoints.
       The maximum offset is at most half the shortest supported IR. */
    int right = pos + (u < 0 ? -lo : lo);
    if (right < 0) right = -right;
    if (right >= s->length) right = 2*(s->length-1) - right;
    return right;
}

static void add_pulse(cs_float *ir, int remaining, const Color *color, double x)
{
    for (int j = 0; j < color->length && j < remaining; ++j) {
        ir[j] += (cs_float)((j+1) * x);
        x *= color->pole;
    }
}

static void extended_ir(const Schedule *s, double seed, cs_float *ir)
{
    Color bank[COLORS];
    make_bank(bank, s->sr);
    const double step = s->sr / s->density;
    for (int m = 0; m * step < s->length; ++m) {
        const int start = (int)(m * step);
        const int end = (int)fmin(s->length, (m + 1) * step);
        const int pos = start + (int)(noise(seed + 11, m * 17 + 3) * (end - start));
        const double t = (double)pos / (s->length - 1);
        const double db = sample_table(s->gain_table, t);
        const double brightness = sample_table(s->color_table, t);
        Color *color = select_color(bank, brightness, seed, m);
        const double x = polarity(seed, m) * color->scale * pow(10, db / 20);
        add_pulse(ir + pos, s->length - pos, color, x);
        if (s->spatial != INDEPENDENT) {
            /* Jitter shares the sign and shifts the second onset. Mixing
               keeps the onset and independently flips the second sign. */
            const int r = s->spatial == JITTER ? jitter_position(s, pos, t, m) : pos;
            const double y = s->spatial == JITTER ? x : x * polarity(seed + 110, m);
            add_pulse(ir + s->length + r, s->length - r, color, y);
        }
    }
}

/* Transform the symmetric offset probabilities into the normalized
   cross spectrum. Its squared magnitude is the coherence target. */
static void mix_gains(CSOUND *csound, VelvetVerb *p, double radius, cs_float *g)
{
    const int n = p->mix_size;
    memset(g, 0, n*sizeof(*g));
    double previous = offset_cdf(0, radius);
    g[0] = (cs_float)previous;
    for (int k = 1; k <= (int)round(radius); ++k) {
        const double prob = offset_cdf(k, radius);
        g[k] = g[n-k] = (cs_float)(0.5 * (prob - previous));
        previous = prob;
    }
    csound->RealFFT(csound, p->mix_forward, g);
    /* Two arrays in packed real FFT order. DC and Nyquist are real. */
    for (int k = 0; k < n; k += k < 2 ? 1 : 2) {
        const double r = fmin(1, fabs(g[k]));
        g[k] = (cs_float)sqrt(0.5 * (1+r));
        g[n+k] = (cs_float)sqrt(0.5 * (1-r));
        if (k >= 2) {
            g[k+1] = g[k];
            g[n+k+1] = g[n+k];
        }
    }
}

/* Apply the two coherence filters once, at init. Overlapping Hann windows
   sum to one. Zero padding on both sides allows for zero-phase filtering.
   For changing widths, design each window's pair at its center time. */
static int32_t cross_mix(CSOUND *csound, VelvetVerb *p, const Schedule *s, cs_float *ir)
{
    int n = 1;
    while (n < 0.08 * s->sr) n *= 2;
    if (p->mix_size != n || !p->mix_forward || !p->mix_inverse) {
        p->mix_forward = csound->RealFFTSetup(csound, n, FFT_FWD);
        p->mix_inverse = csound->RealFFTSetup(csound, n, FFT_INV);
        if (!p->mix_forward || !p->mix_inverse)
            return csound->InitError(csound, "bdvnverb: cannot prepare mixing FFTs");
        p->mix_size = n;
    }
    const int hop = n/4, len = s->length;
    cs_float *tmp = csound->Calloc(csound, (2*len + 4*n + 2*hop)*sizeof(cs_float));
    if (!tmp) return csound->InitError(csound, "bdvnverb: cannot allocate mixing buffers");
    cs_float *mid = tmp + 2*len, *side = mid + n, *g = side + n, *window = g + 2*n;
    for (int j = 0; j < 2*hop; ++j)
        window[j] = (cs_float)(0.5 - 0.5*cos(3.141592653589793 * j / hop));
    double last = -1;
    for (int center = 0; center < len + hop; center += hop) {
        const double radius = radius_at(s, fmin(1, (double)center / (len-1)));
        if (radius != last) mix_gains(csound, p, radius, g);
        last = radius;
        memset(mid, 0, 2*n*sizeof(*mid));
        for (int j = 0; j < 2*hop; ++j) {
            const int i = center - hop + j;
            if (i < 0 || i >= len) continue;
            mid[hop+j] = window[j] * ir[i];
            side[hop+j] = window[j] * ir[len+i];
        }
        csound->RealFFT(csound, p->mix_forward, mid);
        csound->RealFFT(csound, p->mix_forward, side);
        for (int k = 0; k < n; ++k) {
            mid[k] *= g[k];
            side[k] *= g[n+k];
        }
        csound->RealFFT(csound, p->mix_inverse, mid);
        csound->RealFFT(csound, p->mix_inverse, side);
        for (int k = 0; k < n; ++k) {
            const int i = center - 2*hop + k;
            if (i < 0 || i >= len) continue;
            tmp[i] += mid[k] + side[k];
            tmp[len+i] += mid[k] - side[k];
        }
    }
    memcpy(ir, tmp, 2*len*sizeof(*ir));
    csound->Free(csound, tmp);
    return OK;
}

static void finish_ir(const Schedule *s, cs_float *ir, double peak)
{
    /* Taper the final millisecond, including any filter tails. Preserve
       absolute dB offsets while balancing both channels independently. */
    const int taper = (int)round(0.001 * s->sr);
    for (int j = 0; j < taper; ++j)
        ir[s->length-1-j] *= (cs_float)(0.5 - 0.5*cos(3.141592653589793 * j / taper));
    double energy = 0;
    for (int i = 0; i < s->length; ++i) energy += (double)ir[i] * ir[i];
    if (energy > 0) {
        const double scale = peak / sqrt(2 * energy);
        for (int i = 0; i < s->length; ++i) ir[i] = (cs_float)(scale * ir[i]);
    }
}

static int32_t prepare(CSOUND *csound, VelvetVerb *p, Schedule *s)
{
    s->sr = GetLocalSr(&p->h);
    const double seconds = *p->seconds;
    if (!(s->sr >= 8000 && s->sr <= 384000))
        return csound->InitError(csound, "DVN: expected 8000 to 384000 Hz");
    if (!(seconds >= (cs_float).02 && seconds <= 30 && seconds * s->sr <= 4194304))
        return csound->InitError(csound, "DVN: expected .02 to 30 seconds, up to 4194304 samples");
    if (!(s->density >= 100 && s->density <= s->sr))
        return csound->InitError(csound, "DVN: density must be between 100 and the sample rate");
    if (!(s->seed >= 0 && s->seed <= INT32_MAX && s->seed == floor(s->seed)))
        return csound->InitError(csound, "DVN: expected a nonnegative 32-bit integer seed");
    s->length = (int)round(seconds * s->sr);

    int capacity = s->length;
    double peak = 1;
    if (s->gain_table) {
        double max_db = -120;
        for (uint32_t i = 0; i < s->gain_table->flen; ++i)
            max_db = fmax(max_db, s->gain_table->ftable[i]);
        peak = pow(10, max_db / 20);
    } else {
        /* Preserve the entire last pulse and the four boxcar tails. */
        capacity += (int)ceil(120 * s->sr / 48000) - 1 + 4*(BOX-1);
    }
    cs_float *kernels = csound->Calloc(csound, 2 * (size_t)capacity * sizeof(cs_float));
    if (!kernels) return csound->InitError(csound, "DVN: cannot allocate kernels");
    int32_t result = OK;
    if (s->gain_table) {
        extended_ir(s, s->seed, kernels);
        if (s->spatial == INDEPENDENT) extended_ir(s, s->seed + 110, kernels + capacity);
        if (s->spatial == CROSS_MIX) result = cross_mix(csound, p, s, kernels);
        finish_ir(s, kernels, peak);
        finish_ir(s, kernels + capacity, peak);
    } else {
        classic_ir(s, s->seed, kernels, capacity);
        classic_ir(s, s->seed + 110, kernels + capacity, capacity);
    }
    if (result == OK) result = stereo_conv_init(csound, &p->engine, 1, HOP, capacity, kernels);
    csound->Free(csound, kernels);
    return result;
}

int32_t dvn_init(CSOUND *csound, VelvetVerb *p)
{
    Schedule s = {.density = *p->args[0], .brightness = *p->args[1], .seed = *p->args[2]};
    if (!(s.brightness >= 0 && s.brightness <= 1))
        return csound->InitError(csound, "dvnverb: brightness must be in 0..1");
    return prepare(csound, p, &s);
}

static const FUNC *curve(CSOUND *csound, cs_float *number, double lo, double hi)
{
    if (!(*number >= 1 && (double)*number <= INT32_MAX && *number == floor(*number))) return NULL;
    const FUNC *ft = csound->FTFind(csound, number);
    if (!ft || !ft->flen || !ft->ftable) return NULL;
    for (uint32_t i = 0; i < ft->flen; ++i)
        if (!(ft->ftable[i] >= lo && ft->ftable[i] <= hi)) return NULL;
    return ft;
}

static int32_t extended_init(CSOUND *csound, VelvetVerb *p, int binaural)
{
    Schedule s = {.density = *p->args[2], .seed = *p->args[3]};
    const char *name = binaural ? "bdvnverb" : "edvnverb";
    s.gain_table = curve(csound, p->args[0], -120, 0);
    if (!s.gain_table)
        return csound->InitError(csound, "%s: expected a gain table in -120..0 dB", name);
    s.color_table = curve(csound, p->args[1], 0, 1);
    if (!s.color_table)
        return csound->InitError(csound, "%s: expected a brightness table in 0..1", name);
    if (binaural) {
        s.width_ms = *p->args[4];
        const double mode = *p->args[5];
        if (!(s.width_ms >= 0 && s.width_ms <= 10))
            return csound->InitError(csound, "bdvnverb: width must be in 0..10 ms");
        if (mode != 0 && mode != 1)
            return csound->InitError(csound, "bdvnverb: mode must be 0 (jitter) or 1 (cross-mix)");
        s.spatial = mode == 0 ? JITTER : CROSS_MIX;
        if (*p->args[6] != 0) {
            s.width_table = curve(csound, p->args[6], 0, 1);
            if (!s.width_table)
                return csound->InitError(csound, "bdvnverb: expected a width table in 0..1");
        }
    }
    return prepare(csound, p, &s);
}

int32_t edvn_init(CSOUND *csound, VelvetVerb *p)
{
    return extended_init(csound, p, 0);
}

int32_t bdvn_init(CSOUND *csound, VelvetVerb *p)
{
    return extended_init(csound, p, 1);
}

int32_t dvn_perf(CSOUND *csound, VelvetVerb *p)
{
    stereo_conv_process(csound, &p->engine, &p->h, p->input, p->left, p->right);
    return OK;
}
