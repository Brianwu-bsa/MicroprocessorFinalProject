/*
 * app.h - The heat-island node itself (the main loop) and its helpers.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef APP_H
#define APP_H

#include <stdint.h>

#define HOT_THRESHOLD10  15   /* hot spot if measured gap - expected gap > 1.5 C */

/* 1 = no DHT20 attached: fake the block temperature instead, so the serial
 * link, the network and the LED can be tested without the sensor. It climbs
 * from the network's expected value - 1.0 C to + 3.5 C in 0.5 C steps (one
 * per sample), then restarts, so the result goes normal -> hot spot -> normal.
 * Commit it as 0. */
#define SIMULATE_SENSOR  0

void app_run(void);           /* never returns */

/* 1 once every SAMPLE_PERIOD_MS: from Shub's PIT if PIT_READY, else from the cycle counter. */
int sample_due(void);

/* Turn on the Cortex-M4 cycle counter (DWT->CYCCNT). */
void cycle_counter_init(void);

#endif /* APP_H */
