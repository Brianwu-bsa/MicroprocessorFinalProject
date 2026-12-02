/*
 * serial.h - Packets over UART0 (the OpenSDA USB serial port, 115200 baud).
 *
 * The UART0 receive interrupt puts every byte into a ring buffer. serial_poll(),
 * called from the main loop, runs the packet parser on those bytes and fills
 * the shared buffers (shared.h):
 *   'S' packet -> pearson[], pearson_ready = 1
 *   'W' packet -> nn_weights[] (only if its header is [3,7,16,8,1])
 *
 * PRINTF uses the same UART for text. That's fine: tools/pc_sender.py shows
 * text and decodes packets from the same stream.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef SERIAL_H
#define SERIAL_H

#include <stdint.h>

void serial_init(void);    /* call after BOARD_InitDebugConsole(): turns on the RX interrupt */
void serial_poll(void);    /* call often from the main loop */
void serial_send(uint8_t type, const uint8_t *payload, uint16_t len);

/* Counters, for debugging. */
extern volatile uint32_t serial_rx_dropped;   /* bytes lost: ring buffer full or UART overrun */
extern uint32_t serial_packets_ok;            /* packets accepted */
extern uint32_t serial_packets_bad;           /* right checksum but wrong length/header */

#endif /* SERIAL_H */
