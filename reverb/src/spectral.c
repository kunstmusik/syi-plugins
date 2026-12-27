/* SPDX-License-Identifier: Apache-2.0 */
/* Noise-carrier reverb with per-bin energy decay. See ../research/SPECTRAL.md. */
#include "ambience.h"

typedef struct {
    OPDS h;
    cs_float *left, *right, *input, *rt60, *high, *width, *freeze, *gate, *size, *seed;
    AUXCH storage;
    void *forward, *inverse;
    cs_float *history, *ola_l, *ola_r, *fft_l, *fft_r;
    cs_float *window, *sine, *envelope, *tilt, *retention;
    double sr, last_rt, last_high, gate_scale;
    int n, pos;
    uint32_t random;
} Spectral;

static int32_t spectral_init(CSOUND *csound, Spectral *p)
{
    const double size = *p->size == 0 ? 2048 : *p->size;
    const double seed = *p->seed == 0 ? 101 : *p->seed;
    p->sr = GetLocalSr(&p->h);
    if (!(p->sr >= 8000 && p->sr <= 384000))
        return csound->InitError(csound, "spectralverb: sample rate outside 8000..384000 Hz");
    if (!(size >= 512 && size <= 8192) || size != (int)size || ((int)size & ((int)size - 1)))
        return csound->InitError(csound, "spectralverb: iFFTSize must be 512, 1024, 2048, 4096 or 8192");
    if (!(seed >= 1 && seed <= 2147483647) || seed != (int32_t)seed)
        return csound->InitError(csound, "spectralverb: iSeed must be an integer from 1 to 2147483647");

    const int n = (int)size;
    const size_t bytes = (size_t)(7*n + 3*n/2) * sizeof(cs_float);
    if (!p->storage.auxp || p->storage.size < bytes)
        csound->AuxAlloc(csound, bytes, &p->storage);
    if (!p->storage.auxp)
        return csound->InitError(csound, "spectralverb: cannot allocate FFT storage");
    if (p->n != n || !p->forward || !p->inverse) {
        p->forward = csound->RealFFTSetup(csound, n, FFT_FWD);
        p->inverse = csound->RealFFTSetup(csound, n, FFT_INV);
        if (!p->forward || !p->inverse)
            return csound->InitError(csound, "spectralverb: cannot prepare FFTs");
    }
    memset(p->storage.auxp, 0, bytes);
    p->history = p->storage.auxp;
    p->ola_l = p->history + n;
    p->ola_r = p->ola_l + n;
    p->fft_l = p->ola_r + n;
    p->fft_r = p->fft_l + n;
    p->window = p->fft_r + n;
    p->sine = p->window + n;
    p->envelope = p->sine + n;
    p->tilt = p->envelope + n/2;
    p->retention = p->tilt + n/2;
    p->n = n;
    p->pos = 0;
    p->random = (uint32_t)seed;
    p->last_rt = p->last_high = 0;
    p->gate_scale = .1 * sqrt(size) * csound->Get0dBFS(csound);
    for (int i = 0; i < n; ++i) {
        p->window[i] = (cs_float)sin(3.141592653589793 * (i + .5) / n);
        p->sine[i] = (cs_float)sin(6.283185307179586 * i / n);
    }
    for (int k = 1; k < n/2; ++k) {
        const double f = k * p->sr / n;
        p->tilt[k] = (cs_float)(f*f / (f*f + 2200*2200));
    }
    return OK;
}

static inline uint32_t phase_index(Spectral *p)
{
    uint32_t x = p->random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    p->random = x;
    return (x >> 8) & (p->n - 1);
}

