@ =============================================================================
@ nn.s - Heat-island neural network inference (7 -> 16 -> 8 -> 1), Q4.11 int16
@
@ Author: Brian Wu
@
@ int16_t nn_predict(const int16_t *weights,   r0: header [3,7,16,8,1], then W1 b1 W2 b2 W3 b3
@                    const int16_t *pearson,   r1: temp10, rh10, wind10, hour, doy
@                    int16_t *scratch);        r2: x[0..6] h1[7..22] h2[23..30] y[31]
@ returns gap10 (tenths of a degree C) in r0
@
@ Status: complete. Matches the C reference bit for bit on all 22 test rows
@ (RUN_NN_FULL) and runs in about 2,700 cycles per call (RUN_NN_BENCH).
@
@ References: README "Fixed-point format (Q4.11)"; SEH500 Labs 3-6; ARM AAPCS
@ (Procedure Call Standard for the Arm Architecture); ARMv7-M Architecture
@ Reference Manual (ssat, usat, mla, ldrsh).
@ GenAI declaration: the header blocks (this one, the memory map and the
@ function headers with the register tables) were written by Claude
@ (Anthropic). All instructions and inline comments are written by Brian.
@ =============================================================================

        .syntax unified
        .cpu cortex-m4
        .thumb
        .text

@ Memory (every element is an int16 = 2 bytes, so byte offset = index * 2):
@
@   weights: [3 7 16 8 1] [W1: 16x7] [b1: 16] [W2: 8x16] [b2: 8] [W3: 1x8] [b3: 1]
@             byte 0       byte 10    byte 234 byte 266   byte 522 byte 538 byte 554
@
@   scratch: [x: 7] [h1: 16] [h2: 8] [y: 1]
@             byte 0 byte 14  byte 46 byte 62
@
@ Each layer:  out[o] = act( (b[o] << 11 + sum_i in[i] * W[o][i]) asr 11 ),  o = 0 .. n_out-1
@              act = saturate + ReLU on hidden layers, saturate only on the output layer.
@ Each layer's biases follow its weights, and the next layer's weights follow those biases.


@ =============================================================================
@ dense_layer: one fully connected layer.
@
@ Arguments:
@   r0 = pointer to the inputs (in[0])
@   r1 = pointer to this layer's weights (W[0][0]); the biases follow W
@   r2 = pointer to the outputs (out[0])
@   r3 = packed sizes: n_in (bits 0-7) | n_out << 8 (bits 8-15) | relu << 16 (bit 16)
@
@ Registers:
@   r3  = input pointer (reset to the first input for every neuron)
@   r4  = W pointer (never reset: row o+1 follows row o)
@   r5  = bias pointer (moves on by one bias per neuron)
@   r6  = accumulator      r7 = input counter     r8 = in[i]     r9 = W[o][i]
@   r10 = neuron counter   r11 = n_in             r12 = ReLU flag
@ =============================================================================
        .global dense_layer
        .type dense_layer, %function
dense_layer:
        push {r4-r11, lr} @ push these all to the stack to retrieve later

		@ Unpack r3
        @ last 8 bits are for n_in, the next 8 bits are for n_out, the next 1 is the relu flag
        and r11, r3, #0xFF @ mask out anything but the last 8 bits to get r11 is n_in

        lsr r3, r3, #8 @ remove the last 8 bits to shift over n_out

        and r10, r3, #0xFF @ r10 is n_out

        lsr r3, r3, #8 @ remove the last 8 bits to shift over to the relu bit

        and r12, r3, #0x01 @ mask out the relu bit, r12 is relu on/off

		@ Weight, bias pointer, along with weight.size (m x n)
		@ set the weight pointer W to the start
        mov r4, r1

        mul r5, r11, r10 @ n_in * n_out = number of individual weights in the layer
        lsl r5, #1 @ r5 * 2
        add r5, r5, r4 @ + W (r4) = first bias

neuron_loop:
        mov r3, r0 @ set r3 to the start since it was used as a temp register in the code above

		@ set acc = bias and convert to Q8.22
        ldrsh r6, [r5], #2 @ load the value of the bias using the address r5 into the accumulator
        lsl r6, r6, #11 @ mul by 2048 convert Q4.11 -> Q8.22

        mov r7, r11 @ set input_counter = n_in, decremented later
