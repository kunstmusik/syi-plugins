/* Native Csound 7 Ambisonic encoders. */
#include "spatial.h"
#include "reflections.h"
#include <math.h>
#include <string.h>

#if CS_VERSION != 7
#error "spatial requires the Csound 7 plugin SDK"
#endif

typedef struct {
    OPDS h;
    /* The first argument is the output, or the caller's bus for the mixer. */
    ARRAYDAT *bus;
    cs_float *signal, *azimuth, *elevation, *order, *format, *smooth, *max_order;
    int mix, fuma, smoothing, capacity_order, active_channels, bank;
    cs_double last_azimuth, last_elevation, last_order;
    cs_double gains[2][SPATIAL_MAX_CHANNELS];
    AUXCH mono;
} ENCODER;

/* SN3D normalization for unphased associated Legendre polynomials:
   sqrt((2 - delta(m,0)) * (l-m)! / (l+m)!). */
static const cs_double sn3d[SPATIAL_MAX_ORDER + 1][SPATIAL_MAX_ORDER + 1] = {
    {1.0},
    {1.0, 1.0000000000000000},
    {1.0, 0.57735026918962573, 0.28867513459481287},
    {1.0, 0.40824829046386302, 0.12909944487358055, 0.052704627669472988},
    {1.0, 0.31622776601683794, 0.074535599249992993, 0.019920476822239894, 0.0070429521227376385},
    {1.0, 0.25819888974716110, 0.048795003647426664, 0.0099602384111199468, 0.0023476507075792128, 0.00074239233864562329},
    {1.0, 0.21821789023599236, 0.034503277967117711, 0.0057505463278529519, 0.0010499013139145200, 0.00022383971222927231, 0.000064616959055449361},
    {1.0, 0.18898223650461360, 0.025717224993681984, 0.0036369648372665399, 0.00054829307913314084, 0.000091382179855523473, 0.000017921519933767677, 0.0000047897276744570195}
};

static int channel_count(int order)
{
    return (order + 1) * (order + 1);
}

int spatial_direction_gains(cs_double *out, cs_double azimuth, cs_double elevation,
                            cs_double order, int fuma)
{
    static const int fuma_acn[] = {0, 3, 1, 2, 6, 7, 5, 8, 4, 12, 13, 11, 14, 10, 15, 9};
    static const cs_double fuma_scale[] = {
        0.70710678118654752, 1, 1, 1, 1,
        1.1547005383792515, 1.1547005383792515, 1.1547005383792515, 1.1547005383792515,
        1, 1.1858541225631423, 1.1858541225631423, 1.3416407864998738,
        1.3416407864998738, 1.2649110640673517, 1.2649110640673517
    };
    cs_double acn_fuma[16];
    cs_double *acn = fuma ? acn_fuma : out;
    const int degree = (int)ceil(order);
    const int count = channel_count(degree);
    if (degree == 0) {
        out[0] = fuma ? fuma_scale[0] : 1.0;
        return 1;
    }

    const cs_double radians = 0.01745329251994329577;
    const cs_double cos_a = cos(azimuth * radians), sin_a = sin(azimuth * radians);
    const cs_double cos_e = cos(elevation * radians), sin_e = sin(elevation * radians);
    const cs_double top_weight = order - (degree - 1);
    cs_double cos_m = 1.0, sin_m = 0.0, diagonal = 1.0;
    for (int m = 0; m <= degree; ++m) {
        /* Start at P_m^m, then recur upward in degree for this azimuth harmonic. */
        cs_double prev = 0.0, current = diagonal;
        for (int l = m; l <= degree; ++l) {
            const int center = l * (l + 1);
            cs_double gain = current * sn3d[l][m];
            if (l == degree) gain *= top_weight;
            acn[center + m] = gain * cos_m;
            if (m > 0) acn[center - m] = gain * sin_m;
            if (l < degree) {
                cs_double next = ((2*l + 1)*sin_e*current - (l + m)*prev) / (l + 1 - m);
                prev = current;
                current = next;
            }
        }
        diagonal *= (2*m + 1) * cos_e;
        cs_double next_cos = cos_m*cos_a - sin_m*sin_a;
        sin_m = sin_m*cos_a + cos_m*sin_a;
        cos_m = next_cos;
    }
    if (fuma) {
        for (int c = 0; c < count; ++c) out[c] = acn[fuma_acn[c]] * fuma_scale[c];
    }
    return count;
}

