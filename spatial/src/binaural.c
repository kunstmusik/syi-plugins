#include "spatial.h"
#include "stereo_convolution.h"
#include <math.h>

enum { STEREO_EARS = 2 };

typedef struct {
    OPDS h;
    ARRAYDAT *out;
    const ARRAYDAT *input, *kernels;
    const cs_float *hop_arg;
    StereoConvolution engine;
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
    const int length = kernels->sizes[1];
    const size_t coefficients = (size_t)kernels->sizes[0] * length;
    for (size_t i = 0; i < coefficients; ++i)
        if (!isfinite(kernels->data[i]))
            return csound->InitError(csound, "spatial_binaural: kernel coefficients must be finite");

    if ((p->out == p->input && channels != STEREO_EARS) || p->out->dimensions > 1 ||
        (p->out->data && p->out->arrayMemberSize != (int32_t)(block * sizeof(cs_float))) ||
        tabinit(csound, p->out, STEREO_EARS, p->h.insdshead) != OK)
        return csound->InitError(csound, "spatial_binaural: expected a local stereo output array");
    return stereo_conv_init(csound, &p->engine, channels, hop, length, kernels->data);
}

static int32_t binaural_perf(CSOUND *csound, SPATIAL_BINAURAL *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    if (!p->engine.hop || spatial_audio_channels(p->input, block) != p->engine.channels ||
        spatial_audio_channels(p->out, block) != STEREO_EARS)
        return csound->PerfError(csound, &p->h, "spatial_binaural: input or stereo output shape changed");
    cs_float *out = p->out->data;
    stereo_conv_process(csound, &p->engine, &p->h, p->input->data, out, out + block);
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
