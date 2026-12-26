/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Native port of the independent mathematical model in
 * ../tests/reference/juno60_filter.udo.
 * Four buffered linear OTA stages, TPT integrators, nonlinear OTA feedback.
 * No KR-106 source or Csound filter implementation was copied.
 * Hardware/derivation references and provisional calibration are in that UDO.
 */
#include "csdl.h"
#include <math.h>
#include <string.h>

#if CS_VERSION != 7
#error "juno60vcf requires the Csound 7 plugin SDK"
#endif

#define HB1_TAPS 12
#define HB2_TAPS 6

/* Symmetric half-band FIR polyphase coefficients (Kaiser window, beta = 10.0),
   normalized to exact IEEE-754 unity DC gain (0.5 + 2 * sum(c) == 1.0).
   Stage 1 (1x <-> 2x): 47-tap half-band FIR (12 distinct non-zero tap pairs),
   < 0.0002 dB passband error up to 0.3125*sr, > 100 dB stopband attenuation.
   Stage 2 (2x <-> 4x): 23-tap half-band FIR (6 distinct non-zero tap pairs),
   < 0.0001 dB passband error, > 91 dB stopband attenuation. */
static const cs_double hb1_coeffs[HB1_TAPS] = {
    +3.15698525275472930e-01, -9.84972310682551006e-02,
    +5.17060185561123847e-02, -3.01197384594359269e-02,
    +1.77262121743487835e-02, -1.01112972549346723e-02,
    +5.43860629538211408e-03, -2.68871717558102517e-03,
    +1.18383105529957697e-03, -4.42119381726754630e-04,
    +1.27284433149891033e-04, -2.13744498321955666e-05,
};

static const cs_double hb2_coeffs[HB2_TAPS] = {
    +3.07971676616605905e-01, -7.85268322032753596e-02,
    +2.69299083110771005e-02, -7.74223173750877413e-03,
    +1.48327857585346884e-03, -1.15799562752328278e-04,
};

typedef struct {
    OPDS h;
    cs_float *out, *in, *cutoff, *resonance, *drive, *scale, *oversampling, *warm_start;
    cs_double z[4], last_cutoff, g, b, g2, g3, g4;
    cs_double pi_over_sr, max_cutoff, level, previous[3], warm_feedback;
    int audio[3], control[3], factor;
    cs_double up1_state[2 * HB1_TAPS];
    cs_double up2_state[2 * HB2_TAPS];
    cs_double down2_even[2 * HB2_TAPS];
    cs_double down2_odd[HB2_TAPS + 1];
    cs_double down1_even[2 * HB1_TAPS];
    cs_double down1_odd[2 * HB1_TAPS];
} JUNO60VCF;

/* R1/R2=1.5k, R3=100k, R5=47k, R24=10k, stage feedback=68k.
   Normalize out the 6.8 input gain; see ../tests/reference/juno60_filter.udo. */
static const cs_double input_compensation =
    (1.5 / 48.5) / ((68.0 / 10.0) * (1.5 / 101.5));

static cs_double clamp(cs_double value, cs_double lo, cs_double hi)
{
    return fmin(hi, fmax(lo, value));
}

static inline void hb1_upsample(cs_double *state, cs_double x,
                                cs_double *out0, cs_double *out1)
{
    for (int i = 2 * HB1_TAPS - 1; i > 0; --i)
        state[i] = state[i - 1];
    state[0] = x;
    cs_double acc = 0.0;
    for (int j = 0; j < HB1_TAPS; ++j)
        acc += hb1_coeffs[j] * (state[HB1_TAPS - 1 - j] + state[HB1_TAPS + j]);
    *out0 = 2.0 * acc;
    *out1 = state[HB1_TAPS - 1];
}

