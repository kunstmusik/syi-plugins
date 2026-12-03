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
} REFLECTION;

typedef struct {
    OPDS h;
    ARRAYDAT *bus;
    cs_float *input, *azimuth, *elevation, *distance;
    cs_float *front, *side, *ceiling, *damp, *high_damp, *lf_boost, *unit, *order;
    cs_float *mode, *format, *max_distance;
    AUXCH storage;
    REFLECTION paths[MAX_REFLECTIONS];
    int count, channels, initialized, full_length;
    cs_double last_azimuth, last_elevation, last_distance;
    cs_double common_feed, common_state, energy_feed, reference_energy;
    cs_double shelf_k, shelf_a0, shelf_a1, shelf_a2, delay_pole, samples_per_unit;
} SPATIAL_REFLECTIONS;

int32_t spatial_reflections_init(CSOUND *, SPATIAL_REFLECTIONS *);
int32_t spatial_reflections_perf(CSOUND *, SPATIAL_REFLECTIONS *);

#endif
