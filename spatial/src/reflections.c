/* Shoebox reflections based on Jan Jacob Hofmann's SpatialGranulator UDOs. */
#include "reflections.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>

static const cs_double pi = 3.14159265358979323846;

static cs_double tone_feed(cs_double half_omega)
{
    const cs_double s = fabs(sin(half_omega));
    return 2 * s / (sqrt(1 + s*s) + s);
}

int32_t spatial_reflections_init(CSOUND *csound, SPATIAL_REFLECTIONS *p)
{
    const cs_double rate = GetLocalSr(&p->h);
    const uint32_t block = GetLocalKsmps(&p->h);
    const cs_double mode = *p->mode, format = *p->format, order = *p->order;
    const cs_double bound = *p->max_distance, unit = *p->unit;
    const cs_double walls[] = {*p->front, *p->side, *p->ceiling};
    if ((mode != -1 && mode != 0 && mode != 1 && mode != 2) ||
        (format != 0 && format != 1) || !(order >= 0 && order <= (format ? 3 : SPATIAL_MAX_ORDER)) ||
        order != floor(order))
        return csound->InitError(csound, "spatial_early_ref_mix: invalid mode, format or integer order");
    if (!(rate > 348 && rate < INT_MAX) || !(unit > 0 && isfinite(unit)) ||
        !isfinite(*p->damp) || !(*p->high_damp >= 0 && *p->high_damp <= rate * 0.5) ||
        !(*p->lf_boost >= 0 && isfinite(*p->lf_boost)) || !(bound >= 0 && isfinite(bound)))
        return csound->InitError(csound, "spatial_early_ref_mix: invalid rate, scale, damping, boost or distance bound");
    for (int axis = 0; axis < 3; ++axis)
        if (!(walls[axis] > 0 && isfinite(walls[axis])))
            return csound->InitError(csound, "spatial_early_ref_mix: wall distances must be finite and positive");
    const int max_degree = mode == 0 && order > 3 ? 3 : (int)order;
    p->channels = (max_degree + 1) * (max_degree + 1);
    if (spatial_audio_channels(p->bus, block) < p->channels)
        return csound->InitError(csound, "spatial_early_ref_mix: bus needs enough channels at the writer's ksmps");

    p->count = mode == 0 || mode == 1 ? ROOM_WALLS : MAX_REFLECTIONS;
    p->full_length = (int)((cs_float)rate * (cs_float)0.001 * 200);
    p->samples_per_unit = unit * (rate / 345.0);
    if (!isfinite(p->samples_per_unit))
        return csound->InitError(csound, "spatial_early_ref_mix: room scale too large");
    memset(p->paths, 0, sizeof(p->paths));
    size_t samples = (size_t)block * 2;
    for (int i = 0; i < p->count; ++i) {
        REFLECTION *path = &p->paths[i];
        path->axis = (i % ROOM_WALLS) / 2;
        path->specular = mode == 1 || i >= ROOM_WALLS;
        const cs_double wall = walls[path->axis];
        path->wall = i % 2 ? -wall : wall;
        path->length = p->full_length;
        if (bound > 0 && wall * p->samples_per_unit >= 1) {
            /* Keep the cubic neighbors in the retained history. */
            const cs_double furthest = path->specular ? 2 * wall + bound :
                                       wall + bound + hypot(wall, bound);
            const cs_double needed = ceil(furthest * p->samples_per_unit) + 3;
            if (needed < path->length) path->length = (int)needed;
        }
        if ((size_t)path->length > SIZE_MAX / sizeof(cs_float) - samples)
            return csound->InitError(csound, "spatial_early_ref_mix: delay storage too large");
        samples += (size_t)path->length;
    }
    const size_t bytes = samples * sizeof(cs_float);
    if (p->storage.size < bytes) csound->AuxAlloc(csound, bytes, &p->storage);
    if (!p->storage.auxp)
        return csound->InitError(csound, "spatial_early_ref_mix: cannot allocate delay storage");
    memset(p->storage.auxp, 0, bytes);
    cs_float *history = (cs_float *)p->storage.auxp + (size_t)block * 2;
    for (int i = 0; i < p->count; ++i) {
        p->paths[i].history = history;
        history += p->paths[i].length;
    }

    p->common_feed = tone_feed(pi * *p->high_damp / rate);
    p->energy_feed = tone_feed(pi * 10 / rate);
    p->delay_pole = pow(0.5, block / (rate * 0.1));
    p->shelf_k = tan(pi * 174 / rate);
    const cs_double k2 = p->shelf_k * p->shelf_k;
    const cs_double kq = p->shelf_k / 0.7071;
    p->shelf_a0 = 1 / (1 + kq + k2);
    p->shelf_a1 = 2 * (k2 - 1) * p->shelf_a0;
    p->shelf_a2 = (1 - kq + k2) * p->shelf_a0;
    p->common_state = p->reference_energy = 0;
    p->initialized = 0;
    return OK;
}

