/*
 * nn_ref_o2.c - The same C reference network, compiled with -O2.
 *
 * Debug builds compile everything with -O0, which makes C look much slower than
 * a real product would be. This file includes nn_ref.c again under a different
 * function name, with GCC's optimiser turned on for this file only, so the
 * benchmark can compare the assembly against optimised C as well.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#pragma GCC optimize ("O2")

#define nn_predict_c nn_predict_c_o2
#include "nn_ref.c"
