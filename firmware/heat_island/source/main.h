/*
 * main.h - Run modes for main.c, and the test programs it can start.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef MAIN_H
#define MAIN_H

/* Pick one in main.c (RUN_MODE). */
#define RUN_APP          0   /* the real program: sensor + serial + network + LED */
#define RUN_NN_QUICK     1   /* nn.s: one test row, every value printed       */
#define RUN_NN_INPUTS    2   /* nn.s: 22 rows, inputs given                     */
#define RUN_NN_FULL      3   /* nn.s: 22 rows, full test                        */
#define RUN_NN_BENCH     4   /* nn.s: cycle counts vs C                         */
#define RUN_LED_TEST     5   /* led.s: cycle through the colours (Shub)        */
#define RUN_PIT_TEST     6   /* pit_handler.s: print every PIT tick (Shub)     */
#define RUN_SENSOR_TEST  7   /* DHT20: print temperature and humidity          */

void nn_test_main(int mode);   /* nn_test_main.c */
void led_test(void);           /* hw_tests.c */
void pit_test(void);           /* hw_tests.c */
void sensor_test(void);        /* hw_tests.c */

#endif /* MAIN_H */
