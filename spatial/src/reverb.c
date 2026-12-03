/* 22-line scattering reverb from Sean Costello and Jan Jacob Hofmann's orchestra. */
#include "spatial.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>

/* Delay lengths in samples and the three parameters of each Csound randi. */
static const struct {
    int at44100, at48000, at96000;
    cs_float amplitude, hz, seed;
} lines[REVERB_TAPS] = {
    {1237, 1361, 2111, .0010, 3.124, .06}, {1381, 1499, 2141, .0011, 3.525, .90},
    {1609, 1753, 2269, .0017, 1.115, .70}, {1777, 1933, 2371, .0006, 3.973, .30},
    {1951, 2129, 2467, .0010, 2.341, .63}, {2063, 2243, 2609, .0011, 1.897, .17},
    {1069, 1163, 2699, .0017, 0.891, .19}, { 967, 1051, 2797, .0006, 3.221, .44},
    {1889, 2053, 2909, .0010, 1.891, .88}, {1693, 1693, 3037, .0011, 2.317, .95},
    {1453, 1847, 3169, .0017, 1.091, .36}, {1291, 1409, 3299, .0006, 2.821, .41},
    {1361, 1237, 3389, .0013, 3.441, .13}, {1499, 1861, 3517, .0016, 2.562, .81},
    {1753, 1901, 3613, .0008, 1.855, .15}, {1163, 2063, 3617, .0015, 4.193, .61},
    {1051, 2017, 3719, .0013, 1.644, .29}, {1409, 1949, 3847, .0016, 2.433, .55},
    {1847, 1103, 3943, .0008, 2.333, .83}, {1933, 1213, 4073, .0015, 4.281, .33},
    {1303, 1277, 4201, .0012, 2.665, .27}, {1511, 1801, 4289, .0014, 2.741, .22}
};

static int available_prime(const SPATIAL_REVERB *p, int tap, int n)
{
    if (n < 2) return 0;
    for (int i = 0; i < tap; ++i)
        if (p->lines[i].base_delay == n) return 0;
    for (int d = 2; d <= n / d; ++d)
        if (n % d == 0) return 0;
    return 1;
}

static int delay_samples(const SPATIAL_REVERB *p, int tap, cs_double rate)
{
    if (rate == 44100) return lines[tap].at44100;
    if (rate == 48000) return lines[tap].at48000;
    if (rate == 96000) return lines[tap].at96000;
    const cs_double target = lines[tap].at48000 * rate / 48000.0;
    int low = (int)floor(target), high = low + 1;
    for (;;) {
        const int nearest = target - low <= high - target ? low-- : high++;
        if (available_prime(p, tap, nearest)) return nearest;
    }
}

/* randi's seeded 16-bit recurrence and fixed-point phase are local to each tap. */
static void next_target(REVERB_LINE *line)
{
    line->random = (15625u * line->random + 1u) & 65535u;
    const int bipolar = line->random < 32768 ? (int)line->random : (int)line->random - 65536;
    line->start = line->target;
    line->target = (cs_float)(bipolar / 32768.0);
    line->slope = (cs_float)((line->target - line->start) / FMAXLEN);
}

