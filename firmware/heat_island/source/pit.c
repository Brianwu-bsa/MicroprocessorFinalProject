/*
 * pit.c - PIT channel 0 setup: one interrupt every SAMPLE_PERIOD_MS.
 *
 * Done in code with the SDK PIT driver (instead of ConfigTools), so nobody has
 * to regenerate the shared board files. The interrupt handler itself,
 * PIT0_IRQHandler, is Shub's assembly in pit_handler.s.
 *
 * References: NXP SDK fsl_pit API; SEH500 Lab 6 (same PIT, set up there by
 * ConfigTools).
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_common.h"
#include "fsl_clock.h"
#include "fsl_pit.h"

#include "pit.h"

volatile uint8_t sample_ready = 0;   /* PIT0_IRQHandler sets 1; the main loop clears it */

void pit_init(void)
{
    pit_config_t cfg;
    PIT_GetDefaultConfig(&cfg);
    cfg.enableRunInDebug = true;                     /* keep ticking while paused in the debugger */
    PIT_Init(PIT, &cfg);                             /* clock gate on (SIM_SCGC6), module on */

    /* The PIT counts the 60 MHz bus clock: 2000 ms = 120,000,000 counts. */
    PIT_SetTimerPeriod(PIT, kPIT_Chnl_0,
                       (uint32_t)MSEC_TO_COUNT(SAMPLE_PERIOD_MS, CLOCK_GetFreq(kCLOCK_BusClk)));
    PIT_EnableInterrupts(PIT, kPIT_Chnl_0, kPIT_TimerInterruptEnable);
    EnableIRQ(PIT0_IRQn);                            /* NVIC: let PIT channel 0 interrupt the CPU */
    PIT_StartTimer(PIT, kPIT_Chnl_0);
}
