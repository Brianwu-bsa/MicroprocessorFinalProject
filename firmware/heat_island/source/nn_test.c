/*
 * nn_test.c - Check a network implementation against the 22 rows in test_vectors.h.
 *
 * For each row it compares, in order: the 7 inputs (x), layer 1 (h1), layer 2 (h2),
 * the output (y) and the returned gap10. It prints only the FIRST wrong value of a
 * row, because everything after it is wrong too.
 *
 * On the board it prints with the SDK's PRINTF. Build with -DNN_TEST_PC to use printf.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "nn_test.h"
#include "test_vectors.h"

#ifdef NN_TEST_PC
#include <stdio.h>
#define OUT printf
#else
#include "fsl_debug_console.h"
#define OUT PRINTF
#endif

#define UNWRITTEN 0x5A5A   /* scratch is filled with this first, to spot values never written */

/* Name of scratch slot i, e.g. "h1_5" */
static void slot_name(int i, char *buf)
{
    const char *stage;
    int n;
    if (i < NN_SCRATCH_H1)      { stage = "x";  n = i - NN_SCRATCH_X; }
    else if (i < NN_SCRATCH_H2) { stage = "h1"; n = i - NN_SCRATCH_H1; }
    else if (i < NN_SCRATCH_Y)  { stage = "h2"; n = i - NN_SCRATCH_H2; }
    else                        { stage = "y";  n = 0; }
    /* small hand-rolled formatter: the SDK PRINTF has no sprintf */
    while (*stage) *buf++ = *stage++;
    *buf++ = '_';
    if (n >= 10) *buf++ = (char)('0' + n / 10);
    *buf++ = (char)('0' + n % 10);
    *buf = '\0';
}

int nn_test_run(nn_fn_t fn, const char *name, int give_inputs)
{
    int16_t scratch[NN_SCRATCH_LEN];
    int failed = 0;
    int first = give_inputs ? NN_SCRATCH_H1 : NN_SCRATCH_X;   /* first slot to check */

    OUT("\r\n--- %s: %d test rows%s ---\r\n", name, NN_NUM_VECTORS,
        give_inputs ? " (inputs given, x not checked)" : "");
    for (int r = 0; r < NN_NUM_VECTORS; r++) {
        const nn_vector_t *v = &NN_VECTORS[r];
        for (int i = 0; i < NN_SCRATCH_LEN; i++)
            scratch[i] = (i < first) ? v->expect[i] : (int16_t)UNWRITTEN;

        int16_t gap10 = fn(NN_TEST_WEIGHTS, v->pearson, scratch);

        int bad = -1;
        for (int i = first; i < NN_SCRATCH_LEN && bad < 0; i++)
            if (scratch[i] != v->expect[i])
                bad = i;

        if (bad >= 0) {
            char slot[8];
            slot_name(bad, slot);
            OUT("row %2d (%s): %s expected %s%d, got %s%d%s\r\n", r, v->time, slot,
                SIGNED(v->expect[bad]), SIGNED(scratch[bad]),
                scratch[bad] == (int16_t)UNWRITTEN ? " (never written)" : "");
            failed++;
        } else if (gap10 != v->gap10) {
            OUT("row %2d (%s): layers OK but gap10 expected %s%d, got %s%d\r\n",
                r, v->time, SIGNED(v->gap10), SIGNED(gap10));
            failed++;
        }
    }
    OUT("%s: %d/%d rows match%s\r\n", name, NN_NUM_VECTORS - failed, NN_NUM_VECTORS,
        failed ? "" : "  ** ALL PASS **");
    return failed;
}
