/* Fixed-capacity history implementing the timing of Csound's doppler. */
#include "csdl.h"
#include <limits.h>
#include <math.h>
#include <string.h>

typedef struct {
    cs_float source;
    int32_t frames;
} DOPPLER_BLOCK;

typedef struct {
    OPDS h;
    cs_float *output;
    const cs_float *input, *source, *mic, *speed, *cutoff, *history_seconds;
    AUXCH samples, blocks;
    uint32_t block_size, capacity, head, queued;
    int32_t elapsed, consumed;
    cs_float frames_per_unit, max_history_frames, alpha;
    cs_float position, previous, current;
} SPATIAL_DOPPLER;

static int32_t doppler_init(CSOUND *csound, void *opcode)
{
    SPATIAL_DOPPLER *p = opcode;
    const cs_float sr = GetLocalSr(&p->h);
    const cs_float speed = *p->speed == -1 ? (cs_float)340.29 : *p->speed;
    const cs_float cutoff = *p->cutoff == -1 ? 6 : *p->cutoff;
    const double seconds = *p->history_seconds;
    const uint32_t block = GetLocalKsmps(&p->h);
    if (!isfinite(speed) || speed <= 0)
        return csound->InitError(csound, "spatial_doppler: speed of sound must be positive and finite\n");
    if (!isfinite(cutoff) || cutoff < 0)
        return csound->InitError(csound, "spatial_doppler: filter cutoff must be nonnegative and finite\n");
    if (!isfinite(seconds) || seconds <= 0)
        return csound->InitError(csound, "spatial_doppler: history duration must be positive and finite\n");

    const cs_float frames_per_unit = sr / speed;
    const double history_frames = ceil(seconds * sr);
    if (!isfinite(frames_per_unit) || frames_per_unit <= 0)
        return csound->InitError(csound, "spatial_doppler: speed of sound exceeds the sample precision range\n");
    /* Floating-point source time needs to distinguish adjacent sample indices. */
    const double index_limit = sizeof(cs_float) == sizeof(float) ? 0x1p24 : INT32_MAX;
    if (!block || history_frames + 2.0 * block > index_limit)
        return csound->InitError(csound, "spatial_doppler: history duration exceeds the sample index range\n");

    /* The oldest and newest blocks can both be only partly used. */
    const size_t capacity = (size_t)ceil(history_frames / block) + 2;
    if (capacity > SIZE_MAX / sizeof(cs_float) / block || capacity > SIZE_MAX / sizeof(DOPPLER_BLOCK))
        return csound->InitError(csound, "spatial_doppler: history storage exceeds the address range\n");
    const size_t sample_bytes = (size_t)capacity * block * sizeof(cs_float);
    const size_t block_bytes = (size_t)capacity * sizeof(DOPPLER_BLOCK);
    if (p->samples.size < sample_bytes) csound->AuxAlloc(csound, sample_bytes, &p->samples);
    if (p->blocks.size < block_bytes) csound->AuxAlloc(csound, block_bytes, &p->blocks);
    if (!p->samples.auxp || !p->blocks.auxp)
        return csound->InitError(csound, "spatial_doppler: cannot allocate history\n");

    p->block_size = block;
    p->capacity = (uint32_t)capacity;
    p->head = p->queued = 0;
    p->elapsed = p->consumed = 0;
    p->previous = p->current = 0;
    p->frames_per_unit = frames_per_unit;
    p->max_history_frames = (cs_float)history_frames;
    p->alpha = 0;
    if (cutoff > 0) {
        const cs_float tau = (cs_float)(1.0 / (6.283185307179586 * cutoff));
        p->alpha = (cs_float)1 / ((cs_float)1 + tau * sr);
    }
    return OK;
}

static int32_t doppler_perf(CSOUND *csound, void *opcode)
{
    SPATIAL_DOPPLER *p = opcode;
    const uint32_t block = p->block_size;
    const uint32_t first = GetKsmpsOffset(&p->h), end = block - GetEarlySmps(&p->h);
    if (first >= end) {
        memset(p->output, 0, block * sizeof(cs_float));
        return OK;
    }
    const cs_float source = *p->source, mic = *p->mic;
    if (!isfinite(source) || !isfinite(mic))
        return csound->PerfError(csound, &p->h, "spatial_doppler: source and microphone positions must be finite\n");
    uint32_t head = p->head, queued = p->queued;
    if (queued == p->capacity)
        return csound->PerfError(csound, &p->h, "spatial_doppler: history capacity exceeded\n");

    cs_float *samples = p->samples.auxp;
    DOPPLER_BLOCK *blocks = p->blocks.auxp;
    uint32_t write = head + queued;
    if (write >= p->capacity) write -= p->capacity;
    blocks[write] = (DOPPLER_BLOCK){source, (int32_t)(end - first)};
    memcpy(samples + (size_t)write * block, p->input + first, (end - first) * sizeof(cs_float));
    if (first) memset(p->output, 0, first * sizeof(cs_float));
    if (end < block) memset(p->output + end, 0, (block - end) * sizeof(cs_float));

    const cs_float *oldest = samples + (size_t)head * block;
    int32_t oldest_frames = blocks[head].frames;
    cs_float target = blocks[head].source - mic;
    cs_float position = queued ? p->position : target;
    ++queued;
    int32_t elapsed = p->elapsed, consumed = p->consumed;
    cs_float previous = p->previous, current = p->current;
    for (uint32_t frame = first; frame < end; ++frame) {
        position += p->alpha * (target - position);
        const cs_float distance = (cs_float)fabs(position);
        if (!(distance * p->frames_per_unit <= p->max_history_frames))
            return csound->PerfError(csound, &p->h, "spatial_doppler: history capacity exceeded\n");
        const cs_float time = elapsed - distance * p->frames_per_unit;
        int32_t needed = (int32_t)time;
        const cs_float fraction = time - needed;
        ++elapsed;

        /* Position stays associated with the oldest emission block until its samples are read. */
        while (consumed <= needed) {
            if (consumed == oldest_frames) {
                if (queued == 1)
                    return csound->PerfError(csound, &p->h, "spatial_doppler: source time exceeds the available samples\n");
                needed -= oldest_frames;
                elapsed -= oldest_frames;
                consumed = 0;
                if (++head == p->capacity) head = 0;
                --queued;
                oldest = samples + (size_t)head * block;
                oldest_frames = blocks[head].frames;
                target = blocks[head].source - mic;
            }
            previous = current;
            current = oldest[consumed++];
        }
        p->output[frame] = previous + fraction * (current - previous);
    }
    p->head = head;
    p->queued = queued;
    p->elapsed = elapsed;
    p->consumed = consumed;
    p->position = position;
    p->previous = previous;
    p->current = current;
    return OK;
}

int32_t spatial_doppler_register(CSOUND *csound)
{
    return csound->AppendOpcode(csound, "spatial_doppler", sizeof(SPATIAL_DOPPLER), 0,
                                "a", "akkiii", doppler_init, doppler_perf, NULL);
}
