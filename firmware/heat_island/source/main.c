/*
 * main.c - Start-up, then run the program or one of the test programs.
 *
 * Change RUN_MODE to choose (the list is in main.h):
 *   RUN_APP          the real program
 *   RUN_NN_QUICK, RUN_NN_INPUTS, RUN_NN_FULL, RUN_NN_BENCH   Brian's nn.s tests
 *   RUN_LED_TEST, RUN_PIT_TEST                               Shub's led.s / pit_handler.s tests
 *   RUN_SENSOR_TEST  DHT20 wiring check
 *
 * Commit it as RUN_APP.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "pin_mux.h"
#include "clock_config.h"
#include "board.h"
#include "peripherals.h"
#include "fsl_debug_console.h"

#include "main.h"
#include "app.h"

#define RUN_MODE RUN_APP

int main(void)
{
    /* Same start-up as the MCUXpresso wizard's main. BOARD_InitBootPeripherals()
     * runs whatever ConfigTools sets up (nothing yet: every peripheral is set
     * up in code). */
    BOARD_InitBootPins();
    BOARD_InitBootClocks();
    BOARD_InitBootPeripherals();
#ifndef BOARD_INIT_DEBUG_CONSOLE_PERIPHERAL
    BOARD_InitDebugConsole();
#endif

#if RUN_MODE == RUN_APP
    app_run();
#elif RUN_MODE == RUN_LED_TEST
    led_test();
#elif RUN_MODE == RUN_PIT_TEST
    pit_test();
#elif RUN_MODE == RUN_SENSOR_TEST
    sensor_test();
#else
    nn_test_main(RUN_MODE);
#endif

    while (1) {
    }
}
