/*
 * nn_ref.c - C reference version of the network, written straight from the README's
 *            fixed-point rules. Used to check Brian's assembly (nn.s) and to compare speed.
 *
 * Integer only: 32-bit multiply-accumulate, arithmetic shift right, saturate, ReLU.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "nn.h"
#include "model.h"   /* HOUR_TAB, DOY_TAB, IN_M10, IN_K, IN_S, OUT_KO, OUT_MO10 */

#define FRAC  11       /* Q4.11 */
#define X_MAX 8192     /* inputs clamped to +-4.0 */

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* One fully connected layer: y[o] = sat16((sum x[i]*W[o][i] + (b[o] << 11)) >> 11).
 * W is n_out rows of n_in weights; the n_out biases follow right after W.
 * Returns a pointer to the next layer's weights. */
static const int16_t *dense(const int16_t *x, const int16_t *w, int16_t *y,
                            int n_in, int n_out, int relu)
{
    const int16_t *b = w + n_in * n_out;
    for (int o = 0; o < n_out; o++) {
        int32_t acc = (int32_t)b[o] << FRAC;
        for (int i = 0; i < n_in; i++)
            acc += (int32_t)x[i] * w[o * n_in + i];
        int32_t a = clamp32(acc >> FRAC, -32768, 32767);
        if (relu && a < 0)
            a = 0;
        y[o] = (int16_t)a;
    }
    return b + n_out;
}

int16_t nn_predict_c(const int16_t *weights, const int16_t *pearson, int16_t *scratch)
{
    int16_t *x = scratch + NN_SCRATCH_X;

    /* Inputs 0-2: (raw10 - M10) * K >> 16, clamped */
    for (int i = 0; i < 3; i++)
        x[i] = (int16_t)clamp32(((pearson[i] - IN_M10[i]) * IN_K[i]) >> IN_S, -X_MAX, X_MAX);

    /* Inputs 3-6: sin/cos of hour and day of year, from tables */
    int hour = pearson[3], doy = pearson[4];
    x[3] = HOUR_TAB[hour * 2];
    x[4] = HOUR_TAB[hour * 2 + 1];
    x[5] = DOY_TAB[(doy - 1) * 2];
    x[6] = DOY_TAB[(doy - 1) * 2 + 1];

    /* Three layers; sizes come from the header [3, 7, 16, 8, 1] */
    const int16_t *w = weights + 5;
    w = dense(scratch + NN_SCRATCH_X,  w, scratch + NN_SCRATCH_H1, weights[1], weights[2], 1);
    w = dense(scratch + NN_SCRATCH_H1, w, scratch + NN_SCRATCH_H2, weights[2], weights[3], 1);
    (void)dense(scratch + NN_SCRATCH_H2, w, scratch + NN_SCRATCH_Y, weights[3], weights[4], 0);

    /* Output: Q4.11 -> tenths of a degree */
    return (int16_t)(((int32_t)scratch[NN_SCRATCH_Y] * OUT_KO >> IN_S) + OUT_MO10);
}
