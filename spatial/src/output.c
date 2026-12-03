#include "spatial.h"
#include <math.h>
#include <string.h>

enum { DC_STAGES = 4 };

typedef struct {
    OPDS h;
    ARRAYDAT *bus;
    const cs_float *channel_count, *requested_order, *skip_init;
    AUXCH history;
    int channels;
    size_t order, delay_length, channel_stride, delay_cursor, average_cursor;
    cs_double scale;
} SPATIAL_DC_BLOCK;

typedef struct {
    OPDS h;
    ARRAYDAT *peaks;
    const ARRAYDAT *bus;
    const cs_float *channel_count, *requested_offset;
    int channels, offset;
} SPATIAL_PEAK;

static int output_channels(cs_float count)
{
    return count >= 1 && count <= SPATIAL_MAX_CHANNELS && count == (int)count ? (int)count : 0;
}

static int32_t dc_block_init(CSOUND *csound, SPATIAL_DC_BLOCK *p)
{
    const int channels = output_channels(*p->channel_count);
    if (channels == 0 || spatial_audio_channels(p->bus, GetLocalKsmps(&p->h)) < channels)
        return csound->InitError(csound, "spatial_dcblock2: channel count must be an integer from 1 to 64 and fit the local audio bus");
    const double requested = *p->requested_order;
    if (!(requested >= INT32_MIN && requested <= INT32_MAX))
        return csound->InitError(csound, "spatial_dcblock2: invalid order");
    const int32_t truncated = (int32_t)requested;
    const size_t order = truncated == 0 ? 128 : (truncated < 4 ? 4 : truncated);

    /* Each channel stores a long delay, four running averages and their sums. */
    const size_t max_stride = SIZE_MAX / sizeof(cs_double) / channels;
    if (order > (max_stride - (DC_STAGES - 2)) / (DC_STAGES + 2))
        return csound->InitError(csound, "spatial_dcblock2: order is too large for the requested channels");
    const size_t delay_length = (order - 1) * 2;
    const size_t stride = delay_length + DC_STAGES * (order + 1);
    const size_t bytes = channels * stride * sizeof(cs_double);
    const int retain = *p->skip_init && p->history.auxp && order == p->order;
    const int keep_channels = p->channels < channels ? p->channels : channels;
    const size_t keep_bytes = retain ? keep_channels * stride * sizeof(cs_double) : 0;
    if (p->history.size < bytes || !p->history.auxp) {
        void *saved = NULL;
        if (keep_bytes) {
            /* AuxAlloc clears its allocation, so save retained channels on growth. */
            saved = csound->Malloc(csound, keep_bytes);
            if (!saved)
                return csound->InitError(csound, "spatial_dcblock2: cannot retain filter history");
            memcpy(saved, p->history.auxp, keep_bytes);
        }
        csound->AuxAlloc(csound, bytes, &p->history);
        if (saved) {
            if (p->history.auxp) memcpy(p->history.auxp, saved, keep_bytes);
            csound->Free(csound, saved);
        }
        if (!p->history.auxp)
            return csound->InitError(csound, "spatial_dcblock2: cannot allocate filter history");
    }
    memset((char *)p->history.auxp + keep_bytes, 0, bytes - keep_bytes);
    if (!retain) p->delay_cursor = p->average_cursor = 0;
    p->channels = channels;
    p->order = order;
    p->channel_stride = stride;
    p->delay_length = delay_length;
    p->scale = 1.0 / (cs_double)order;
    return OK;
}

