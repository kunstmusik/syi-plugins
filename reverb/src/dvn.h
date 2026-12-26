/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SYI_DVN_H
#define SYI_DVN_H

#include "stereo_convolution.h"

typedef struct {
    OPDS h;
    cs_float *left, *right, *input, *seconds;
    cs_float *args[7];  /* Classic uses three, extended four, binaural seven. */
    StereoConvolution engine;
    void *mix_forward, *mix_inverse;
    int mix_size;
} VelvetVerb;

int32_t dvn_init(CSOUND *, VelvetVerb *);
int32_t edvn_init(CSOUND *, VelvetVerb *);
int32_t bdvn_init(CSOUND *, VelvetVerb *);
int32_t dvn_perf(CSOUND *, VelvetVerb *);

#endif