static inline void hb2_upsample(cs_double *state, cs_double x,
                                cs_double *out0, cs_double *out1)
{
    for (int i = 2 * HB2_TAPS - 1; i > 0; --i)
        state[i] = state[i - 1];
    state[0] = x;
    cs_double acc = 0.0;
    for (int j = 0; j < HB2_TAPS; ++j)
        acc += hb2_coeffs[j] * (state[HB2_TAPS - 1 - j] + state[HB2_TAPS + j]);
    *out0 = 2.0 * acc;
    *out1 = state[HB2_TAPS - 1];
}

static inline cs_double hb1_downsample_even(cs_double *even_state,
                                            cs_double *odd_state,
                                            cs_double in0, cs_double in1)
{
    for (int i = 2 * HB1_TAPS - 1; i > 0; --i)
        even_state[i] = even_state[i - 1];
    even_state[0] = in0;
    for (int i = HB1_TAPS; i > 0; --i)
        odd_state[i] = odd_state[i - 1];
    odd_state[0] = in1;
    cs_double acc = 0.5 * odd_state[HB1_TAPS];
    for (int j = 0; j < HB1_TAPS; ++j)
        acc += hb1_coeffs[j] * (even_state[HB1_TAPS - 1 - j] + even_state[HB1_TAPS + j]);
    return acc;
}

static inline cs_double hb2_downsample_even(cs_double *even_state,
                                            cs_double *odd_state,
                                            cs_double in0, cs_double in1)
{
    for (int i = 2 * HB2_TAPS - 1; i > 0; --i)
        even_state[i] = even_state[i - 1];
    even_state[0] = in0;
    for (int i = HB2_TAPS; i > 0; --i)
        odd_state[i] = odd_state[i - 1];
    odd_state[0] = in1;
    cs_double acc = 0.5 * odd_state[HB2_TAPS];
    for (int j = 0; j < HB2_TAPS; ++j)
        acc += hb2_coeffs[j] * (even_state[HB2_TAPS - 1 - j] + even_state[HB2_TAPS + j]);
    return acc;
}

static inline cs_double hb1_downsample_odd(cs_double *even_state,
                                           cs_double *odd_state,
                                           cs_double in0, cs_double in1)
{
    for (int i = HB1_TAPS - 1; i > 0; --i)
        even_state[i] = even_state[i - 1];
    even_state[0] = in0;
    for (int i = 2 * HB1_TAPS - 1; i > 0; --i)
        odd_state[i] = odd_state[i - 1];
    odd_state[0] = in1;
    cs_double acc = 0.5 * even_state[HB1_TAPS - 1];
    for (int j = 0; j < HB1_TAPS; ++j)
        acc += hb1_coeffs[j] * (odd_state[HB1_TAPS - 1 - j] + odd_state[HB1_TAPS + j]);
    return acc;
}

