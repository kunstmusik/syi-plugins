#include "spatial.h"
#include <math.h>
#include <string.h>

#ifdef _MSC_VER
#define restrict __restrict
#endif

enum { STEREO_EARS = 2 };

typedef struct {
    OPDS h;
    ARRAYDAT *out;
    const ARRAYDAT *input, *kernels;
    const cs_float *hop_arg;
    AUXCH storage;
    void *forward, *inverse;
    cs_float *filters, *history, *ears, *overlap;
    int channels, hop, fft_size, partitions, current, ready, fill;
} SPATIAL_BINAURAL;

static int32_t binaural_init(CSOUND *csound, SPATIAL_BINAURAL *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    const int channels = spatial_audio_channels(p->input, block);
    const ARRAYDAT *kernels = p->kernels;
    if (channels < 1 || channels > INT32_MAX / STEREO_EARS ||
        kernels->dimensions != 2 || !kernels->sizes || !kernels->data ||
        kernels->arrayMemberSize != sizeof(cs_float) ||
        kernels->sizes[0] != STEREO_EARS * channels || kernels->sizes[1] < 1)
        return csound->InitError(csound, "spatial_binaural: expected one causal kernel for each input and ear");

    const double requested = *p->hop_arg;
    /* Csound's FFT library supports powers of two through 2^27 safely. */
    if (!(requested >= 4 && requested <= (1 << 26)) || requested != floor(requested))
        return csound->InitError(csound, "spatial_binaural: hop size must be a supported power of two (at least 4)");
    const int hop = (int)requested;
    if (hop & (hop - 1))
        return csound->InitError(csound, "spatial_binaural: hop size must be a supported power of two (at least 4)");
    const int fft_size = 2 * hop, length = kernels->sizes[1];
    const int partitions = 1 + (length - 1) / hop;
    const size_t max_buffers = SIZE_MAX / sizeof(cs_float) / fft_size;
    if (max_buffers < 3 || (size_t)channels > (max_buffers - 3) / 3 / partitions)
        return csound->InitError(csound, "spatial_binaural: convolution storage too large");
    const size_t filter_size = (size_t)channels * partitions * fft_size;
    const size_t bytes = (3 * filter_size + 3 * (size_t)fft_size) * sizeof(cs_float);
    const size_t coefficients = (size_t)kernels->sizes[0] * length;
    for (size_t i = 0; i < coefficients; ++i)
        if (!isfinite(kernels->data[i]))
            return csound->InitError(csound, "spatial_binaural: kernel coefficients must be finite");

    if ((p->out == p->input && channels != STEREO_EARS) || p->out->dimensions > 1 ||
        (p->out->data && p->out->arrayMemberSize != (int32_t)(block * sizeof(cs_float))) ||
        tabinit(csound, p->out, STEREO_EARS, p->h.insdshead) != OK)
        return csound->InitError(csound, "spatial_binaural: expected a local stereo output array");
    if (!p->storage.auxp || p->storage.size < bytes)
        csound->AuxAlloc(csound, bytes, &p->storage);
    if (!p->storage.auxp)
        return csound->InitError(csound, "spatial_binaural: cannot allocate convolution storage");
    if (p->fft_size != fft_size || !p->forward || !p->inverse) {
        p->forward = csound->RealFFTSetup(csound, fft_size, FFT_FWD);
        p->inverse = csound->RealFFTSetup(csound, fft_size, FFT_INV);
        if (!p->forward || !p->inverse)
            return csound->InitError(csound, "spatial_binaural: cannot prepare convolution FFTs");
    }

    p->filters = p->storage.auxp;
    p->history = p->filters + STEREO_EARS * filter_size;
    p->ears = p->history + filter_size;
    p->overlap = p->ears + STEREO_EARS * (size_t)fft_size;
    memset(p->storage.auxp, 0, bytes);
    cs_float *filter = p->filters;
    for (int partition = 0; partition < partitions; ++partition) {
        const int start = partition * hop;
        const int count = length - start < hop ? length - start : hop;
        for (int c = 0; c < channels; ++c) {
            for (int ear = 0; ear < STEREO_EARS; ++ear) {
                const size_t row = (size_t)(ear * channels + c) * length;
                memcpy(filter, kernels->data + row + start, (size_t)count * sizeof(*filter));
                csound->RealFFT(csound, p->forward, filter);
                filter += fft_size;
            }
        }
    }
    p->channels = channels;
    p->hop = hop;
    p->fft_size = fft_size;
    p->partitions = partitions;
    p->current = p->ready = p->fill = 0;
    return OK;
}

