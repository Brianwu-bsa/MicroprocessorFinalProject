/*
 * pit.h - The sample timer: PIT channel 0 interrupts every SAMPLE_PERIOD_MS.
 *
 *   pit_init()        (pit.c, C)          clock on, period, interrupt on, start
 *   PIT0_IRQHandler   (pit_handler.s, Shub) clears the PIT flag, sets sample_ready = 1
 *
 * The main loop sees sample_ready == 1, clears it, and takes one sample.
 *
 * PIT_READY: 0 until Shub's handler works. While it's 0, pit_init() is not
 * called and the main loop times its samples with the CPU cycle counter
 * instead. Shub sets it to 1 in issue step 4.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef PIT_H
#define PIT_H

#include <stdint.h>

#define PIT_READY         0
#define SAMPLE_PERIOD_MS  2000

extern volatile uint8_t sample_ready;   /* defined in pit.c */

void pit_init(void);

#endif /* PIT_H */
