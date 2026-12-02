/*
 * nn_test_main.c - Test program for Brian's assembly network (nn.s).
 *
 * The weights and 22 real test rows are already in test_vectors.h, so nothing
 * has to be sent over serial. Pick a mode with TEST_MODE below:
 *
 *   0 = QUICK: one row (TEST_ROW). The correct inputs are put in scratch[0..6],
 *       nn_predict is called once, and every slot is printed next to the
 *       expected value. Good with a breakpoint on the nn_predict call:
 *       Step Into (F5) goes into nn.s, and the Memory view at "scratch"
 *       shows each value as you strh it.
 *   1 = all 22 rows, inputs given      (issue steps 1-4)
 *   2 = all 22 rows, full test         (issue steps 5-6)
 *   3 = BENCHMARK: cycles per call for assembly vs C (-O0 and -O2), see nn_bench.c
 *
 * The C reference runs first in modes 1 and 2, to prove the test itself works
 * on the board.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "pin_mux.h"
#include "clock_config.h"
#include "board.h"
#include "peripherals.h"
#include "fsl_debug_console.h"

#include "nn.h"
#include "nn_test.h"
#include "test_vectors.h"
#include "nn_bench.h"

#define TEST_MODE 1
#define TEST_ROW  0

#if TEST_MODE == 0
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
#endif

int main(void)
{
    /* Same start-up as the MCUXpresso wizard's main. BOARD_InitBootPeripherals()
     * runs whatever ConfigTools sets up (e.g. Shub's PIT, later). */
    BOARD_InitBootPins();
    BOARD_InitBootClocks();
    BOARD_InitBootPeripherals();
#ifndef BOARD_INIT_DEBUG_CONSOLE_PERIPHERAL
    BOARD_InitDebugConsole();
#endif

    PRINTF("\r\n=== nn.s test, mode %d ===\r\n", TEST_MODE);

#if TEST_MODE == 0
    quick_test(TEST_ROW);
#elif TEST_MODE == 3
    nn_bench_run();
#else
    nn_test_run(nn_predict_c, "C reference", TEST_MODE == 1);
    nn_test_run(nn_predict, "assembly", TEST_MODE == 1);
#endif

    while (1) {
    }
}
