#ifndef SPATIAL_H
#define SPATIAL_H

#include "csdl.h"
#include "arrays.h"

enum { REVERB_TAPS = 22, SPATIAL_MAX_ORDER = 7, SPATIAL_MAX_CHANNELS = 64 };

typedef struct {
    cs_float *buffer;
    int length, write, base_delay;
    cs_double filtered, depth;
    cs_float start, target, slope;
    uint32_t phase, increment, random;
} REVERB_LINE;

typedef struct {
    OPDS h;
    ARRAYDAT *out;
    cs_float *input, *feedback, *modulation, *cutoff;
    AUXCH memory;
    REVERB_LINE lines[REVERB_TAPS];
    cs_double feed, pole, junction;
} SPATIAL_REVERB;

typedef struct {
    OPDS h;
    ARRAYDAT *bus, *input, *matrix;
    AUXCH weights, source;
    int rows, columns;
} SPATIAL_MATRIX_MIX;

typedef struct {
    OPDS h;
    ARRAYDAT *bus;
    void *input;
    int channels, array_input;
} SPATIAL_BUS_MIX;

typedef struct {
    OPDS h;
    cs_float *azimuth, *elevation, *distance;
    const cs_float *x, *y, *z;
} SPATIAL_COORDINATES;

static inline int spatial_audio_channels(const ARRAYDAT *a, uint32_t block)
{
    return a->dimensions == 1 && a->sizes && a->data &&
           a->arrayMemberSize == (int32_t)(block * sizeof(cs_float)) ? a->sizes[0] : 0;
}

int32_t spatial_reverb_init(CSOUND *, SPATIAL_REVERB *);
int32_t spatial_reverb_perf(CSOUND *, SPATIAL_REVERB *);
int32_t spatial_matrix_init(CSOUND *, SPATIAL_MATRIX_MIX *);
int32_t spatial_matrix_perf(CSOUND *, SPATIAL_MATRIX_MIX *);
int32_t spatial_bus_mono_init(CSOUND *, SPATIAL_BUS_MIX *);
int32_t spatial_bus_array_init(CSOUND *, SPATIAL_BUS_MIX *);
int32_t spatial_bus_mix_perf(CSOUND *, SPATIAL_BUS_MIX *);
int32_t spatial_xyz2aed_init(CSOUND *, SPATIAL_COORDINATES *);
int32_t spatial_xyz2aed_perf(CSOUND *, SPATIAL_COORDINATES *);
int32_t spatial_doppler_register(CSOUND *);
int32_t spatial_vdelay_register(CSOUND *);
int32_t spatial_distance_register(CSOUND *);
int32_t spatial_output_register(CSOUND *);
int32_t spatial_binaural_register(CSOUND *);
int spatial_direction_gains(cs_double *out, cs_double azimuth, cs_double elevation,
                            cs_double order, int fuma);

#endif