static cs_double filter_sample(JUNO60VCF *p, cs_double input, cs_double cutoff,
                            cs_double resonance, cs_double drive)
{
    cutoff = clamp(cutoff, 0.1, p->max_cutoff);
    if (cutoff != p->last_cutoff) {
        cs_double warp = tan(p->pi_over_sr * cutoff);
        p->g = warp / (1.0 + warp);
        p->b = 1.0 - p->g;
        p->g2 = p->g * p->g;
        p->g3 = p->g2 * p->g;
        p->g4 = p->g2 * p->g2;
        p->last_cutoff = cutoff;
    }
    cs_double feedback = 4.2 * clamp(resonance, 0.0, 1.0);
    if (*p->warm_start != 0.0 && feedback > 4.0 && p->warm_feedback > 4.0 &&
        p->z[0] == 0.0 && p->z[1] == 0.0 && p->z[2] == 0.0 && p->z[3] == 0.0) {
        /* Warm, autonomous limit-cycle approximation, at an output zero crossing.
           For a=A/L, the tanh fundamental gain is
           N(a)=1-a^2/4+a^4/12-17*a^6/576+O(a^8). Solve K*N(a)=4.
           K <= 4.2 keeps a < 0.46; three Newton steps suffice. No preroll.
           Use the original block target, not the sinc startup overshoot. */
        cs_double target = p->warm_feedback;
        cs_double power = 4.0 * (1.0 - 4.0 / target);
        for (int i = 0; i < 3; ++i) {
            cs_double error = 1.0 - power/4.0 + power*power/12.0
                           - 17.0*power*power*power/576.0 - 4.0/target;
            cs_double slope = -0.25 + power/6.0 - 17.0*power*power/192.0;
            power -= error / slope;
        }
        cs_double amplitude = p->level * sqrt(fmax(0.0, power));
        cs_double warp = p->g / p->b;
        p->z[0] = 2.0*amplitude*(1.0 + warp);
        p->z[1] = 2.0*amplitude;
        p->z[2] = amplitude*(1.0 - warp);
        p->z[3] = -warp*amplitude;
    }
    input *= fmax(0.0, drive);
    cs_double state = p->b * (p->g3*p->z[0] + p->g2*p->z[1]
                          + p->g*p->z[2] + p->z[3]);
    cs_double rhs = p->g4 * input + state - input_compensation * input;
    cs_double u = input;
    if (feedback != 0.0) {
        cs_double lo = fmin(0.0, rhs), hi = fmax(0.0, rhs);
        cs_double difference = rhs / (1.0 + p->g4 * feedback);
        cs_double t = 0.0;
        int converged = 0;
        /* Solve d + G^4*K*L*tanh(d/L) = rhs, where d = y - c*input.
           Monotonic; derivative >= 1 and root between 0 and rhs. */
        for (int iteration = 0; iteration < 12; ++iteration) {
            t = tanh(difference / p->level);
            cs_double error = difference + p->g4*feedback*p->level*t - rhs;
            if (fabs(error) <= 1e-12 * (1.0 + fabs(rhs))) {
                converged = 1;
                break;
            }
            if (error < 0.0) lo = difference;
            else hi = difference;
            cs_double slope = 1.0 + p->g4*feedback*(1.0 - t*t);
            cs_double next = difference - error / slope;
            difference = next <= lo || next >= hi ? 0.5*(lo + hi) : next;
        }
        if (!converged) t = tanh(difference / p->level);
        u -= feedback * p->level * t;
    }
    for (int stage = 0; stage < 4; ++stage) {
        cs_double y = p->g*u + p->b*p->z[stage];
        p->z[stage] = 2.0*y - p->z[stage];
        u = y;
    }
    return u;
}

static int32_t juno60vcf_init(CSOUND *csound, JUNO60VCF *p)
{
    cs_double factor = *p->oversampling;
    if (factor == 0.0) factor = 4.0;
    if (factor != 1.0 && factor != 2.0 && factor != 4.0)
        return csound->InitError(csound, "juno60vcf: oversampling must be 1, 2 or 4");
    if (!isfinite(*p->scale))
        return csound->InitError(csound, "juno60vcf: feedback scale must be finite");
    if (*p->warm_start != 0.0 && *p->warm_start != 1.0)
        return csound->InitError(csound, "juno60vcf: warm start must be 0 or 1");
    p->factor = (int)factor;
    /* Guard the TPT tangent at the processing rate, before downsampling. */
    p->max_cutoff = 0.49 * GetLocalSr(&p->h) * factor;
    p->pi_over_sr = 3.14159265358979323846 / (GetLocalSr(&p->h) * factor);
    /* Roland TP4: pulse and maximum self-oscillation both 4 Vp-p.
       +/-1 pulse defines our 2-unit p-p reference. At K=4.2, independent
       tanh harmonic balance gives A/L=0.4509253714. See the CSD derivation. */
    p->level = 2.217661865 * fmax(*p->scale, 0.000001) * csound->Get0dBFS(csound);
    p->last_cutoff = -1.0;
    memset(p->z, 0, sizeof(p->z));
    memset(p->up1_state, 0, sizeof(p->up1_state));
    memset(p->up2_state, 0, sizeof(p->up2_state));
    memset(p->down2_even, 0, sizeof(p->down2_even));
    memset(p->down2_odd, 0, sizeof(p->down2_odd));
    memset(p->down1_even, 0, sizeof(p->down1_even));
    memset(p->down1_odd, 0, sizeof(p->down1_odd));
    cs_float *args[] = {p->cutoff, p->resonance, p->drive};
    for (int i = 0; i < 3; ++i) {
        p->audio[i] = IS_ASIG_ARG(args[i]);
        p->control[i] = IS_KSIG_ARG(args[i]);
        p->previous[i] = *args[i];
    }
    return OK;
}

