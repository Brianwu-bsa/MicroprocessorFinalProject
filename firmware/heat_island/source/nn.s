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
@ (TEST_MODE 2) and runs in about 2,700 cycles per call (TEST_MODE 3).
@
@ References: README "Fixed-point format (Q4.11)"; SEH500 Labs 3-6; ARM AAPCS
@ (Procedure Call Standard for the Arm Architecture); ARMv7-M Architecture
@ Reference Manual (ssat, usat, mla, ldrsh).
@ GenAI declaration: the file layout, header and section comments were generated
@ by Claude (Anthropic), which also tidied the comments at the end. All
@ instructions are written by Brian (the neuron code is his step-2 code, moved
@ into dense_layer). The step-2 version is kept in
@ firmware/milestones/nn_step2_one_neuron.s.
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
        push {r4-r11, lr} @ save the caller's r4-r11 and the return address

@ ---- Unpack r3 and find the biases -------------------------------------------
        and r11, r3, #0xFF @ keep the low 8 bits: r11 = n_in
        lsr r3, r3, #8 @ shift n_out down into the low 8 bits
        and r10, r3, #0xFF @ r10 = n_out
        lsr r3, r3, #8 @ shift the ReLU bit down to bit 0
        and r12, r3, #0x01 @ r12 = ReLU flag (1 = on)

        mov r4, r1 @ r4 = W pointer

        mul r5, r11, r10 @ r5 = n_in * n_out (number of weights)
        lsl r5, #1 @ * 2 bytes per weight
        add r5, r5, r4 @ r5 = W + n_in * n_out * 2 = first bias

neuron_loop:
        mov r3, r0 @ back to the first input: every neuron reads all inputs

@ ---- acc = bias, moved to Q8.22 ----------------------------------------------
        ldrsh r6, [r5], #2 @ acc = b[o], then move to the next bias
        lsl r6, r6, #11 @ * 2048: Q4.11 -> Q8.22, the same scale as the products

@ ---- acc += in[i] * W[o][i], n_in times --------------------------------------
        mov r7, r11 @ input counter = n_in
input_loop:
        ldrsh r8, [r3], #2 @ r8 = in[i], then move to in[i+1]
        ldrsh r9, [r4], #2 @ r9 = W[o][i], then move to W[o][i+1]
        mla r6, r8, r9, r6 @ acc = in[i] * W[o][i] + acc
        subs r7, r7, #1 @ counter - 1, and set the flags
        bne input_loop @ not zero yet: next input

@ ---- Back to Q4.11, saturate (and ReLU), store -------------------------------
        asr r6, r6, #11 @ arithmetic shift keeps the sign: Q8.22 -> Q4.11

        cmp r12, #1 @ ReLU on?
        beq ReLU @ yes: use the ReLU clamp
        ssat r6, #16, r6 @ no: clamp to the int16 range, -32768 .. 32767
        b ReLU_done @ skip the ReLU clamp

ReLU:
        usat r6, #15, r6 @ clamp to 0 .. 32767: saturates and applies ReLU in one step
ReLU_done:
        strh r6, [r2], #2 @ out[o] = acc, then move to out[o+1]

        subs r10, #1 @ neuron counter - 1, and set the flags
        bgt neuron_loop @ neurons left: next neuron

        pop {r4-r11, pc} @ restore r4-r11 and return
        .size dense_layer, . - dense_layer


@ =============================================================================
@ nn_predict: the function C calls.
@
@ Registers kept across the bl calls (dense_layer and clamp may change r0-r3):
@   r4 = weights      r5 = pearson      r6 = scratch
@ =============================================================================
        .global nn_predict
        .type nn_predict, %function

nn_predict:
        push {r4-r6, lr} @ save r4-r6 for the caller; bl overwrites lr, so save it too

        mov r4, r0 @ r4 = weights
        mov r5, r1 @ r5 = pearson
        mov r6, r2 @ r6 = scratch