static int update_geometry(SPATIAL_REFLECTIONS *p, cs_double azimuth, cs_double elevation,
                           cs_double distance)
{
    cs_double az = fmod(azimuth, 360.0) * (pi / 180);
    const cs_double el = elevation * (pi / 180), horizontal = distance * cos(el);
    if (az < 0) az += 2 * pi;
    const cs_double source[] = {horizontal * cos(az), horizontal * sin(az), distance * sin(el)};
    for (int i = 0; i < p->count; ++i) {
        REFLECTION *path = &p->paths[i];
        const cs_double wall = fabs(path->wall), normal = fabs(path->wall - source[path->axis]);
        const cs_double factor = path->specular ? wall / (wall + normal) : 1;
        cs_double point[] = {source[0] * factor, source[1] * factor, source[2] * factor};
        point[path->axis] = path->wall;
        const cs_double horizontal_hit = hypot(point[0], point[1]);
        const cs_double hit_distance = hypot(horizontal_hit, point[2]);
        const cs_double run = path->specular ?
            hypot(hypot(source[0] - point[0], source[1] - point[1]), source[2] - point[2]) : normal;
        const cs_double total = hit_distance + run;
        const cs_double delay = total * p->samples_per_unit;
        if (!(isfinite((cs_float)delay) && total > 0)) return NOTOK;
        path->delay_target = delay;
        if (!p->initialized) path->delay_state = path->previous_delay = (cs_float)delay;

        cs_double hit_az = atan2(point[1], point[0]);
        const cs_double hit_el = atan2(point[2], horizontal_hit);
        if (hit_az <= 0) hit_az += 2 * pi;
        const cs_double spread = fabs(az - hit_az) + fabs(el - hit_el);
        const cs_double gain = (*p->damp / total) * (spread < pi * 0.5 ? sin(spread) : 1);
        const cs_double order = !path->specular && *p->order > 3 ? 3 : *p->order;
        path->channels = spatial_direction_gains(path->gains, hit_az * (180 / pi),
                                                 hit_el * (180 / pi), order, (int)*p->format);
        for (int c = 0; c < path->channels; ++c) path->gains[c] *= gain;

        path->tone_feed = tone_feed(pi * sqrt(1 / total));
        cs_double shelf = 1 / sqrt(fmax(run, 0.05));
        if (!path->specular) shelf += distance;
        shelf *= *p->lf_boost;
        const cs_double shift = sqrt(2 * shelf) * p->shelf_k;
        const cs_double shelf_k2 = shelf * p->shelf_k * p->shelf_k;
        if (!(isfinite(gain) && isfinite(path->tone_feed) && isfinite(shift) && isfinite(shelf_k2)))
            return NOTOK;
        path->b0 = (1 + shift + shelf_k2) * p->shelf_a0;
        path->b1 = 2 * (shelf_k2 - 1) * p->shelf_a0;
        path->b2 = (1 - shift + shelf_k2) * p->shelf_a0;
    }
    p->last_azimuth = azimuth;
    p->last_elevation = elevation;
    p->last_distance = distance;
    p->initialized = 1;
    return OK;
}

static cs_float read_delay(REFLECTION *path, cs_double delay, int full_length)
{
    /* Preserve the reference's 200 ms wrap for very long paths. */
    if (delay >= full_length) delay = fmod(delay, full_length);
    cs_double position = path->write - delay;
    if (position < 0) position += path->length;
    if (position >= path->length) position -= path->length;
    const int center = (int)position;
    const cs_double f = position - center;
    const int next = center + 1 == path->length ? 0 : center + 1;
    const int after = next + 1 == path->length ? 0 : next + 1;
    const int before = center == 0 ? path->length - 1 : center - 1;
    const cs_float *h = path->history;
    /* Match vdelay3's four-point Lagrange interpolation. */
    const cs_double edge = (f*f - 1) / 6;
    const cs_double half = (f + 1) * 0.5;
    return (cs_float)(h[center] + f * ((half - 1 - edge) * h[before] +
                      (3 * edge - f) * h[center] + (half - 3 * edge) * h[next] + edge * h[after]));
}