static int valid_bus(const ENCODER *p, uint32_t block)
{
    const int channels = spatial_audio_channels(p->bus, block);
    const int width = channel_count(p->capacity_order);
    return p->mix ? channels >= width : channels == width;
}

static int32_t encoder_init(CSOUND *csound, ENCODER *p, int mix)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    const cs_double requested = *p->max_order;
    ARRAYDAT *a = p->bus;
    if (*p->format != 0 && *p->format != 1)
        return csound->InitError(csound, "spatial encoder: iFormat must be 0 (ACN/SN3D) or 1 (FuMa)");
    if (*p->smooth != 0 && *p->smooth != 1)
        return csound->InitError(csound, "spatial encoder: iSmooth must be 0 or 1");
    if (a->arrayType != csound->GetType(csound, "a") || a->dimensions > 1)
        return csound->InitError(csound, "spatial encoder: expected a one-dimensional a[]");

    p->mix = mix;
    p->fuma = (int)*p->format;
    p->smoothing = (int)*p->smooth;
    int maximum = p->fuma ? 3 : SPATIAL_MAX_ORDER;
    if (requested != -1) {
        if (!isfinite(requested) || requested < 0 || requested > maximum || requested != floor(requested))
            return csound->InitError(csound, "spatial encoder: invalid iMaxOrder for this format");
        maximum = (int)requested;
    } else if (mix && a->sizes) {
        while (maximum > 0 && channel_count(maximum) > a->sizes[0]) --maximum;
    }
    p->capacity_order = maximum;
    if (a->data && a->arrayMemberSize != (int32_t)(block * sizeof(cs_float)))
        return csound->InitError(csound, "spatial encoder: bus must use the writer's ksmps");
    if (!mix && tabinit(csound, a, channel_count(maximum), p->h.insdshead) != OK)
        return csound->InitError(csound, "spatial encoder: cannot allocate output array");
    if (!valid_bus(p, block))
        return csound->InitError(csound, "spatial encoder: bus needs enough channels at the writer's ksmps");
    if (p->mono.size < block * sizeof(cs_float))
        csound->AuxAlloc(csound, block * sizeof(cs_float), &p->mono);
    if (!p->mono.auxp)
        return csound->InitError(csound, "spatial encoder: cannot allocate mono input buffer");
    p->bank = 0;
    p->active_channels = 0;
    return OK;
}

static int32_t enc_init(CSOUND *csound, ENCODER *p) { return encoder_init(csound, p, 0); }
static int32_t mix_init(CSOUND *csound, ENCODER *p) { return encoder_init(csound, p, 1); }

static void write_channel(cs_float *dest, const cs_float *src, uint32_t frames,
                          cs_double from, cs_double to, int mix)
{
    if (from == to) {
        if (to == 0) {
            if (!mix) memset(dest, 0, frames * sizeof(cs_float));
        } else if (mix) {
            for (uint32_t i = 0; i < frames; ++i) dest[i] += (cs_float)(src[i] * to);
        } else {
            for (uint32_t i = 0; i < frames; ++i) dest[i] = (cs_float)(src[i] * to);
        }
    } else {
        const cs_double step = (to - from) / frames;
        if (mix) {
            for (uint32_t i = 0; i < frames; ++i)
                dest[i] += (cs_float)(src[i] * (from + (i + 1) * step));
        } else {
            for (uint32_t i = 0; i < frames; ++i)
                dest[i] = (cs_float)(src[i] * (from + (i + 1) * step));
        }
    }
}