static int32_t juno60vcf_perf(CSOUND *csound, JUNO60VCF *p)
{
    (void)csound;
    uint32_t n = GetLocalKsmps(&p->h);
    uint32_t offset = GetKsmpsOffset(&p->h), end = n - GetEarlySmps(&p->h);
    cs_float *args[] = {p->cutoff, p->resonance, p->drive};
    cs_double steps[3];
    cs_double target_resonance = p->audio[1] && end > offset
                              ? p->resonance[end - 1] : *p->resonance;
    p->warm_feedback = 4.2 * clamp(isfinite(target_resonance) ? target_resonance : 0.0,
                                   0.0, 1.0);
    for (int i = 0; i < 3; ++i)
        steps[i] = p->control[i] ? (*args[i] - p->previous[i]) / n : 0.0;

    for (uint32_t frame = 0; frame < n; ++frame) {
        cs_double controls[3];
        for (int i = 0; i < 3; ++i) {
            controls[i] = p->audio[i] ? args[i][frame]
                : p->control[i] ? p->previous[i] + steps[i]*(frame + 1) : *args[i];
            if (!isfinite(controls[i])) controls[i] = 0.0;
        }
        if (frame < offset || frame >= end) {
            p->out[frame] = 0;
            continue;
        }
        cs_double in = p->in[frame];
        if (!isfinite(in)) in = 0.0;
        cs_double c0 = controls[0], c1 = controls[1], c2 = controls[2];
        if (p->factor == 1) {
            p->out[frame] = (cs_float)filter_sample(p, in, c0, c1, c2);
        } else if (p->factor == 2) {
            cs_double u0, u1;
            hb1_upsample(p->up1_state, in, &u0, &u1);
            cs_double y0 = filter_sample(p, u0, c0, c1, c2);
            cs_double y1 = filter_sample(p, u1, c0, c1, c2);
            p->out[frame] = (cs_float)hb1_downsample_even(p->down1_even, p->down1_odd, y0, y1);
        } else {
            cs_double u0, u1, w00, w01, w10, w11;
            hb1_upsample(p->up1_state, in, &u0, &u1);
            hb2_upsample(p->up2_state, u0, &w00, &w01);
            hb2_upsample(p->up2_state, u1, &w10, &w11);
            cs_double f00 = filter_sample(p, w00, c0, c1, c2);
            cs_double f01 = filter_sample(p, w01, c0, c1, c2);
            cs_double f10 = filter_sample(p, w10, c0, c1, c2);
            cs_double f11 = filter_sample(p, w11, c0, c1, c2);
            cs_double y0 = hb2_downsample_even(p->down2_even, p->down2_odd, f00, f01);
            cs_double y1 = hb2_downsample_even(p->down2_even, p->down2_odd, f10, f11);
            p->out[frame] = (cs_float)hb1_downsample_odd(p->down1_even, p->down1_odd, y0, y1);
        }
    }
    for (int i = 0; i < 3; ++i) p->previous[i] = *args[i];
    /* Prevent denormal slowdowns after notes decay to inaudible levels. */
    for (int stage = 0; stage < 4; ++stage)
        if (fabs(p->z[stage]) < 1e-30) p->z[stage] = 0.0;
    return OK;
}

static OENTRY localops[] = {
    {.opname = "juno60vcf", .dsblksiz = sizeof(JUNO60VCF),
     .outypes = "a", .intypes = "axxxpop", .init = (SUBR)juno60vcf_init,
     .perf = (SUBR)juno60vcf_perf}
};

LINKAGE
