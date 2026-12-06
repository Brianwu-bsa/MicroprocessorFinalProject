/*
 * pit.h - The sample timer: PIT channel 0 interrupts every SAMPLE_PERIOD_MS.
 *
 *   pit_init()        (pit.c, C)          clock on, period, interrupt on, start
 *   PIT0_IRQHandler   (pit_handler.s, Shub) clears the PIT flag, sets sample_ready = 1
 *
 * The main loop sees sample_ready == 1, clears it, and takes one sample.
 *
 * PIT_READY: 1 = samples are timed by the PIT interrupt (Shub's handler).
 * Set it to 0 to skip pit_init() and time samples with the CPU cycle counter
 * instead (the fallback used before the handler was written).
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef PIT_H
#define PIT_H

#include <stdint.h>

#define PIT_READY         1
#define SAMPLE_PERIOD_MS  2000

extern volatile uint8_t sample_ready;   /* defined in pit.c */

void pit_init(void);

#endif /* PIT_H */
