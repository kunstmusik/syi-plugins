#include "spatial.h"
#include <float.h>
#include <math.h>

static const char *xyz_to_aed(SPATIAL_COORDINATES *p)
{
    const double x = *p->x, y = *p->y, z = *p->z;
    if (!isfinite(x) || !isfinite(y) || !isfinite(z))
        return "spatial_xyz2aed: coordinates must be finite";

    const double horizontal = hypot(x, y);
    const double distance = hypot(horizontal, z);
    const double limit = sizeof(cs_float) == sizeof(float) ? FLT_MAX : DBL_MAX;
    if (!isfinite(distance) || distance > limit)
        return "spatial_xyz2aed: distance exceeds the numeric range";

    const double degrees = 57.2957795130823208768;
    double azimuth = horizontal == 0 ? 0 : atan2(y, x) * degrees;
    if (azimuth < 0) azimuth += 360;
    const cs_float rounded_azimuth = (cs_float)azimuth;
    /* Conversion to the output precision can round a near-front angle to 360. */
    *p->azimuth = rounded_azimuth > 0 && rounded_azimuth < 360 ? rounded_azimuth : 0;
    *p->elevation = z == 0 ? 0 : (cs_float)(atan2(z, horizontal) * degrees);
    *p->distance = (cs_float)distance;
    return NULL;
}

int32_t spatial_xyz2aed_init(CSOUND *csound, SPATIAL_COORDINATES *p)
{
    const char *error = xyz_to_aed(p);
    return error ? csound->InitError(csound, "%s", error) : OK;
}

int32_t spatial_xyz2aed_perf(CSOUND *csound, SPATIAL_COORDINATES *p)
{
    const char *error = xyz_to_aed(p);
    return error ? csound->PerfError(csound, &p->h, "%s", error) : OK;
}
