#ifndef SPATIAL_REFLECTIONS_H
#define SPATIAL_REFLECTIONS_H

#include "spatial.h"

enum { ROOM_WALLS = 6, MAX_REFLECTIONS = 2 * ROOM_WALLS };

typedef struct {
    cs_float *history;
    int axis, length, write, specular, channels;
    cs_double wall, delay_target, delay_state;
    cs_float previous_delay;
    cs_double tone_feed, tone_state, b0, b1, b2;
    cs_double x1, x2, y1, y2, energy, balance_gain;
    cs_double gains[SPATIAL_MAX_CHANNELS];
    cs_double tap_gain, tap_azimuth;
} REFLECTION;

typedef struct {
    const cs_float *input, *azimuth, *elevation, *distance;
    const cs_float *front, *side, *ceiling, *damp, *high_damp, *lf_boost, *unit;
} REFLECTION_INPUTS;

typedef struct {
    AUXCH storage;
    REFLECTION paths[MAX_REFLECTIONS];
    int count, channels, initialized, full_length, taps, order, format;
    cs_double last_azimuth, last_elevation, last_distance;
    cs_double common_feed, common_state, energy_feed, reference_energy;
    cs_double shelf_k, shelf_a0, shelf_a1, shelf_a2, delay_pole, samples_per_unit, delay_scale;
} REFLECTION_ENGINE;

typedef struct {
    OPDS h;
    ARRAYDAT *bus;
    REFLECTION_INPUTS input;
    const cs_float *order, *mode, *format, *max_distance;
    REFLECTION_ENGINE engine;
} SPATIAL_REFLECTIONS;

typedef struct {
    OPDS h;
    ARRAYDAT *taps, *azimuths;
    REFLECTION_INPUTS input;
    const cs_float *mode, *max_distance;
    REFLECTION_ENGINE engine;
} SPATIAL_REFLECTION_TAPS;

int32_t spatial_reflections_init(CSOUND *, SPATIAL_REFLECTIONS *);
int32_t spatial_reflections_perf(CSOUND *, SPATIAL_REFLECTIONS *);
int32_t spatial_reflection_taps_init(CSOUND *, SPATIAL_REFLECTION_TAPS *);
int32_t spatial_reflection_taps_perf(CSOUND *, SPATIAL_REFLECTION_TAPS *);

#endif
