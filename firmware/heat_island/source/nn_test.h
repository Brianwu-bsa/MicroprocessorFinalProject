/*
 * nn_test.h - Check a network implementation against the 22 rows in test_vectors.h.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef NN_TEST_H
#define NN_TEST_H

#include "nn.h"

/* Runs fn on every test row and prints the first wrong value of each failing row.
 * give_inputs = 1: scratch[0..6] is pre-filled with the correct inputs and x is not
 *                  checked, so the layers can be tested before input scaling exists.
 * give_inputs = 0: the full test, including input scaling.
 * Returns the number of failing rows (0 = everything matches). */
int nn_test_run(nn_fn_t fn, const char *name, int give_inputs);

#endif /* NN_TEST_H */