int32_t spatial_reverb_init(CSOUND *csound, SPATIAL_REVERB *p)
{
    const cs_double sr = GetLocalSr(&p->h), gain = *p->feedback, mod = *p->modulation;
    const cs_double cutoff = *p->cutoff;
    const uint32_t block = GetLocalKsmps(&p->h);
    if (!(sr > 0 && sr < INT_MAX) || !isfinite(gain) || fabs(gain) > 1 ||
        !isfinite(mod) || !(cutoff >= 0 && cutoff <= sr * 0.5))
        return csound->InitError(csound, "spatial_global_reverb: invalid sample rate, feedback, modulation or cutoff");
    if (p->out->dimensions > 1 || (p->out->data &&
        p->out->arrayMemberSize != (int32_t)(block * sizeof(cs_float))) ||
        tabinit(csound, p->out, REVERB_TAPS, p->h.insdshead) != OK)
        return csound->InitError(csound, "spatial_global_reverb: expected a one-dimensional local audio output");

    size_t samples = 0;
    memset(p->lines, 0, sizeof(p->lines));
    for (int c = 0; c < REVERB_TAPS; ++c) {
        REVERB_LINE *line = &p->lines[c];
        line->base_delay = delay_samples(p, c, sr);
        line->depth = lines[c].amplitude * mod * sr;
        if (!(fabs(line->depth) <= line->base_delay - 1))
            return csound->InitError(csound, "spatial_global_reverb: modulation exceeds the shortest available delay");
        line->length = line->base_delay + (int)ceil(fabs(line->depth)) + 2;
        if ((size_t)line->length > SIZE_MAX / sizeof(cs_float) - samples)
            return csound->InitError(csound, "spatial_global_reverb: delay storage too large");
        samples += (size_t)line->length;
        line->target = lines[c].seed;
        line->random = (uint32_t)(line->target * 32768);
        next_target(line);
        cs_double hz = lines[c].hz;
        if (hz < sr) line->increment = (uint32_t)(hz * (cs_float)(FMAXLEN / sr));
        else {
            /* randi draws one target on wrap, even if a sample spans several cycles. */
            line->increment = (uint32_t)MAXLEN + (uint32_t)(fmod(hz, sr) / sr * FMAXLEN);
        }
    }
    const size_t bytes = samples * sizeof(cs_float);
    if (p->memory.size < bytes) csound->AuxAlloc(csound, bytes, &p->memory);
    if (!p->memory.auxp) return csound->InitError(csound, "spatial_global_reverb: cannot allocate delay storage");
    memset(p->memory.auxp, 0, bytes);
    cs_float *buffer = p->memory.auxp;
    for (int c = 0; c < REVERB_TAPS; ++c) {
        p->lines[c].buffer = buffer;
        buffer += p->lines[c].length;
    }
    const cs_double s = sin(3.14159265358979323846 * cutoff / sr);
    const cs_double lowpass = 2 * s / (sqrt(1 + s*s) + s);
    p->feed = lowpass * gain;
    p->pole = 1 - lowpass;
    p->junction = 0;
    return OK;
}

int32_t spatial_reverb_perf(CSOUND *csound, SPATIAL_REVERB *p)
{
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    if (spatial_audio_channels(p->out, block) != REVERB_TAPS)
        return csound->PerfError(csound, &p->h, "spatial_global_reverb: output shape or block size changed");
    cs_float *out = p->out->data;
    if (first || end < block) {
        for (int c = 0; c < REVERB_TAPS; ++c) {
            cs_float *channel = out + (size_t)c * block;
            memset(channel, 0, first * sizeof(*channel));
            memset(channel + end, 0, (block - end) * sizeof(*channel));
        }
    }
    const cs_double tiny = sizeof(cs_float) == sizeof(float) ? FLT_MIN : DBL_MIN;
    for (uint32_t i = first; i < end; ++i) {
        const cs_double drive = (isfinite(p->input[i]) ? p->input[i] : 0) + p->junction;
        cs_double sum = 0;
        for (int c = 0; c < REVERB_TAPS; ++c) {
            REVERB_LINE *line = &p->lines[c];
            const cs_double delay = line->base_delay + line->depth *
                                    (line->start + (cs_float)line->phase * line->slope);
            const int whole = (int)delay;
            int read = line->write - whole;
            if (read < 0) read += line->length;
            const cs_float here = line->buffer[read];
            const cs_float older = line->buffer[read ? read - 1 : line->length - 1];
            const cs_double delayed = here + (older - here) * (delay - whole);
            line->buffer[line->write] = (cs_float)(drive - line->filtered);
            if (++line->write == line->length) line->write = 0;
            line->phase += line->increment;
            if (line->phase >= (uint32_t)MAXLEN) {
                line->phase &= PHMASK;
                next_target(line);
            }
            cs_double wet = p->feed * delayed + p->pole * line->filtered;
            line->filtered = fabs(wet) < tiny ? 0 : wet;
            out[(size_t)c * block + i] = (cs_float)line->filtered;
            sum += line->filtered;
        }
        /* Each delay writes using the preceding sample's filter outputs. */
        p->junction = sum * (2.0 / REVERB_TAPS);
    }
    return OK;
}