int32_t spatial_reflections_perf(CSOUND *csound, SPATIAL_REFLECTIONS *p)
{
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    if (spatial_audio_channels(p->bus, block) < p->channels)
        return csound->PerfError(csound, &p->h, "spatial_early_ref_mix: bus shape or block size changed");
    if (first >= end || *p->damp == 0) return OK;
    const cs_double az = *p->azimuth, el = *p->elevation, dist = *p->distance;
    if (!(isfinite(az) && isfinite(el) && dist >= 0 && isfinite(dist)) ||
        (*p->max_distance > 0 && dist > *p->max_distance))
        return csound->PerfError(csound, &p->h, "spatial_early_ref_mix: source position outside configured range");
    if ((!p->initialized || az != p->last_azimuth || el != p->last_elevation || dist != p->last_distance) &&
        update_geometry(p, az, el, dist) != OK)
        return csound->PerfError(csound, &p->h, "spatial_early_ref_mix: reflection geometry exceeds numeric range");

    cs_float *common = p->storage.auxp, *wall = common + block;
    const cs_double energy_pole = 1 - p->energy_feed;
    const cs_double common_pole = 1 - p->common_feed;
    const cs_double minimum = sizeof(cs_double) == sizeof(float) ? FLT_MIN : DBL_MIN;
    cs_double common_state = p->common_state, reference = p->reference_energy;
    for (uint32_t n = first; n < end; ++n) {
        const cs_double sample = isfinite(p->input[n]) ? p->input[n] : 0;
        common_state = p->common_feed * sample + common_pole * common_state;
        common[n] = (cs_float)common_state;
        reference = p->energy_feed * common[n] * common[n] + energy_pole * reference;
    }
    p->common_state = fabs(common_state) < minimum ? 0 : common_state;
    p->reference_energy = reference < minimum ? 0 : reference;
    const cs_double ref_level = sqrt(reference);
    const cs_double frames = end - first;
    for (int i = 0; i < p->count; ++i) {
        REFLECTION *path = &p->paths[i];
        cs_double tone = path->tone_state, energy = path->energy;
        cs_double x1 = path->x1, x2 = path->x2, y1 = path->y1, y2 = path->y2;
        const cs_double pole = 1 - path->tone_feed;
        for (uint32_t n = first; n < end; ++n) {
            tone = path->tone_feed * common[n] + pole * tone;
            const cs_double x = (cs_float)tone;
            const cs_double y = path->b0*x + path->b1*x1 + path->b2*x2 - p->shelf_a1*y1 - p->shelf_a2*y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            wall[n] = (cs_float)y;
            energy = p->energy_feed * wall[n] * wall[n] + energy_pole * energy;
        }
        path->tone_state = fabs(tone) < minimum ? 0 : tone;
        path->x1 = fabs(x1) < minimum ? 0 : x1;
        path->x2 = fabs(x2) < minimum ? 0 : x2;
        path->y1 = fabs(y1) < minimum ? 0 : y1;
        path->y2 = fabs(y2) < minimum ? 0 : y2;
        path->energy = energy < minimum ? 0 : energy;
        const cs_double balance = energy > 0 ? ref_level / sqrt(energy) : ref_level;
        cs_double scale = path->balance_gain;
        const cs_double scale_step = (balance - scale) / frames;
        path->balance_gain = balance;
        path->delay_state = path->delay_target + p->delay_pole * (path->delay_state - path->delay_target);
        cs_float delay = path->previous_delay;
        path->previous_delay = (cs_float)path->delay_state;
        const cs_float delay_step = (cs_float)((path->previous_delay - delay) / frames);
        for (uint32_t n = first; n < end; ++n) {
            path->history[path->write] = (cs_float)(wall[n] * scale);
            scale += scale_step;
            delay += delay_step;
            wall[n] = read_delay(path, delay, p->full_length);
            if (++path->write == path->length) path->write = 0;
        }
        for (int c = 0; c < path->channels; ++c) {
            const cs_double gain = path->gains[c];
            if (gain == 0) continue;
            cs_float *dest = p->bus->data + (size_t)c * block;
            for (uint32_t n = first; n < end; ++n) dest[n] += (cs_float)(wall[n] * gain);
        }
    }
    return OK;
}