static int32_t encoder_perf(CSOUND *csound, ENCODER *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    const uint32_t first = GetKsmpsOffset(&p->h), end = block - GetEarlySmps(&p->h);
    const cs_double az = *p->azimuth, el = *p->elevation, order = *p->order;
    const int width = channel_count(p->capacity_order);
    if (!valid_bus(p, block))
        return csound->PerfError(csound, &p->h, "spatial encoder: bus shape or block size changed");
    if (!isfinite(az) || !isfinite(el) || !isfinite(order) || order < 0 || order > p->capacity_order)
        return csound->PerfError(csound, &p->h, "spatial encoder: angles must be finite and kOrder within capacity");

    cs_float *data = p->bus->data;
    const size_t stride = (size_t)p->bus->arrayMemberSize / sizeof(cs_float);
    if (first >= end) {
        if (!p->mix) memset(data, 0, width * stride * sizeof(cs_float));
        return OK;
    }
    const int old_count = p->active_channels;
    const cs_double *previous = p->gains[p->bank];
    const int changed = !old_count || order != p->last_order ||
                        az != p->last_azimuth || el != p->last_elevation;
    if (changed) {
        p->bank ^= 1;
        p->active_channels = spatial_direction_gains(p->gains[p->bank], az, el, order, p->fuma);
        p->last_azimuth = az;
        p->last_elevation = el;
        p->last_order = order;
    }
    const cs_double *target = p->gains[p->bank];
    const int ramp = changed && old_count && p->smoothing;
    const int count = ramp && old_count > p->active_channels ? old_count : p->active_channels;

    /* Stage one mono vector so the source can be a channel of the destination. */
    cs_float *mono = p->mono.auxp;
    for (uint32_t i = first; i < end; ++i)
        mono[i] = isfinite(p->signal[i]) ? p->signal[i] : 0;
    for (int c = 0; c < count; ++c) {
        cs_float *channel = data + c * stride;
        const cs_double to = c < p->active_channels ? target[c] : 0;
        const cs_double from = ramp ? (c < old_count ? previous[c] : 0) : to;
        if (!p->mix) {
            if (first) memset(channel, 0, first * sizeof(cs_float));
            if (end < block) memset(channel + end, 0, (block - end) * sizeof(cs_float));
        }
        write_channel(channel + first, mono + first, end - first, from, to, p->mix);
    }
    if (!p->mix && count < width)
        memset(data + count * stride, 0, (width - count) * stride * sizeof(cs_float));
    return OK;
}

typedef struct {
    OPDS h;
    ARRAYDAT *matrix, *azimuths, *elevations;
    cs_float *order, *format;
} AMBIX_MATRIX;

static int32_t ambix_matrix_init(CSOUND *csound, AMBIX_MATRIX *p)
{
    const ARRAYDAT *az = p->azimuths, *el = p->elevations;
    ARRAYDAT *out = p->matrix;
    const cs_double order = *p->order, format = *p->format;
    if ((format != 0 && format != 1) || !isfinite(order) || order != floor(order) ||
        order < 0 || order > (format ? 3 : SPATIAL_MAX_ORDER))
        return csound->InitError(csound, "spatial_ambix_matrix: invalid integer order or format");
    if (az->dimensions != 1 || el->dimensions != 1 || !az->data || !el->data ||
        !az->sizes || !el->sizes || az->sizes[0] < 1 || az->sizes[0] != el->sizes[0])
        return csound->InitError(csound, "spatial_ambix_matrix: expected matching nonempty direction arrays");
    if (out == az || out == el)
        return csound->InitError(csound, "spatial_ambix_matrix: output must be separate from the directions");
    const int rows = channel_count((int)order), columns = az->sizes[0];
    for (int c = 0; c < columns; ++c)
        if (!isfinite(az->data[c]) || !isfinite(el->data[c]))
            return csound->InitError(csound, "spatial_ambix_matrix: directions must be finite");
    if ((size_t)columns > SIZE_MAX / sizeof(cs_float) / rows ||
        csound_array_prepare_write(csound, out, p->h.insdshead) != OK ||
        csound_array_ensure_capacity(csound, out, (size_t)rows * columns, p->h.insdshead) != OK)
        return csound->InitError(csound, "spatial_ambix_matrix: cannot allocate coefficients");
    if (out->dimensions != 2 || !out->sizes) {
        int32_t *sizes = csound->ReAlloc(csound, out->sizes, 2 * sizeof(int32_t));
        if (!sizes) return csound->InitError(csound, "spatial_ambix_matrix: cannot allocate matrix shape");
        out->sizes = sizes;
        out->dimensions = 2;
    }
    out->sizes[0] = rows;
    out->sizes[1] = columns;
    for (int c = 0; c < columns; ++c) {
        cs_double gains[SPATIAL_MAX_CHANNELS];
        spatial_direction_gains(gains, az->data[c], el->data[c], order, (int)format);
        for (int r = 0; r < rows; ++r) out->data[(size_t)r * columns + c] = (cs_float)gains[r];
    }
    return OK;
}