static int32_t dc_block_perf(CSOUND *csound, SPATIAL_DC_BLOCK *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    if (spatial_audio_channels(p->bus, block) < p->channels)
        return csound->PerfError(csound, &p->h, "spatial_dcblock2: local audio bus shape changed");
    const uint32_t start = GetKsmpsOffset(&p->h), end = block - GetEarlySmps(&p->h);
    const size_t order = p->order, delay_length = p->delay_length;
    const cs_double scale = p->scale;
    size_t delay_pos = p->delay_cursor, average_pos = p->average_cursor;
    for (int channel = 0; channel < p->channels; ++channel) {
        cs_float *signal = p->bus->data + (size_t)channel * block;
        cs_double *delay = (cs_double *)p->history.auxp + (size_t)channel * p->channel_stride;
        cs_double *averages = delay + delay_length;
        cs_double *accumulators = averages + DC_STAGES * order;
        cs_double sums[DC_STAGES];
        memcpy(sums, accumulators, sizeof(sums));
        if (start) memset(signal, 0, start * sizeof(*signal));
        if (end < block) memset(signal + end, 0, (block - end) * sizeof(*signal));

        delay_pos = p->delay_cursor;
        average_pos = p->average_cursor;
        for (uint32_t frame = start; frame < end; ++frame) {
            cs_double filtered = signal[frame];
            const cs_double delayed = delay[delay_pos];
            delay[delay_pos] = filtered;
            /* Match V. Lazzarini's dcblock2 with four cascaded moving averages. */
            for (int stage = 0; stage < DC_STAGES; ++stage) {
                cs_double *slot = averages + stage * order + average_pos;
                sums[stage] = (filtered - *slot) + sums[stage];
                *slot = filtered;
                filtered = sums[stage] * scale;
            }
            signal[frame] = (cs_float)(delayed - filtered);
            if (++delay_pos == delay_length) delay_pos = 0;
            if (++average_pos == order) average_pos = 0;
        }
        memcpy(accumulators, sums, sizeof(sums));
    }
    p->delay_cursor = delay_pos;
    p->average_cursor = average_pos;
    return OK;
}

static int peak_fits(const SPATIAL_PEAK *p, uint32_t block, int channels, int offset)
{
    const ARRAYDAT *peaks = p->peaks;
    return spatial_audio_channels(p->bus, block) >= channels &&
           peaks->dimensions == 1 && peaks->sizes && peaks->data &&
           peaks->arrayMemberSize == sizeof(cs_float) && peaks->sizes[0] >= channels &&
           offset <= peaks->sizes[0] - channels;
}

static int32_t peak_init(CSOUND *csound, SPATIAL_PEAK *p)
{
    const int channels = output_channels(*p->channel_count);
    const double offset = *p->requested_offset;
    if (channels == 0)
        return csound->InitError(csound, "spatial_peak: channel count must be an integer from 1 to 64");
    if (!(offset >= 0 && offset <= INT32_MAX) || offset != (int)offset)
        return csound->InitError(csound, "spatial_peak: destination offset must be a nonnegative integer");
    if (!peak_fits(p, GetLocalKsmps(&p->h), channels, (int)offset))
        return csound->InitError(csound, "spatial_peak: channel count or destination offset exceeds the local arrays");
    p->channels = channels;
    p->offset = (int)offset;
    return OK;
}

static int32_t peak_perf(CSOUND *csound, SPATIAL_PEAK *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    if (!peak_fits(p, block, p->channels, p->offset))
        return csound->PerfError(csound, &p->h, "spatial_peak: audio or peak array shape changed");
    const uint32_t start = GetKsmpsOffset(&p->h), end = block - GetEarlySmps(&p->h);
    cs_float *peaks = p->peaks->data + p->offset;
    for (int channel = 0; channel < p->channels; ++channel) {
        const cs_float *signal = p->bus->data + (size_t)channel * block;
        cs_float peak = peaks[channel];
        for (uint32_t frame = start; frame < end; ++frame) {
            const cs_float magnitude = (cs_float)fabs(signal[frame]);
            if (magnitude > peak) peak = magnitude;
        }
        peaks[channel] = peak;
    }
    return OK;
}

int32_t spatial_output_register(CSOUND *csound)
{
    static OENTRY opcodes[] = {
        {.opname = "spatial_dcblock2", .dsblksiz = sizeof(SPATIAL_DC_BLOCK), .flags = WI,
         .outypes = "", .intypes = "a[]ioo", .init = (SUBR)dc_block_init, .perf = (SUBR)dc_block_perf},
        {.opname = "spatial_peak", .dsblksiz = sizeof(SPATIAL_PEAK), .flags = WI,
         .outypes = "", .intypes = "k[]a[]io", .init = (SUBR)peak_init, .perf = (SUBR)peak_perf}
    };
    return csound->AppendOpcodes(csound, opcodes, sizeof(opcodes) / sizeof(*opcodes));
}
