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

static const char *reflection_name(const REFLECTION_ENGINE *p)
{
    return p->taps ? "spatial_early_ref_taps" : "spatial_early_ref_mix";
}

static int32_t reflections_init(CSOUND *csound, OPDS *h, REFLECTION_ENGINE *p,
                                const REFLECTION_INPUTS *in, ARRAYDAT *out, ARRAYDAT *directions,
                                cs_double mode, cs_double format, cs_double order, cs_double bound)
{
    const cs_double rate = GetLocalSr(h);
    const uint32_t block = GetLocalKsmps(h);
    const cs_double unit = *in->unit;
    const cs_double walls[] = {*in->front, *in->side, *in->ceiling};
    p->taps = directions != NULL;
    const char *name = reflection_name(p);
    if ((mode != -1 && mode != 0 && mode != 1 && mode != 2) ||
        (format != 0 && format != 1) || !(order >= 0 && order <= (format ? 3 : SPATIAL_MAX_ORDER)) ||
        order != floor(order))
        return csound->InitError(csound, "%s: invalid mode, format or integer order", name);
    if (!(rate > 348 && (double)rate < INT_MAX) || !(unit > 0 && isfinite(unit)) ||
        !isfinite(*in->damp) || !(*in->high_damp >= 0 && *in->high_damp <= rate * 0.5) ||
        !(*in->lf_boost >= 0 && isfinite(*in->lf_boost)) || !(bound >= 0 && isfinite(bound)))
        return csound->InitError(csound, "%s: invalid rate, scale, damping, boost or distance bound", name);
    for (int axis = 0; axis < 3; ++axis)
        if (!(walls[axis] > 0 && isfinite(walls[axis])))
            return csound->InitError(csound, "%s: wall distances must be finite and positive", name);
    p->count = mode == 0 || mode == 1 ? ROOM_WALLS : MAX_REFLECTIONS;
    const int max_degree = mode == 0 && order > 3 ? 3 : (int)order;
    p->order = (int)order;
    p->format = (int)format;
    p->channels = p->taps ? p->count : (max_degree + 1) * (max_degree + 1);
    if (p->taps) {
        if (out->dimensions > 1 || directions->dimensions > 1 ||
            (out->data && out->arrayMemberSize != (int32_t)(block * sizeof(cs_float))) ||
            (directions->data && directions->arrayMemberSize != sizeof(cs_float)) ||
            tabinit(csound, out, p->count, h->insdshead) != OK ||
            tabinit(csound, directions, p->count, h->insdshead) != OK)
            return csound->InitError(csound, "%s: expected local one-dimensional output arrays", name);
    } else if (spatial_audio_channels(out, block) < p->channels) {
        return csound->InitError(csound, "%s: bus needs enough channels at the writer's ksmps", name);
    }

    p->full_length = (int)((cs_float)rate * (cs_float)0.001 * 200);
    p->samples_per_unit = unit * (rate / 345.0);
    p->delay_scale = p->taps ? (cs_float)rate * (cs_float)0.001 : 1;
    if (!isfinite(p->samples_per_unit))
        return csound->InitError(csound, "%s: room scale too large", name);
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
            /* Legacy VBAP clamps the source and specular coordinates near zero. */
            const cs_double padding = p->taps ? 0.1 : 0;
            const cs_double needed = ceil((furthest + padding) * p->samples_per_unit) + 3;
            if (needed < path->length) path->length = (int)needed;
        }
        if ((size_t)path->length > SIZE_MAX / sizeof(cs_float) - samples)
            return csound->InitError(csound, "%s: delay storage too large", name);
        samples += (size_t)path->length;
    }
    const size_t bytes = samples * sizeof(cs_float);
    if (p->storage.size < bytes) csound->AuxAlloc(csound, bytes, &p->storage);
    if (!p->storage.auxp)
        return csound->InitError(csound, "%s: cannot allocate delay storage", name);
    memset(p->storage.auxp, 0, bytes);
    cs_float *history = (cs_float *)p->storage.auxp + (size_t)block * 2;
    for (int i = 0; i < p->count; ++i) {
        p->paths[i].history = history;
        history += p->paths[i].length;
    }

    p->common_feed = tone_feed(pi * *in->high_damp / rate);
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

int32_t spatial_reflections_init(CSOUND *csound, SPATIAL_REFLECTIONS *p)
{
    return reflections_init(csound, &p->h, &p->engine, &p->input, p->bus, NULL,
                            *p->mode, *p->format, *p->order, *p->max_distance);
}