typedef struct {
    OPDS h;
    cs_float *count;
} THREAD_COUNT;

static int32_t thread_count(CSOUND *csound, THREAD_COUNT *p)
{
    const int32_t configured = csound->GetOParms(csound)->numThreads;
    *p->count = (cs_float)(configured > 0 ? configured : 1);
    return OK;
}

static OENTRY localops[] = {
    {.opname = "spatial_thread_count", .dsblksiz = sizeof(THREAD_COUNT),
     .outypes = "i", .intypes = "", .init = (SUBR)thread_count},
    {.opname = "spatial_ambix_enc", .dsblksiz = sizeof(ENCODER), .outypes = "a[]",
     .intypes = "akkkopj", .init = (SUBR)enc_init, .perf = (SUBR)encoder_perf},
    {.opname = "spatial_ambix_enc_mix", .dsblksiz = sizeof(ENCODER), .flags = WI, .outypes = "",
     .intypes = "a[]akkkopj", .init = (SUBR)mix_init, .perf = (SUBR)encoder_perf},
    {.opname = "spatial_global_reverb", .dsblksiz = sizeof(SPATIAL_REVERB), .outypes = "a[]",
     .intypes = "aiii", .init = (SUBR)spatial_reverb_init, .perf = (SUBR)spatial_reverb_perf},
    {.opname = "spatial_matrix_mix", .dsblksiz = sizeof(SPATIAL_MATRIX_MIX), .flags = WI, .outypes = "",
     .intypes = "a[]a[]i[][]", .init = (SUBR)spatial_matrix_init, .perf = (SUBR)spatial_matrix_perf},
    {.opname = "spatial_bus_mix", .dsblksiz = sizeof(SPATIAL_BUS_MIX), .flags = WI, .outypes = "",
     .intypes = "a[]a", .init = (SUBR)spatial_bus_mono_init, .perf = (SUBR)spatial_bus_mix_perf},
    {.opname = "spatial_bus_mix", .dsblksiz = sizeof(SPATIAL_BUS_MIX), .flags = WI, .outypes = "",
     .intypes = "a[]a[]", .init = (SUBR)spatial_bus_array_init, .perf = (SUBR)spatial_bus_mix_perf},
    {.opname = "spatial_ambix_matrix", .dsblksiz = sizeof(AMBIX_MATRIX), .outypes = "i[][]",
     .intypes = "i[]i[]io", .init = (SUBR)ambix_matrix_init},
    {.opname = "spatial_early_ref_mix", .dsblksiz = sizeof(SPATIAL_REFLECTIONS), .flags = WI,
     .outypes = "", .intypes = "a[]akkkiiiiiiiijoo",
     .init = (SUBR)spatial_reflections_init, .perf = (SUBR)spatial_reflections_perf},
    {.opname = "spatial_early_ref_taps", .dsblksiz = sizeof(SPATIAL_REFLECTION_TAPS),
     .outypes = "a[]k[]", .intypes = "akkkiiiiiiijo",
     .init = (SUBR)spatial_reflection_taps_init, .perf = (SUBR)spatial_reflection_taps_perf},
    {.opname = "spatial_xyz2aed.i", .dsblksiz = sizeof(SPATIAL_COORDINATES), .outypes = "iii",
     .intypes = "iii", .init = (SUBR)spatial_xyz2aed_init},
    {.opname = "spatial_xyz2aed.k", .dsblksiz = sizeof(SPATIAL_COORDINATES), .outypes = "kkk",
     .intypes = "kkk", .perf = (SUBR)spatial_xyz2aed_perf}
};

PUBLIC int32_t csoundModuleCreate(CSOUND *csound)
{
    (void)csound;
    return OK;
}

PUBLIC int32_t csoundModuleInit(CSOUND *csound)
{
    int32_t status = csound->AppendOpcodes(csound, localops, sizeof(localops) / sizeof(*localops));
    status |= spatial_doppler_register(csound);
    status |= spatial_vdelay_register(csound);
    status |= spatial_distance_register(csound);
    status |= spatial_output_register(csound);
    status |= spatial_binaural_register(csound);
    return status;
}

PUBLIC int32_t csoundModuleInfo(void)
{
    return CSOUND_MODULE_INFO;
}