static void update_envelopes(CSOUND *csound, Spectral *p)
{
    const int n = p->n;
    const double rt = amb_clamp(*p->rt60, .15, 60);
    const double high = amb_clamp(*p->high, .05, 1.5);
    const double gate = amb_clamp(*p->gate, 0, 1);
    const double threshold = gate * gate * p->gate_scale;
    if (rt != p->last_rt || high != p->last_high) {
        /* Interpolate decay rates, so a ratio of one is exactly flat. */
        const double hop = (n/4) / p->sr;
        for (int k = 1; k < n/2; ++k)
            p->retention[k] = (cs_float)amb_gain(hop * (1 + p->tilt[k]*(1/high - 1)), rt);
        p->last_rt = rt;
        p->last_high = high;
    }
    for (int i = 0; i < n; ++i)
        p->fft_l[i] = p->history[(p->pos + i) & (n-1)] * p->window[i];
    csound->RealFFT(csound, p->forward, p->fft_l);

    for (int k = 1; k < n/2; ++k) {
        const double re = p->fft_l[2*k], im = p->fft_l[2*k+1];
        const double g = p->retention[k];
        /* At zero gate the energy weights sum to one. Subtractive loss
           shortens soft partials first, without muting new attacks. */
        const double old = fmax(0, g * p->envelope[k] - (1-g) * threshold);
        const double power = old*old + (1-g*g) * (re*re + im*im);
        p->envelope[k] = power < 1e-40 ? 0 : (cs_float)sqrt(power);
    }
}

static void synthesize(CSOUND *csound, Spectral *p)
{
    const int n = p->n, mask = n-1;
    const double width = amb_clamp(*p->width, 0, 1);
    /* DC and Nyquist occupy the two real-only slots of Csound's packed FFT. */
    p->fft_l[0] = p->fft_l[1] = p->fft_r[0] = p->fft_r[1] = 0;
    for (int k = 1; k < n/2; ++k) {
        const int l = (int)phase_index(p);
        const int delta = (int)phase_index(p) - n/2;
        const int r = (l + n + (int)(delta * width)) & mask;
        const cs_float magnitude = p->envelope[k];
        p->fft_l[2*k] = magnitude * p->sine[(l + n/4) & mask];
        p->fft_l[2*k+1] = magnitude * p->sine[l];
        p->fft_r[2*k] = magnitude * p->sine[(r + n/4) & mask];
        p->fft_r[2*k+1] = magnitude * p->sine[r];
    }
    csound->RealFFT(csound, p->inverse, p->fft_l);
    csound->RealFFT(csound, p->inverse, p->fft_r);
    /* Four overlapping sine windows sum to two in power. Independent
       frame phases add in power too. Split the expected energy between ears. */
    for (int i = 0; i < n; ++i) {
        const int j = (p->pos + i) & mask;
        const double gain = .7071067811865475 * p->window[i];
        p->ola_l[j] += (cs_float)(gain * p->fft_l[i]);
        p->ola_r[j] += (cs_float)(gain * p->fft_r[i]);
    }
}

static int32_t spectral_perf(CSOUND *csound, Spectral *p)
{
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const int frozen = *p->freeze >= .5;
    const int hop = p->n / 4;
    for (uint32_t i = 0; i < block; ++i) {
        if (i < first || i >= end) {
            p->left[i] = p->right[i] = 0;
            continue;
        }
        const int j = p->pos;
        /* Drop new input during hold, including samples in a partial frame. */
        p->history[j] = !frozen && isfinite(p->input[i]) ? p->input[i] : 0;
        p->left[i] = p->ola_l[j];
        p->right[i] = p->ola_r[j];
        p->ola_l[j] = p->ola_r[j] = 0;
        p->pos = (j + 1) & (p->n - 1);
        if (p->pos % hop == 0) {
            if (!frozen) update_envelopes(csound, p);
            synthesize(csound, p);
        }
    }
    return OK;
}

int32_t spectral_register(CSOUND *csound)
{
    static OENTRY op = {
        .opname = "spectralverb", .dsblksiz = sizeof(Spectral),
        .outypes = "aa", .intypes = "akkkOOoo",
        .init = (SUBR)spectral_init, .perf = (SUBR)spectral_perf
    };
    return csound->AppendOpcodes(csound, &op, 1);
}