input_loop:
        ldrsh r8, [r3], #2 @ x[i]
        ldrsh r9, [r4], #2 @ W[o][i]
        mla r6, r8, r9, r6 @ r6 (acc) = r8 (x) * r9 (w) + r6 (which is the bias in acc)
        subs r7, r7, #1 @ decrement and set the flags
        bne input_loop @ if not 0, loop back to input_loop and continue mla

		@ convert back to Q4.11, clamp (signed saturate), ReLU, and store
        asr r6, r6, #11 @ bit shift right with sign extension (Q8.22 -> Q4.11)

        cmp r12, #1 @ check if we are applying relu
        beq ReLU @ if r12 is 1 we branch to relu
        ssat r6, #16, r6 @ clamp to -2^(16 - 1) to 2^(16 - 1) - 1
        b ReLU_done @ prevent fall through and skip relu if the flag is off

ReLU:
        usat r6, #15, r6 @ clamp to 0 to 32767 (indirectly also applies ReLU)
ReLU_done:
        strh r6, [r2], #2 @ store acc into the outputs then move to the next index.

        subs r10, #1 @ decrement (neuron counter - 1) and set flags
        bgt neuron_loop @ if we still have neurons (> 0) then continue looping

        pop {r4-r11, pc} @ restore these registers
        .size dense_layer, . - dense_layer


@ =============================================================================
@ nn_predict: the function C calls.
@
@ Steps: input scaling x[0..2], time features x[3..6] from the {sin, cos}
@ lookup tables, the three layers, output scaling.
@
@ Registers kept across the bl calls (dense_layer and clamp may change r0-r3):
@   r4 = weights      r5 = pearson      r6 = scratch
@ =============================================================================
        .global nn_predict
        .type nn_predict, %function