@ ---- Input scaling: x[0..2] = clamp(((raw10 - M10) * K) >> 16) --------------
@ One unrolled block per input. M10 and K come from model/scaling.json.

        @ x[0]: temperature
        ldrsh r0, [r5] @ r0 = pearson[0] (temp10)
        sub r0, r0, #92 @ raw10 - M10
        ldr r3, =1199877 @ r3 = K (too big for a mov immediate, so ldr =)
        mul r0, r0, r3 @ (raw10 - M10) * K
        asr r0, r0, #16 @ >> 16
        bl clamp @ keep it within -8192 .. 8192
        strh r0, [r6] @ scratch[0] = x[0]

        @ x[1]: relative humidity
        ldrsh r0, [r5, #2] @ r0 = pearson[1] (rh10)
        sub r0, r0, #683 @ raw10 - M10
        ldr r3, =792886 @ r3 = K
        mul r0, r0, r3 @ (raw10 - M10) * K
        asr r0, r0, #16 @ >> 16
        bl clamp @ keep it within -8192 .. 8192
        strh r0, [r6, #2] @ scratch[1] = x[1]

        @ x[2]: wind speed
        ldrsh r0, [r5, #4] @ r0 = pearson[2] (wind10)
        sub r0, r0, #165 @ raw10 - M10
        ldr r3, =1451545 @ r3 = K
        mul r0, r0, r3 @ (raw10 - M10) * K
        asr r0, r0, #16 @ >> 16
        bl clamp @ keep it within -8192 .. 8192
        strh r0, [r6, #4] @ scratch[2] = x[2]

@ ---- Time features: x[3..6] from the {sin, cos} lookup tables ---------------
@ Each table row is 4 bytes (sin then cos), so row n starts at table + n * 4.

        @ x[3], x[4]: hour of day (row = hour)
        ldrsh r0, [r5, #6] @ r0 = pearson[3] (hour, 0..23)
        lsl r0, r0, #2 @ row offset = hour * 4
        ldr r1, =nn_hour_tab @ r1 = start of the hour table

        add r3, r0, r1 @ r3 = address of this row's sin
        ldrsh r3, [r3] @ r3 = sin
        strh r3, [r6, #6] @ scratch[3] = x[3]

        add r3, r0, r1 @ r3 = address of this row again
        add r3, r3, #2 @ + 2 bytes: this row's cos
        ldrsh r3, [r3] @ r3 = cos
        strh r3, [r6, #8] @ scratch[4] = x[4]

        @ x[5], x[6]: day of year (row = doy - 1)
        ldrsh r0, [r5, #8] @ r0 = pearson[4] (doy, 1..366)
        sub r0, r0, #1 @ 1..366 -> row 0..365
        lsl r0, r0, #2 @ row offset = row * 4
        ldr r1, =nn_doy_tab @ r1 = start of the day-of-year table

        add r3, r0, r1 @ r3 = address of this row's sin
        ldrsh r3, [r3] @ r3 = sin
        strh r3, [r6, #10] @ scratch[5] = x[5]

        add r3, r0, r1 @ r3 = address of this row again
        add r3, r3, #2 @ + 2 bytes: this row's cos
        ldrsh r3, [r3] @ r3 = cos
        strh r3, [r6, #12] @ scratch[6] = x[6]

@ ---- The three layers -------------------------------------------------------
@ Byte offsets: header 5 words = 10, x 7 words = 14, h1 16 words = 32.

        @ Layer 1: 7 -> 16, ReLU
        mov r0, r6 @ in  = scratch (x)
        add r1, r4, #10 @ W1  = weights + 10 (skip the 5-word header)
        add r2, r6, #14 @ out = scratch + 14 (h1, right after x)
        ldr r3, =0x00011007 @ n_in = 7, n_out = 16, ReLU on
        bl dense_layer

        @ Layer 2: 16 -> 8, ReLU
        add r0, r6, #14 @ in  = h1
        add r1, r4, #266 @ W2  = weights + 2 * (5 header + 7 * 16 W1 + 16 b1)
        add r2, r6, #46 @ out = scratch + 46 (h2, right after h1: 14 + 32)
        ldr r3, =0x00010810 @ n_in = 16, n_out = 8, ReLU on
        bl dense_layer

        @ Layer 3: 8 -> 1, no ReLU
        add r0, r6, #46 @ in  = h2
        add r1, r4, #538 @ W3  = W2 + 2 * (16 * 8 W2 + 8 b2) = 266 + 272
        add r2, r6, #62 @ out = scratch + 62 (y, right after h2: 46 + 16)
        ldr r3, =0x00000108 @ n_in = 8, n_out = 1, ReLU off
        bl dense_layer

@ ---- Output scaling: gap10 = ((y * KO) >> 16) + MO10 ------------------------
        ldrsh r0, [r6, #62] @ r0 = y
        mov r1, #371 @ r1 = KO
        mul r0, r0, r1 @ y * KO
        asr r0, r0, #16 @ (y * KO) >> 16
        add r0, r0, #6 @ + MO10 = gap10, already in r0 for the return

        pop {r4-r6, pc} @ restore r4-r6 and return
        .size nn_predict, . - nn_predict


@ =============================================================================
@ clamp: r0 = r0 limited to -8192 .. 8192 (the range of a scaled input).
@ Changes r2. Only nn_predict calls it, and nn_predict has no data in r2 then.
@ =============================================================================
clamp:
        ldr r2, =-8192 @ r2 = -8192 (cmp can't take this as an immediate)
        cmp r0, #8192 @ above 8192?
        it gt
        movgt r0, #8192 @ yes: r0 = 8192
        cmp r0, r2 @ below -8192?
        it lt
        movlt r0, r2 @ yes: r0 = -8192
        bx lr
        .end
