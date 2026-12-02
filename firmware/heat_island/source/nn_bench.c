/*
 * nn_bench.c - Speed comparison: Brian's assembly network vs the C reference.
 *
 * Uses the Cortex-M4 cycle counter (DWT->CYCCNT), which counts every CPU clock.
 * Each version runs RUNS times over all 22 test rows with interrupts off; the
 * cost of an empty function call is measured the same way and subtracted, so
 * the numbers are the network itself.
 *
 * Versions:
 *   assembly      nn_predict        (nn.s)
 *   C, as built   nn_predict_c      (nn_ref.c, project optimisation: -O0 in Debug)
 *   C, -O2        nn_predict_c_o2   (nn_ref_o2.c: the same C compiled with -O2)
 *
 * Outputs are ignored: this only measures time.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_device_registers.h"   /* CMSIS: DWT, CoreDebug, SystemCoreClock */
#include "fsl_debug_console.h"

#include "nn.h"
#include "nn_bench.h"
#include "test_vectors.h"

#define RUNS 100   /* passes over all 22 rows -> 2200 calls per version */

int16_t nn_predict_c_o2(const int16_t *weights, const int16_t *pearson, int16_t *scratch);

/* Does nothing: measures the cost of the loop + call itself. */
static int16_t empty_fn(const int16_t *w, const int16_t *p, int16_t *s)
{
    (void)w; (void)p; (void)s;
    return 0;
}

/* Total cycles for RUNS x 22 calls of fn. */
static uint32_t time_fn(nn_fn_t fn)
{
    static int16_t scratch[NN_SCRATCH_LEN];
    uint32_t start, end;

    fn(NN_TEST_WEIGHTS, NN_VECTORS[0].pearson, scratch);   /* warm-up: fill flash cache */

    __disable_irq();
    start = DWT->CYCCNT;
    for (int run = 0; run < RUNS; run++) {
        for (int r = 0; r < NN_NUM_VECTORS; r++) {
            const int16_t *p = NN_VECTORS[r].pearson;
            for (int i = 0; i < NN_SCRATCH_X + 7; i++)      /* inputs, so the layers get real data */
                scratch[i] = NN_VECTORS[r].expect[i];
            fn(NN_TEST_WEIGHTS, p, scratch);
        }
    }
    end = DWT->CYCCNT;
    __enable_irq();
    return end - start;   /* unsigned subtraction is correct even if CYCCNT wrapped once */
}

static void report(const char *name, uint32_t total, uint32_t overhead)
{
    uint32_t calls  = (uint32_t)RUNS * NN_NUM_VECTORS;
    uint32_t net    = (total > overhead) ? total - overhead : 0;
    uint32_t cycles = net / calls;                                       /* per call */
    uint32_t us100  = (uint32_t)(((uint64_t)cycles * 100000000u) / SystemCoreClock); /* us * 100 */

    PRINTF("%s: %d cycles per call = %d.%d%d us\r\n", name, (int)cycles,
           (int)(us100 / 100), (int)(us100 / 10 % 10), (int)(us100 % 10));
}

void nn_bench_run(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* turn on the trace block (DWT) */
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;             /* start the cycle counter */

    PRINTF("\r\n--- Benchmark: %d calls each, core clock %d MHz ---\r\n",
           RUNS * NN_NUM_VECTORS, (int)(SystemCoreClock / 1000000u));

    uint32_t overhead = time_fn(empty_fn);
    report("assembly    ", time_fn(nn_predict),      overhead);
    report("C, as built ", time_fn(nn_predict_c),    overhead);
    report("C, -O2      ", time_fn(nn_predict_c_o2), overhead);
    PRINTF("(All versions do the full network: input scaling, 3 layers, output scaling.)\r\n");
}
