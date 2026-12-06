@ =============================================================================
@ pit_handler.s - PIT channel 0 interrupt handler
@
@ Author: Shub
@
@ void PIT0_IRQHandler(void);   the CPU calls this every 2 s (pit_init in pit.c
@                               set the timer up). It:
@                                 1. clears the PIT flag, or it would fire again at once
@                                 2. sets sample_ready = 1 for the main loop
@
@ References: SEH500 Lab 6 (the same handler in C) and Lab 7 (writing a
@ register from assembly).
@ GenAI declaration: the header comment blocks and the dsb line were written
@ by Claude (Anthropic). The other instructions and inline comments are
@ written by Shub.
@ =============================================================================

        .syntax unified
        .cpu cortex-m4
        .thumb
        .text

@ This is the assembly version of Lab 6's handler:
@
@   void PIT_CHANNEL_0_IRQHANDLER(void) {
@       PIT_ClearStatusFlags(PIT, PIT_CHANNEL_0, kPIT_TimerFlag);   -> step 1
@       sample_ready = 1;                                            -> step 2
@   }
@
@   what             address        what to write
@   PIT_TFLG0        0x4003710C     1  (writing a 1 CLEARS the flag)
@   sample_ready     =sample_ready  1  (a C variable: 1 byte, so store with strb)
@
@ The name PIT0_IRQHandler matters: the startup code's interrupt table calls
@ the function with exactly this name. Uses r0-r1 only, so no push/pop.
@ =============================================================================
        .global PIT0_IRQHandler
        .type PIT0_IRQHandler, %function
PIT0_IRQHandler:
        ldr r0, =0x4003710C     @ Clearing pit interrupt flag
        mov r1, #1
        str r1, [r0]

        ldr r0, =sample_ready   @ C variable to store 1 byte
        mov r1, #1
        strb r1, [r0]

        dsb @ wait for the writes to finish before returning (given, don't remove)
        bx lr @ return from the interrupt
        .size PIT0_IRQHandler, . - PIT0_IRQHandler
        .end
