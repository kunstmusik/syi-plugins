#include "spatial.h"
#include <math.h>
#include <string.h>

typedef struct {
    OPDS h;
    cs_float *out;
    const cs_float *audio, *delay, *max_delay, *window, *skip_init;
    AUXCH storage;
    int32_t length, write, width;
    cs_double curvature;
} SPATIAL_VDELAY;

static int32_t vdelay_init(CSOUND *csound, SPATIAL_VDELAY *p)
{
    if (!isfinite(*p->max_delay) || *p->max_delay < 0)
        return csound->InitError(csound, "spatial_vdelayxw: maximum delay must be finite and nonnegative");
    const cs_float samples = *p->max_delay * GetLocalSr(&p->h);
    if (!(samples < (double)INT32_MAX + 1.0))
        return csound->InitError(csound, "spatial_vdelayxw: maximum delay exceeds the sample range");
    const int32_t length = samples < 1 ? 1 : (int32_t)samples;
    if ((size_t)length > SIZE_MAX / sizeof(cs_float))
        return csound->InitError(csound, "spatial_vdelayxw: maximum delay exceeds the sample range");
    if (*p->skip_init) {
        if (!p->storage.auxp || length != p->length)
            return csound->InitError(csound, "spatial_vdelayxw: skip initialization requires an existing delay buffer with the same length");
        return OK;
    }

    const cs_float window = *p->window;
    if (!isfinite(window))
        return csound->InitError(csound, "spatial_vdelayxw: window size must be finite");
    const int32_t width = window <= 4 ? 4 : window >= 1024 ? 1024 :
                          4 * (int32_t)((cs_float)0.5 + (cs_float)0.25 * window);
    const int32_t half_width = width / 2;
    const size_t bytes = (size_t)length * sizeof(cs_float);
    if (p->storage.size < bytes) csound->AuxAlloc(csound, bytes, &p->storage);
    if (!p->storage.auxp)
        return csound->InitError(csound, "spatial_vdelayxw: cannot allocate delay storage");

    memset(p->storage.auxp, 0, bytes);
    p->length = length;
    p->write = 0;
    p->width = width;
    /* Match the window used by Istvan Varga's Csound vdelayxw. */
    p->curvature = (1.0 - pow(width * 0.85172, -0.89624)) / (half_width * half_width);
    return OK;
}

static inline void add_scalar(cs_float *sample, cs_double distance, cs_double drive,
                              cs_double curvature)
{
    cs_double weight = 1.0 - distance * distance * curvature;
    weight *= weight / distance;
    *sample += (cs_float)(drive * weight);
}

#if defined(USE_DOUBLE) && (defined(__clang__) || defined(__GNUC__)) && \
    (defined(__aarch64__) || defined(__SSE2__))
#define SPATIAL_VDELAY_SIMD
typedef double VDELAY_PAIR __attribute__((vector_size(16)));
#endif

static inline void add_span(cs_float *dest, int32_t count, cs_double distance,
                            cs_double drive, cs_double curvature, int vectorize)
{
    int32_t tap = 0;
#ifdef SPATIAL_VDELAY_SIMD
    if (vectorize) {
        const VDELAY_PAIR signed_drive = {drive, -drive};
        for (; tap + 1 < count; tap += 2) {
            const VDELAY_PAIR d = {distance + tap, distance + (tap + 1)};
            VDELAY_PAIR weight = 1.0 - d * d * curvature;
            weight *= weight / d;
            VDELAY_PAIR samples;
            memcpy(&samples, dest + tap, sizeof(samples));
            samples += signed_drive * weight;
            memcpy(dest + tap, &samples, sizeof(samples));
        }
    }
#else
    (void)vectorize;
#endif
    for (; tap < count; ++tap) {
        add_scalar(dest + tap, distance + tap, drive, curvature);
        drive = -drive;
    }
}

static inline void scatter(cs_float *ring, int32_t length, int32_t center, int32_t width,
                           cs_double fraction, cs_double drive, cs_double curvature)
{
    const int32_t left = 1 - width / 2;
    int32_t start = center + left;
    if (start < 0) {
        if (start < -length) start %= length;
        if (start < 0) start += length;
    }

    cs_double distance = (cs_double)left - fraction;
    int32_t remaining = width;
    /* Split at the ring boundary. Short rings can revisit the same address. */
    while (remaining) {
        const int32_t available = length - start;
        const int32_t count = remaining < available ? remaining : available;
        add_span(ring + start, count, distance, drive, curvature, length >= width);
        distance += count;
        if (count & 1) drive = -drive;
        remaining -= count;
        start = 0;
    }
}

static int32_t vdelay_perf(CSOUND *csound, SPATIAL_VDELAY *p)
{
    const uint32_t block = GetLocalKsmps(&p->h), start = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const cs_double rate = GetLocalSr(&p->h);
    const cs_double curvature = p->curvature;
    const int32_t length = p->length, width = p->width;
    cs_float *ring = p->storage.auxp;
    int32_t write = p->write;

    if (start) memset(p->out, 0, start * sizeof(*p->out));
    if (end < block) memset(p->out + end, 0, (block - end) * sizeof(*p->out));
    for (uint32_t frame = start; frame < end; ++frame) {
        cs_double position = (cs_double)write + (cs_double)p->delay[frame] * rate;
        /* Reduce distant positions before converting the whole-sample index. */
        if (position < -(cs_double)length || !(position < (double)INT32_MAX + 1.0)) {
            if (!isfinite(position)) {
                p->write = write;
                return csound->PerfError(csound, &p->h, "spatial_vdelayxw: delay time must be finite and within the sample range");
            }
            position = (cs_double)fmod(position, length);
        }
        if (position < 0) position += length;
        int32_t center = (int32_t)position;
        const cs_double fraction = position - (cs_double)center;
        if (center >= length) center %= length;
        if (fraction * (1.0 - fraction) > 1.0e-8) {
            const double pi = 3.14159265358979323846;
            const cs_double sine = sin(pi * fraction) / pi;
            const cs_double drive = (cs_double)p->audio[frame] * sine;
            scatter(ring, length, center, width, fraction, drive, curvature);
        } else {
            center = (int32_t)((cs_double)center + fraction + 0.5);
            if (center == length) center = 0;
            ring[center] += p->audio[frame];
        }
        p->out[frame] = ring[write];
        ring[write] = 0;
        if (++write == length) write = 0;
    }

    p->write = write;
    return OK;
}

int32_t spatial_vdelay_register(CSOUND *csound)
{
    static OENTRY opcodes[] = {
        {.opname = "spatial_vdelayxw", .dsblksiz = sizeof(SPATIAL_VDELAY),
         .outypes = "a", .intypes = "aaiio", .init = (SUBR)vdelay_init, .perf = (SUBR)vdelay_perf}
    };
    return csound->AppendOpcodes(csound, opcodes, 1);
}
