@ =============================================================================
@ led.s - RGB LED driver for the FRDM-K64F (see led.h for the C interface)
@
@ Author: Shub
@
@ void led_init(void);            make the three LED pins GPIO outputs, LED off
@ void led_set(uint32_t color);   r0: bit 0 = red, bit 1 = green, bit 2 = blue
@                                 (1 = on). LED_RED | LED_GREEN = yellow.
@
@ References: SEH500 Lab 7; K64 Reference
@ Manual chapters SIM, PORT and GPIO; FRDM-K64F schematic (LED pins).
@ GenAI declaration: the header comment blocks (this one, the register table,
@ and the pseudocode above each function) were written by Claude (Anthropic).
@ All instructions and inline comments are written by Shub.
@ =============================================================================

        .syntax unified
        .cpu cortex-m4
        .thumb
        .text

@ The three LEDs are ACTIVE LOW: a 0 on the pin turns the LED ON.
@
@   LED     pin     port   bit   mask
@   red     PTB22   B      22    0x00400000
@   blue    PTB21   B      21    0x00200000
@   green   PTE26   E      26    0x04000000
@
@   register      address       what to write
@   SIM_SCGC5     0x40048038    set bit 10 (port B clock) and bit 13 (port E clock): 0x2400
@   PORTB_PCR22   0x4004A058    0x100  (MUX = 1: the pin is a GPIO)
@   PORTB_PCR21   0x4004A054    0x100
@   PORTE_PCR26   0x4004D068    0x100
@   GPIOB_PDOR    0x400FF040    output values, port B (bit = 1 -> LED off)
@   GPIOB_PDDR    0x400FF054    directions,    port B (bit = 1 -> output)
@   GPIOE_PDOR    0x400FF100    output values, port E
@   GPIOE_PDDR    0x400FF114    directions,    port E
@
@ Each "X = X | mask" in the pseudocode is a read-modify-write:
@   ldr address, ldr the value, orr (or bic to clear), str it back.


@ =============================================================================
@ led_init: run once at start-up.
@
@ Pseudocode:
@   SIM_SCGC5   = SIM_SCGC5 | 0x2400          clocks on for port B and E
@   PORTB_PCR22 = 0x100                       the three pins become GPIO
@   PORTB_PCR21 = 0x100
@   PORTE_PCR26 = 0x100
@   GPIOB_PDOR  = GPIOB_PDOR | 0x00600000     red + blue OFF first ...
@   GPIOB_PDDR  = GPIOB_PDDR | 0x00600000     ... THEN make them outputs
@   GPIOE_PDOR  = GPIOE_PDOR | 0x04000000     same for green
@   GPIOE_PDDR  = GPIOE_PDDR | 0x04000000
@
@ Uses r0-r2 only (caller-saved), so no push/pop.
@ =============================================================================
        .global led_init
        .type led_init, %function
led_init:
        @ clocks on for port B and E (SIM_SCGC5)
        ldr r1, =0x40048038     @ System clock gate control Register 5
        ldr r0, [r1]            @ Read current register value
        orr r0, r0, #(1<<10)    @ Enable clock for port B
        orr r0, r0, #(1<<13)    @ Enable clock for port E
        str r0, [r1]            @apply the new setting.

        @ the three pins become GPIO (PCR = 0x100)
        mov r0, #0x00000100     @ To set pin to GPIO mode
        
        ldr r1, =0x4004A058     @ Bit 22, red
        str r0, [r1]            
        ldr r1, =0x4004A054     @ Bit 21, blue
        str r0, [r1]
        ldr r1, =0x4004D068     @ Bit 26, green
        str r0, [r1]

        @ port B: PDOR bits first (LEDs off), then PDDR bits (outputs)
        @ PDOR set red and blue pins high
        ldr r1, =0x400FF040
        ldr r2, [r1]
        ldr r0, =0x00600000     @ Set both red and blue to off
        orr r2, r2, r0
        str r2, [r1]

        @ PDDR configure red and blue pins as outputs
        ldr r1, =0x400FF054
        ldr r2, [r1]
        ldr r0, =0x00600000
        orr r2, r2, r0
        str r2, [r1]

        @ port E: the same for green
        @ PDOR, Configure green pin to high
        ldr r1, =0x400FF100
        ldr r2, [r1]
        ldr r0, =0x04000000     @ set for pin 26
        orr r2, r2, r0
        str r2, [r1]

        @ PDDR, Configure pin 26 as an output
        ldr r1, =0x400FF114
        ldr r2, [r1]
        ldr r0, =0x04000000     @ set for pin 26
        orr r2, r2, r0
        str r2, [r1]

        bx lr @ return to C
        .size led_init, . - led_init


@ =============================================================================
@ led_set: show a colour.
@
@ r0 = color, already there when C calls led_set(color) (AAPCS, Lab 5).
@
@ Pseudocode:
@   value = GPIOB_PDOR                    read
@   value = value | 0x00600000            start with red and blue OFF
@   if (color & 1) != 0:                  red wanted?
@       value = value & ~0x00400000       clear bit 22 -> red ON (bic)
@   if (color & 4) != 0:                  blue wanted?
@       value = value & ~0x00200000       clear bit 21 -> blue ON (bic)
@   GPIOB_PDOR = value                    write back ONCE
@
@   value = GPIOE_PDOR
@   value = value | 0x04000000            green OFF
@   if (color & 2) != 0:                  green wanted?
@       value = value & ~0x04000000       green ON
@   GPIOE_PDOR = value
@
@ Each "if" is tst r0, #bit, then beq past the bic when the bit is 0.
@
@ Registers: r0 = color, r1 = address, r2 = value, r3 = mask.
@ =============================================================================
        .global led_set
        .type led_set, %function
led_set:
        @ port B: read PDOR, red and blue off
        ldr r1, =0x400FF040     @ getting PDOR for red and blue
        ldr r2, [r1]            @ reading PDOR for red and blue
        ldr r3, =0x00600000     @ red and blue
        orr r2, r2, r3          @ both red and blue
        str r2, [r1]            @ configure them off

        @ red bit (bit 0 of r0) set? -> red on
        tst r0, #1
        beq red_not_needed
        ldr r3, =0x00400000     @ GPIOB bit 22
        bic r2, r2, r3          @ active-low: clear bit to turn red on
red_not_needed:

        @ blue bit (bit 2 of r0) set? -> blue on
        tst r0, #4
        beq blue_not_needed
        ldr r3, =0x00200000     @ GPIOB bit 21
        bic r2, r2, r3          @ active-low: clear bit to turn blue on
blue_not_needed:

        @ write port B back
        str r2, [r1]

        @ port E: the same for green (bit 1 of r0)
        ldr r1, =0x400FF100     @ GPIOE_PDOR
        ldr r2, [r1]
        ldr r3, =0x04000000     @ GPIOE bit 26
        orr r2, r2, r3          @ start with green off
        str r2, [r1]
        tst r0, #2              @ green requested?
        beq green_not_needed
        bic r2, r2, r3          @ active-low: clear bit to turn green on
green_not_needed:
        str r2, [r1]

        bx lr @ return to C
        .size led_set, . - led_set
        .end