int32_t spatial_reflection_taps_init(CSOUND *csound, SPATIAL_REFLECTION_TAPS *p)
{
    return reflections_init(csound, &p->h, &p->engine, &p->input, p->taps, p->azimuths,
                            *p->mode, 0, 0, *p->max_distance);
}

static cs_double legacy_nonzero(cs_double coordinate)
{
    const cs_double threshold = (cs_float)0.01;
    return coordinate > -threshold && coordinate < threshold ? threshold : coordinate;
}

static int update_geometry(REFLECTION_ENGINE *p, const REFLECTION_INPUTS *in,
                           cs_double azimuth, cs_double elevation, cs_double distance)
{
    const cs_double radians = p->taps ? 0.01745329252 : pi / 180;
    cs_double az = (p->taps ? azimuth : fmod(azimuth, 360.0)) * radians;
    const cs_double el = elevation * radians;
    if (az < 0) az += 2 * pi;
    if (p->taps && az > 2 * pi) az -= 2 * pi;
    const double cos_el = cos(el), cos_az = cos(az), sin_az = sin(az);
    const cs_double horizontal = distance * cos_el;
    const cs_double source[] = {
        p->taps ? legacy_nonzero(distance * (cs_float)cos_az * (cs_float)cos_el) : horizontal * cos_az,
        p->taps ? distance * (cs_float)sin_az * (cs_float)cos_el : horizontal * sin_az,
        p->taps ? distance * (cs_float)sin(el) : distance * sin(el)
    };
    for (int i = 0; i < p->count; ++i) {
        REFLECTION *path = &p->paths[i];
        const cs_double wall = fabs(path->wall), normal = fabs(path->wall - source[path->axis]);
        const cs_double length = wall + normal;
        cs_double point[3];
        if (p->taps && path->specular) {
            for (int axis = 0; axis < 3; ++axis)
                point[axis] = legacy_nonzero(axis == path->axis ? path->wall :
                                             (source[axis] / length) * wall);
        } else {
            const cs_double factor = path->specular ? wall / length : 1;
            for (int axis = 0; axis < 3; ++axis)
                point[axis] = axis == path->axis ? path->wall : source[axis] * factor;
        }
        const cs_double horizontal_hit = hypot(point[0], point[1]);
        const cs_double hit_distance = hypot(horizontal_hit, point[2]);
        const cs_double run = path->specular ?
            hypot(hypot(source[0] - point[0], source[1] - point[1]), source[2] - point[2]) : normal;
        const cs_double total = hit_distance + run;
        const cs_double delay = p->taps ? (total * *in->unit) / (cs_float)0.345 : total * p->samples_per_unit;
        if (!(isfinite((cs_float)(delay * p->delay_scale)) && total > 0)) return NOTOK;
        path->delay_target = delay;
        if (!p->initialized) path->delay_state = path->previous_delay = (cs_float)delay;

        cs_double hit_az, hit_el, spread, gain;
        if (p->taps) {
            /* Match the legacy VBAP azimuth, including its approximate quadrant constants. */
            const cs_double half_turn = (cs_float)3.1415, turn = (cs_float)6.2831;
            const cs_double x = point[0] / hit_distance, y = point[1] / hit_distance;
            const cs_double z = point[2] / hit_distance;
            const cs_double az_input = y / (cs_double)sqrt(x*x + y*y);
            hit_az = asin(fmax(-1, fmin(1, az_input)));
            if (x < 0) hit_az = half_turn - hit_az;
            else if (y <= 0) hit_az += turn;
            hit_el = copysign(acos(sqrt(fmax(0, 1 - z*z))), z);
            cs_double az_spread = fabs(az - hit_az);
            if (az_spread > turn) az_spread -= turn;
            spread = az_spread + fabs(el - hit_el);
            gain = (*in->damp / total) * (spread < (cs_float)1.5707 ? sin(spread) : 1);
            path->tap_azimuth = hit_az * (cs_float)57.295779513;
            path->tap_gain = gain;
        } else {
            hit_az = atan2(point[1], point[0]);
            hit_el = atan2(point[2], horizontal_hit);
            if (hit_az <= 0) hit_az += 2 * pi;
            spread = fabs(az - hit_az) + fabs(el - hit_el);
            gain = (*in->damp / total) * (spread < pi * 0.5 ? sin(spread) : 1);
            const int order = !path->specular && p->order > 3 ? 3 : p->order;
            path->channels = spatial_direction_gains(path->gains, hit_az * (180 / pi),
                                                     hit_el * (180 / pi), order, p->format);
            for (int c = 0; c < path->channels; ++c) path->gains[c] *= gain;
        }

        path->tone_feed = tone_feed(pi * sqrt(1 / total));
        cs_double shelf = 1 / sqrt(fmax(run, 0.05));
        if (!path->specular) shelf += distance;
        shelf *= *in->lf_boost;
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

static int32_t reflections_perf(CSOUND *csound, OPDS *h, REFLECTION_ENGINE *p,
                                const REFLECTION_INPUTS *in, ARRAYDAT *out, ARRAYDAT *directions,
                                cs_double bound)
{
    const uint32_t block = GetLocalKsmps(h), first = GetKsmpsOffset(h);
    const uint32_t end = block - GetEarlySmps(h);
    const int audio_channels = spatial_audio_channels(out, block);
    if (p->taps) {
        if (audio_channels != p->count || directions->dimensions != 1 || !directions->data ||
            !directions->sizes || directions->sizes[0] != p->count ||
            directions->arrayMemberSize != sizeof(cs_float))
            return csound->PerfError(csound, h, "spatial_early_ref_taps: output shape or block size changed");
    } else if (audio_channels < p->channels) {
        return csound->PerfError(csound, h, "spatial_early_ref_mix: bus shape or block size changed");
    }
    if (first >= end) {
        if (p->taps) memset(out->data, 0, (size_t)p->count * block * sizeof(cs_float));
        return OK;
    }
    if (!p->taps && *in->damp == 0) return OK;
    const cs_double az = *in->azimuth, el = *in->elevation, dist = *in->distance;
    if (!(isfinite(az) && isfinite(el) && dist >= 0 && isfinite(dist)) ||
        (bound > 0 && dist > bound))
        return csound->PerfError(csound, h, "%s: source position outside configured range", reflection_name(p));
    if ((!p->initialized || az != p->last_azimuth || el != p->last_elevation || dist != p->last_distance) &&
        update_geometry(p, in, az, el, dist) != OK)
        return csound->PerfError(csound, h, "%s: reflection geometry exceeds numeric range", reflection_name(p));

    if (p->taps && *in->damp == 0) {
        memset(out->data, 0, (size_t)p->count * block * sizeof(cs_float));
        for (int i = 0; i < p->count; ++i) directions->data[i] = (cs_float)p->paths[i].tap_azimuth;
        return OK;
    }

    cs_float *common = p->storage.auxp, *wall = common + block;
    const cs_double energy_pole = 1 - p->energy_feed;
    const cs_double common_pole = 1 - p->common_feed;
    const cs_double minimum = sizeof(cs_double) == sizeof(float) ? FLT_MIN : DBL_MIN;
    cs_double common_state = p->common_state, reference = p->reference_energy;
    for (uint32_t n = first; n < end; ++n) {
        const cs_double sample = isfinite(in->input[n]) ? in->input[n] : 0;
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
            wall[n] = read_delay(path, delay * p->delay_scale, p->full_length);
            if (++path->write == path->length) path->write = 0;
        }
        if (p->taps) {
            cs_float *dest = out->data + (size_t)i * block;
            if (first) memset(dest, 0, first * sizeof(*dest));
            if (end < block) memset(dest + end, 0, (block - end) * sizeof(*dest));
            directions->data[i] = (cs_float)path->tap_azimuth;
            for (uint32_t n = first; n < end; ++n) dest[n] = (cs_float)(wall[n] * path->tap_gain);
        } else {
            for (int c = 0; c < path->channels; ++c) {
                const cs_double gain = path->gains[c];
                if (gain == 0) continue;
                cs_float *dest = out->data + (size_t)c * block;
                for (uint32_t n = first; n < end; ++n) dest[n] += (cs_float)(wall[n] * gain);
            }
        }
    }
    return OK;
}

int32_t spatial_reflections_perf(CSOUND *csound, SPATIAL_REFLECTIONS *p)
{
    return reflections_perf(csound, &p->h, &p->engine, &p->input, p->bus, NULL, *p->max_distance);
}

int32_t spatial_reflection_taps_perf(CSOUND *csound, SPATIAL_REFLECTION_TAPS *p)
{
    return reflections_perf(csound, &p->h, &p->engine, &p->input, p->taps, p->azimuths, *p->max_distance);
}
