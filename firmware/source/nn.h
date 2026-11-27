/*
 * nn.h - Interface to the heat-island neural network (7 -> 16 -> 8 -> 1, Q4.11 int16).
 *
 * nn_predict   : Brian's assembly version (nn.s)
 * nn_predict_c : C reference version (nn_ref.c), used to check the assembly and to
 *                compare speed. Both must give bit-identical results.
 *
 * GenAI declaration: this header was written with Claude (Anthropic).
 */
#ifndef NN_H
#define NN_H

#include <stdint.h>

/* scratch[] layout. Both versions MUST write every activation here, in this order,
 * so the test can show exactly which layer and neuron is wrong. */
#define NN_SCRATCH_X    0   /* 7 inputs, Q4.11            */
#define NN_SCRATCH_H1   7   /* 16 layer-1 outputs (ReLU)  */
#define NN_SCRATCH_H2   23  /* 8 layer-2 outputs (ReLU)   */
#define NN_SCRATCH_Y    31  /* 1 output, no ReLU          */
#define NN_SCRATCH_LEN  32

/* weights : header [3, 7, 16, 8, 1], then W1 b1 W2 b2 W3 b3 (W is (out, in) row-major)
 * pearson : temp10, rh10, wind10 (tenths), hour 0-23, day of year 1-366
 * scratch : NN_SCRATCH_LEN int16 of working space
 * returns : expected gap, downtown - Pearson, in tenths of a degree C */
typedef int16_t (*nn_fn_t)(const int16_t *weights, const int16_t *pearson, int16_t *scratch);

int16_t nn_predict(const int16_t *weights, const int16_t *pearson, int16_t *scratch);
int16_t nn_predict_c(const int16_t *weights, const int16_t *pearson, int16_t *scratch);

#endif /* NN_H */
