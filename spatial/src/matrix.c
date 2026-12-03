#include "spatial.h"
#include <math.h>
#include <string.h>

int32_t spatial_matrix_init(CSOUND *csound, SPATIAL_MATRIX_MIX *p)
{
    const uint32_t block = GetLocalKsmps(&p->h);
    const ARRAYDAT *m = p->matrix;
    if (m->dimensions != 2 || !m->sizes || !m->data ||
        m->arrayMemberSize != sizeof(cs_float) || m->sizes[0] < 1 || m->sizes[1] < 1)
        return csound->InitError(csound, "spatial_matrix_mix: expected a nonempty two-dimensional iMatrix");
    p->rows = m->sizes[0];
    p->columns = m->sizes[1];
    if (spatial_audio_channels(p->input, block) != p->columns ||
        spatial_audio_channels(p->bus, block) < p->rows)
        return csound->InitError(csound, "spatial_matrix_mix: matrix columns must match the input and rows must fit the local bus");
    if ((size_t)p->columns > SIZE_MAX / sizeof(cs_float) / p->rows ||
        (size_t)p->columns > SIZE_MAX / sizeof(cs_float) / block)
        return csound->InitError(csound, "spatial_matrix_mix: matrix or input too large");
    const size_t count = (size_t)p->rows * p->columns;
    for (size_t i = 0; i < count; ++i)
        if (!isfinite(m->data[i]))
            return csound->InitError(csound, "spatial_matrix_mix: matrix gains must be finite");
    const size_t weight_bytes = count * sizeof(cs_float);
    const size_t source_bytes = (size_t)p->columns * block * sizeof(cs_float);
    if (p->weights.size < weight_bytes) csound->AuxAlloc(csound, weight_bytes, &p->weights);
    if (p->source.size < source_bytes) csound->AuxAlloc(csound, source_bytes, &p->source);
    if (!p->weights.auxp || !p->source.auxp)
        return csound->InitError(csound, "spatial_matrix_mix: cannot allocate matrix storage");
    memcpy(p->weights.auxp, m->data, weight_bytes);
    return OK;
}

int32_t spatial_matrix_perf(CSOUND *csound, SPATIAL_MATRIX_MIX *p)
{
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    if (spatial_audio_channels(p->input, block) != p->columns ||
        spatial_audio_channels(p->bus, block) < p->rows)
        return csound->PerfError(csound, &p->h, "spatial_matrix_mix: input or bus shape changed");
    if (first >= end) return OK;
    /* Read the inputs before changing the bus, including when it is also the source. */
    cs_float *source = p->source.auxp;
    for (int c = 0; c < p->columns; ++c) {
        size_t base = (size_t)c * block;
        for (uint32_t i = first; i < end; ++i) {
            cs_float sample = p->input->data[base + i];
            source[base + i] = isfinite(sample) ? sample : 0;
        }
    }
    const cs_float *weight = p->weights.auxp;
    for (int r = 0; r < p->rows; ++r) {
        cs_float *dest = p->bus->data + (size_t)r * block;
        for (int c = 0; c < p->columns; ++c) {
            const cs_float gain = *weight++;
            if (gain == 0) continue;
            const cs_float *in = source + (size_t)c * block;
            for (uint32_t i = first; i < end; ++i) dest[i] += gain * in[i];
        }
    }
    return OK;
}