static inline void accumulate_ears(cs_float *restrict left, cs_float *restrict right,
                                  const cs_float *restrict signal, const cs_float *restrict filter_l,
                                  const cs_float *restrict filter_r, int size)
{
    /* DC and Nyquist occupy separate real slots in the packed FFT. */
    left[0] += signal[0] * filter_l[0];
    left[1] += signal[1] * filter_l[1];
    right[0] += signal[0] * filter_r[0];
    right[1] += signal[1] * filter_r[1];
    for (int i = 2; i < size; i += 2) {
        const cs_float re = signal[i], im = signal[i + 1];
        left[i] += re * filter_l[i] - im * filter_l[i + 1];
        left[i + 1] += re * filter_l[i + 1] + im * filter_l[i];
        right[i] += re * filter_r[i] - im * filter_r[i + 1];
        right[i + 1] += re * filter_r[i + 1] + im * filter_r[i];
    }
}

static void complete_hop(CSOUND *csound, SPATIAL_BINAURAL *p, cs_float *current)
{
    const int hop = p->hop, fft_size = p->fft_size, channels = p->channels;
    const size_t group_size = (size_t)channels * fft_size;
    for (int c = 0; c < channels; ++c) {
        cs_float *signal = current + (size_t)c * fft_size;
        memset(signal + hop, 0, (size_t)hop * sizeof(*signal));
        csound->RealFFT(csound, p->forward, signal);
    }

    cs_float *left = p->ears, *right = left + fft_size;
    memset(left, 0, STEREO_EARS * (size_t)fft_size * sizeof(*left));
    if (p->ready < p->partitions) ++p->ready;
    int history = p->current;
    const cs_float *filter = p->filters;
    /* Delay each FIR partition by its position in the input spectrum ring. */
    for (int partition = 0; partition < p->ready; ++partition) {
        const cs_float *signal = p->history + (size_t)history * group_size;
        for (int c = 0; c < channels; ++c) {
            accumulate_ears(left, right, signal, filter, filter + fft_size, fft_size);
            signal += fft_size;
            filter += STEREO_EARS * (size_t)fft_size;
        }
        if (--history < 0) history = p->partitions - 1;
    }
    for (int ear = 0; ear < STEREO_EARS; ++ear) {
        cs_float *signal = p->ears + (size_t)ear * fft_size;
        cs_float *overlap = p->overlap + (size_t)ear * hop;
        csound->RealFFT(csound, p->inverse, signal);
        for (int i = 0; i < hop; ++i) signal[i] += overlap[i];
        memcpy(overlap, signal + hop, (size_t)(hop - 1) * sizeof(*overlap));
    }
    if (++p->current == p->partitions) p->current = 0;
    p->fill = 0;
}

static int32_t binaural_perf(CSOUND *csound, SPATIAL_BINAURAL *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    if (!p->hop || spatial_audio_channels(p->input, block) != p->channels ||
        spatial_audio_channels(p->out, block) != STEREO_EARS)
        return csound->PerfError(csound, &p->h, "spatial_binaural: input or stereo output shape changed");
    uint32_t first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    for (int ear = 0; ear < STEREO_EARS; ++ear) {
        cs_float *out = p->out->data + (size_t)ear * block;
        if (first) memset(out, 0, first * sizeof(*out));
        if (end < block) memset(out + end, 0, (block - end) * sizeof(*out));
    }

    const size_t group_size = (size_t)p->channels * p->fft_size;
    while (first < end) {
        const uint32_t available = (uint32_t)(p->hop - p->fill);
        const uint32_t frames = end - first < available ? end - first : available;
        cs_float *current = p->history + (size_t)p->current * group_size;
        const size_t bytes = frames * sizeof(cs_float);
        /* Stage all input channels in this span before writing an aliased stereo output. */
        for (int c = 0; c < p->channels; ++c) {
            const cs_float *input = p->input->data + (size_t)c * block;
            memcpy(current + (size_t)c * p->fft_size + p->fill, input + first, bytes);
        }
        for (int ear = 0; ear < STEREO_EARS; ++ear)
            memcpy(p->out->data + (size_t)ear * block + first,
                   p->ears + (size_t)ear * p->fft_size + p->fill, bytes);
        first += frames;
        p->fill += (int)frames;
        if (p->fill == p->hop) complete_hop(csound, p, current);
    }
    return OK;
}

int32_t spatial_binaural_register(CSOUND *csound)
{
    static OENTRY opcodes[] = {
        {.opname = "spatial_binaural", .dsblksiz = sizeof(SPATIAL_BINAURAL), .outypes = "a[]",
         .intypes = "a[]i[][]i", .init = (SUBR)binaural_init, .perf = (SUBR)binaural_perf}
    };
    return csound->AppendOpcodes(csound, opcodes, 1);
}
