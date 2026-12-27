/* SPDX-License-Identifier: Apache-2.0 */
/* Dispersive two-spring return. See ../research/SPRING.md. */
#include "ambience.h"

enum { SPRINGS = 2, SECTIONS = 40, BANK = SPRINGS, LINES = SPRINGS * 2 };

typedef struct {
    OPDS h;
    cs_float *left, *right, *input, *rt60, *dispersion, *damping, *drive, *travel_ms;
    AUXCH memory;
    AmbDelay line[LINES];
    int travel[SPRINGS];
    double sr, scale, slew, bass_alpha, treble_alpha, pickup_alpha;
    double bass, treble, pickup, loss[SPRINGS];
    double reflection[SPRINGS], transmission[SPRINGS], pole, chirp, grit;
    int started;
} Spring;

static int32_t spring_init(CSOUND *csound, Spring *p)
{
    const double sr = GetLocalSr(&p->h);
    const double travel = *p->travel_ms == 0 ? 35 : *p->travel_ms;
    if (!(sr >= 8000 && sr <= 384000))
        return csound->InitError(csound, "springverb: expected 8000 to 384000 Hz");
    if (!(travel >= 10 && travel <= 100))
        return csound->InitError(csound, "springverb: expected iTravelMs between 10 and 100");

    p->sr = sr;
    p->scale = csound->Get0dBFS(csound);
    p->slew = amb_alpha(8, sr);
    p->bass_alpha = amb_alpha(78, sr);
    p->treble_alpha = amb_alpha(7200, sr);
    p->pickup_alpha = amb_alpha(3750, sr);
    p->bass = p->treble = p->pickup = 0;
    p->started = 0;
    for (int i = 0; i < SPRINGS; ++i) {
        p->loss[i] = 0;
        p->travel[i] = (int)round(sr * .001 * travel * (i == 0 ? 1 : 1.117));
        amb_size(&p->line[i], 2 * p->travel[i]);
        /* One shared write index per bank. Each section uses a K-sample
           delay, placing the first group delay maximum at sr/(2 K). */
        const int length = (int)round(sr / (i == 0 ? 7200 : 8400));
        p->line[BANK + i].size = SECTIONS * (length < 1 ? 1 : length);
    }
    return amb_alloc(csound, &p->memory, p->line, LINES);
}

/* Each orthogonal junction scatters the incoming wave and the sample
   returning along a short internal delay. Even when the player moves the
   dispersion control, output plus stored energy equals input plus old state. */
static inline double disperse(AmbDelay *bank, double x, double g, double h, double loss)
{
    cs_float *row = bank->data + bank->pos;
    for (int j = 0; j < SECTIONS; ++j) {
        const double state = row[j];
        row[j] = (cs_float)(loss * (h*x - g*state));
        x = g*x + h*state;
    }
    bank->pos += SECTIONS;
    if (bank->pos == bank->size) bank->pos = 0;
    return x;
}

static int32_t spring_perf(CSOUND *csound, Spring *p)
{
    (void)csound;
    const uint32_t block = GetLocalKsmps(&p->h), first = GetKsmpsOffset(&p->h);
    const uint32_t end = block - GetEarlySmps(&p->h);
    const double decay = amb_clamp(*p->rt60, .15, 15);
    const double chirp = .82 * amb_clamp(*p->dispersion, 0, 1);
    const double damping = amb_clamp(*p->damping, 0, 1);
    const double pole = damping * (1 - amb_alpha(725, p->sr));
    const double drive = amb_clamp(*p->drive, 0, 1);
    double feedback[SPRINGS], transmission[SPRINGS];
    for (int i = 0; i < SPRINGS; ++i) {
        /* Charge loss per stored sample. The longest chirps spend much
           more time inside the scattering sections than bass notes do. */
        const int length = p->line[BANK + i].size / SECTIONS;
        transmission[i] = amb_gain(length / p->sr, decay);
        feedback[i] = amb_gain(2 * p->travel[i] / p->sr, decay);
    }
    for (uint32_t n = 0; n < block; ++n) {
        if (n < first || n >= end) {
            p->left[n] = p->right[n] = 0;
            continue;
        }
        const double step = p->started ? p->slew : 1;
        p->started = 1;
        p->chirp += step * (chirp - p->chirp);
        p->grit += step * (20 * drive*drive - p->grit);
        p->pole += step * (pole - p->pole);
        const double h = sqrt(1 - p->chirp*p->chirp);

        /* Limit low rumble and bright input before the driver. At zero
           drive this remains linear. Saturation never enters the loop. */
        const double send = isfinite(p->input[n]) ? p->input[n] / p->scale : 0;
        const double band = amb_lp(send, &p->treble, p->treble_alpha)
                          - amb_lp(send, &p->bass, p->bass_alpha);
        const double hot = p->grit * band;
        const double driven = band * sqrt((1 + .01*p->grit*p->grit) / (1 + hot*hot));
        const double x = amb_lp(driven, &p->pickup, p->pickup_alpha);

        /* The pickup sits halfway around the reflection path. Rotate both
           reflected waves together before exciting the springs again. */
        double back[SPRINGS], wet[SPRINGS];
        for (int i = 0; i < SPRINGS; ++i) {
            const double y = amb_tap(&p->line[i], 2*p->travel[i]);
            back[i] = amb_lp(y, &p->loss[i], 1 - p->pole);
            p->reflection[i] += step * (feedback[i] - p->reflection[i]);
            p->transmission[i] += step * (transmission[i] - p->transmission[i]);
            const double gain = p->reflection[i];
            wet[i] = sqrt(1 - gain*gain) * amb_tap(&p->line[i], p->travel[i]);
        }
        const double mix[2] = {-.96*back[0] + .28*back[1], -.28*back[0] - .96*back[1]};
        for (int i = 0; i < SPRINGS; ++i) {
            const double launch = x + p->reflection[i]*mix[i];
            const double out = disperse(&p->line[BANK + i], launch, p->chirp,
                                        h, p->transmission[i]);
            amb_write(&p->line[i], out);
        }
        p->left[n] = (cs_float)(p->scale * (.84*wet[0] + .16*wet[1]));
        p->right[n] = (cs_float)(p->scale * (.16*wet[0] + .84*wet[1]));
    }
    return OK;
}

int32_t spring_register(CSOUND *csound)
{
    static OENTRY opcodes[] = {
        {.opname = "springverb", .dsblksiz = sizeof(Spring), .outypes = "aa",
         .intypes = "akkkko", .init = (SUBR)spring_init, .perf = (SUBR)spring_perf}
    };
    return csound->AppendOpcodes(csound, opcodes, 1);
}
