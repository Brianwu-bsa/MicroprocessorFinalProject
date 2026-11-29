/*
 * nn_pc_test.c - Run the C reference network against the test vectors on a PC.
 *
 * Build and run from the repo root (needs gcc):
 *   gcc -DNN_TEST_PC -I firmware/heat_island/source tools/nn_pc_test.c firmware/heat_island/source/nn_ref.c firmware/heat_island/source/nn_test.c -o nn_pc_test
 *   ./nn_pc_test
 *
 * A "stub" version (returns 0, writes nothing) is also run, to show what failures look like.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "nn_test.h"

static int16_t stub(const int16_t *w, const int16_t *p, int16_t *s)
{
    (void)w; (void)p; (void)s;
    return 0;
}

int main(void)
{
    int ref_failed = nn_test_run(nn_predict_c, "C reference", 0);
    ref_failed += nn_test_run(nn_predict_c, "C reference", 1);
    nn_test_run(stub, "stub (expected to fail)", 1);
    return ref_failed;
}
