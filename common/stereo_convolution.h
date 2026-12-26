/* SPDX-License-Identifier: Apache-2.0 */
#ifndef SYI_STEREO_CONVOLUTION_H
#define SYI_STEREO_CONVOLUTION_H

#include "csdl.h"

/* Uniformly partitioned convolution of planar inputs to two outputs.
   Kernels are contiguous rows L0, L1, ..., R0, R1, ... of 'length' samples.
   Embed the state in a Csound opcode instance for AUXCH and FFT ownership. */
typedef struct {
    AUXCH storage;
    void *forward, *inverse;
    cs_float *filters, *history, *ears, *overlap;
    int channels, hop, fft_size, partitions, current, ready, fill;
} StereoConvolution;

int32_t stereo_conv_init(CSOUND *, StereoConvolution *, int channels,
                         int hop, int length, const cs_float *kernels);
void stereo_conv_process(CSOUND *, StereoConvolution *, OPDS *,
                         const cs_float *input, cs_float *left, cs_float *right);

#endif