nn_predict:
        push {r4-r6, lr} @ push these all to the stack to retrieve later

        @ save r0-r2 since they will be used by dense_layer into r4-r6
        mov r4, r0 @ r4 = r0
        mov r5, r1 @ r5 = r1
        mov r6, r2 @ r6 = r2

        @ r4 = weights, r5 = pearson, r6 = scratch
        @ Input scaling: x[0..2] = clamp(((raw10 - M10) * K) >> 16), -8192 to 8192
        @ apply loop unroll

        @ for x[0] temperature
        ldrsh r0, [r5] @ load the value into r0 (x[0]) @ pearson[0]
        sub r0, r0, #92 @ raw10 - M10

        ldr r3, =1199877 @ r3 = k, use ldr since it is too big for movw (> 2^16 - 1)
        mul r0, r0, r3 @ (raw10 - M10) * K
        asr r0, r0, #16 @ >> 16
        bl clamp @ clamp r0 to -8192 to 8192
        strh r0, [r6] @ store r0 -> scratch[0] (r6), scratch[0] = x[0]

        @ for x[1] rh
        ldrsh r0, [r5, #2] @ load the value into r0 (x[1]) @ pearson[1]
        sub r0, r0, #683 @ raw10 - M10

        ldr r3, =792886 @ r3 = k, use ldr since it is too big for movw (> 2^16 - 1)
        mul r0, r0, r3 @ (raw10 - M10) * K
        asr r0, r0, #16 @ >> 16
        bl clamp @ clamp r0 to -8192 to 8192
        strh r0, [r6, #2] @ store r0 -> scratch[1] (r6), scratch[1] = x[1]

        @ for x[2] wind
        ldrsh r0, [r5, #4] @ load the value into r0 (x[2]) @ pearson[2]
        sub r0, r0, #165 @ raw10 - M10

        ldr r3, =1451545 @ r3 = k, use ldr since it is too big for movw (> 2^16 - 1)
        mul r0, r0, r3 @ (raw10 - M10) * K
        asr r0, r0, #16 @ >> 16
        bl clamp @ clamp r0 to -8192 to 8192
        strh r0, [r6, #4] @ store r0 -> scratch[2] (r6), scratch[2] = x[2]

        @ for x[3], x[4] hour of day
        ldrsh r0, [r5, #6] @ load time lookup table value, r0 = pearson[3]
        lsl r0, r0, #2 @ row offset = hour * 4 (rH)

        ldr r1, =nn_hour_tab @ r1 is the lookup table addr (rT)

        add r3, r0, r1 @ r3 (addr of this row's sin) = rH + rT
        ldrsh r3, [r3] @ get the integer at addr r3, r3 = sin
        strh r3, [r6, #6] @ store into scratch, scratch[3] = x[3]

        @ x[4]
        add r3, r0, r1 @ could save 1 instr given 1 more register
        add r3, r3, #2 @ rT + rH + 2, this row's cos
        ldrsh r3, [r3] @ get integer at addr r3, r3 = cos
        strh r3, [r6, #8] @ store into scratch, scratch[4] = x[4]

        @ for x[5], x[6], Day of Year (DOY)
        ldrsh r0, [r5, #8] @ load DOY lookup table value
        sub r0, r0, #1 @ [1, 366] -> [0, 365]
        lsl r0, r0, #2 @ multiply by 4 (rH)

        ldr r1, =nn_doy_tab @ r1 is the lookup table addr (rT)

        add r3, r0, r1 @ r3 = rH + rT, address of this row's sin
        ldrsh r3, [r3] @ get the integer at addr r3, r3 = sin
        strh r3, [r6, #10] @ store into scratch, scratch[5] = x[5]

        @ x[6]
        add r3, r0, r1 @ could save 1 instr given 1 more register
        add r3, r3, #2 @ rT + rH + 2
        ldrsh r3, [r3] @ get the integer at addr r3, r3 = cos
        strh r3, [r6, #12] @ store into scratch, scratch[6] = x[6]

        @ r4 = weights, r5 = pearson, r6 = scratch
        @ first dense layer requires r0 = scratch, r1 = weights + 10, r2 = scratch + 14
        mov r0, r6 @ set r0 = scratch
        add r1, r4, #10 @ set r1 = weights + 10, 2 * 5 (header)
        add r2, r6, #14 @ set r2 = scratch + 14, 2 * 7 (input vector x)
        ldr r3, =0x00011007 @ layer 1: n_in = 7, n_out = 16, ReLU on, all in packed format
        bl dense_layer @ call dense layer

        add r0, r6, #14 @ 2 * 7 (input vector x), skip over the input, start at the first layer's outputs
        add r1, r4, #266 @ 2 (halfword) * (5 (header) + 7 (n_in) * 16 (n_out) + 16 (b1)) = 266
        add r2, r6, #46 @ 2 * (7 (input vector x) + 16 (n_out)), skip over the output from last layer and go into empty scratch.
        ldr r3, =0x00010810 @ layer 2: n_in = 16, n_out = 8, ReLU on
        bl dense_layer @ call dense layer

        add r0, r6, #46 @ skip over last layer's input to its output
        add r1, r4, #538 @ W + 266 (from W1) + 2 (halfword) * (8 (n_out) * 16 (n_in) + 8 (bias or n_out)) = 538
        add r2, r6, #62 @ 46 + 16 (from previous layer's output, also n_in)
        ldr r3, =0x00000108 @ layer 3: n_in = 8, n_out = 1, ReLU off
        bl dense_layer @ call dense layer

		@ output scaling gap10 = ((y * KO) >> 16) + MO10
        ldrsh r0, [r6, #62] @ load the value into r0 at scratch + 62 (y), r0 = y
        mov r1, #371 @ load KO into r1
        mul r0, r0, r1 @ y * KO (r1)
        asr r0, r0, #16 @ (y * KO) >> 16
        add r0, r0, #6 @ (y * KO) >> 16 + MO10, return value already in r0


        pop {r4-r6, pc} @ restore these registers
        .size nn_predict, . - nn_predict


@ =============================================================================
@ clamp: r0 = r0 limited to -8192 .. 8192 (the range of a scaled input).
@ Changes r2. Only nn_predict calls it, and nn_predict has no data in r2 then.
@ =============================================================================
clamp:
        ldr r2, =-8192 @ r2 is free to use here
        cmp r0, #8192 @ > 8192 ?
        it gt @ greater than
        movgt r0, #8192 @ set r0 to 8192
        cmp r0, r2 @ < -8192?
        it lt @ less than
        movlt r0, r2 @ set r0 to -8192
        bx lr
        .end
