/*
 * nn_test_main.c - Test program for Brian's assembly network (nn.s).
 *
 * Run from main.c by choosing one of the RUN_NN_* modes there. The weights and
 * 22 real test rows are already in test_vectors.h, so nothing has to be sent
 * over serial.
 *
 *   RUN_NN_QUICK  : one row (TEST_ROW). The correct inputs are put in
 *                   scratch[0..6], nn_predict is called once, and every slot is
 *                   printed next to the expected value. Good with a breakpoint on
 *                   the nn_predict call: Step Into (F5) goes into nn.s, and the
 *                   Memory view at "scratch" shows each value as you strh it.
 *   RUN_NN_INPUTS : all 22 rows, inputs given      (issue steps 1-4)
 *   RUN_NN_FULL   : all 22 rows, full test         (issue steps 5-6)
 *   RUN_NN_BENCH  : cycles per call for assembly vs C (-O0 and -O2), see nn_bench.c
 *
 * The C reference runs first in the 22-row modes, to prove the test itself
 * works on the board.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_debug_console.h"

#include "main.h"
#include "nn.h"
#include "nn_test.h"
#include "test_vectors.h"
#include "nn_bench.h"

#define TEST_ROW 0

static const char *slot_stage(int i)
{
    if (i < NN_SCRATCH_H1) return "x ";
    if (i < NN_SCRATCH_H2) return "h1";
    if (i < NN_SCRATCH_Y)  return "h2";
    return "y ";
}

static int slot_index(int i)
{
    if (i < NN_SCRATCH_H1) return i - NN_SCRATCH_X;
    if (i < NN_SCRATCH_H2) return i - NN_SCRATCH_H1;
    if (i < NN_SCRATCH_Y)  return i - NN_SCRATCH_H2;
    return 0;
}

static void quick_test(int row)
{
    static int16_t scratch[NN_SCRATCH_LEN];   /* static: easy to find in the Memory view */
    const nn_vector_t *v = &NN_VECTORS[row];

    for (int i = 0; i < NN_SCRATCH_LEN; i++)
        scratch[i] = (i < NN_SCRATCH_H1) ? v->expect[i] : (int16_t)0x5A5A;

    PRINTF("\r\nQuick test, row %d (%s)\r\n", row, v->time);
    PRINTF("pearson = %s%d %s%d %s%d hour %d doy %d\r\n",
           SIGNED(v->pearson[0]), SIGNED(v->pearson[1]), SIGNED(v->pearson[2]),
           v->pearson[3], v->pearson[4]);

    int16_t gap10 = nn_predict(NN_TEST_WEIGHTS, v->pearson, scratch);   /* <- breakpoint here */

    for (int i = 0; i < NN_SCRATCH_LEN; i++) {
        int ok = scratch[i] == v->expect[i];
        /* No "-" flags here: the SDK PRINTF (PRINTF_ADVANCED_ENABLE 0) can't parse them
         * and then reads the wrong arguments. SIGNED() handles negative numbers. */
        PRINTF("%s_%2d   expected %s%d, got %s%d  %s\r\n", slot_stage(i), slot_index(i),
               SIGNED(v->expect[i]), SIGNED(scratch[i]),
               ok ? "" : (scratch[i] == (int16_t)0x5A5A ? "<- never written" : "<- WRONG"));
    }
    PRINTF("gap10   expected %s%d, got %s%d  %s\r\n", SIGNED(v->gap10), SIGNED(gap10),
           gap10 == v->gap10 ? "" : "<- WRONG");
}

void nn_test_main(int mode)
{
    PRINTF("\r\n=== nn.s test, mode %d ===\r\n", mode);

    if (mode == RUN_NN_QUICK) {
        quick_test(TEST_ROW);
    } else if (mode == RUN_NN_BENCH) {
        nn_bench_run();
    } else {
        int give_inputs = (mode == RUN_NN_INPUTS);
        nn_test_run(nn_predict_c, "C reference", give_inputs);
        nn_test_run(nn_predict, "assembly", give_inputs);
    }
}
