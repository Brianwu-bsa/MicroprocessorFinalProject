/*
 * nn_test.h - Check a network implementation against the 22 rows in test_vectors.h.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef NN_TEST_H
#define NN_TEST_H

#include "nn.h"

/* The SDK PRINTF (PRINTF_ADVANCED_ENABLE 0) prints a negative %d as a huge unsigned
 * number (-27 -> 4294967269). SIGNED(v) expands to TWO arguments for "%s%d":
 * the sign as text, then the magnitude.  Example: PRINTF("%s%d", SIGNED(-27)) -> -27 */
#define SIGNED(v) ((v) < 0 ? "-" : ""), ((v) < 0 ? -(int)(v) : (int)(v))

/* Runs fn on every test row and prints the first wrong value of each failing row.
 * give_inputs = 1: scratch[0..6] is pre-filled with the correct inputs and x is not
 *                  checked, so the layers can be tested before input scaling exists.
 * give_inputs = 0: the full test, including input scaling.
 * Returns the number of failing rows (0 = everything matches). */
int nn_test_run(nn_fn_t fn, const char *name, int give_inputs);

#endif /* NN_TEST_H */
