/*
 * serial.c - UART0 receive interrupt, ring buffer, and packet dispatch.
 *
 * The debug console (PRINTF) already set UART0 up at 115200 baud in blocking
 * mode, so it doesn't use the UART0 interrupt. This file adds the receive
 * interrupt on top of that.
 *
 * Ring buffer: the interrupt only writes rx_head, the main loop only writes
 * rx_tail, so no locking is needed. 2048 bytes holds about 180 ms of data at
 * 115200 baud, enough to cover the 80 ms the DHT20 read blocks the main loop.
 *
 * References: NXP SDK fsl_uart API (UART_GetStatusFlags, overrun handling as in
 * UART_TransferHandleIRQ); K64 Reference Manual, UART chapter (RCFIFO).
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "fsl_common.h"
#include "fsl_uart.h"

#include "serial.h"
#include "packet.h"
#include "shared.h"

#define SERIAL_UART   UART0
#define SERIAL_IRQ    UART0_RX_TX_IRQn
#define RX_BUF_SIZE   2048u                 /* power of 2, so "& (size - 1)" wraps */

static volatile uint8_t  rx_buf[RX_BUF_SIZE];
static volatile uint16_t rx_head;          /* next free slot (interrupt writes)   */
static volatile uint16_t rx_tail;          /* next byte to read (main loop writes) */
static packet_parser_t   parser;

volatile uint32_t serial_rx_dropped;
uint32_t serial_packets_ok;
uint32_t serial_packets_bad;

static void rx_push(uint8_t b)
{
    uint16_t next = (uint16_t)((rx_head + 1u) & (RX_BUF_SIZE - 1u));
    if (next == rx_tail) {                 /* full: drop the byte */
        serial_rx_dropped++;
        return;
    }
    rx_buf[rx_head] = b;
    rx_head = next;
}

/* Replaces the empty weak handler in startup_mk64f12.c. */
void UART0_RX_TX_IRQHandler(void)
{
    uint32_t flags = UART_GetStatusFlags(SERIAL_UART);   /* reads S1: first half of clearing RDRF */

    if (flags & (uint32_t)kUART_RxOverrunFlag) {
        /* A byte was lost before we got here. Clearing also flushes the FIFO. */
        UART_ClearStatusFlags(SERIAL_UART, (uint32_t)kUART_RxOverrunFlag);
        serial_rx_dropped++;
    } else if (flags & (uint32_t)kUART_RxDataRegFullFlag) {
        while (SERIAL_UART->RCFIFO != 0u)                 /* empty the 8-byte hardware FIFO */
            rx_push(SERIAL_UART->D);                     /* reading D: second half */
    }
    SDK_ISR_EXIT_BARRIER;
}

void serial_init(void)
{
    packet_parser_reset(&parser);
    rx_head = rx_tail = 0;
    UART_EnableInterrupts(SERIAL_UART, (uint32_t)kUART_RxDataRegFullInterruptEnable);
    EnableIRQ(SERIAL_IRQ);
}

/* A complete packet with a good checksum: check it and fill the shared buffers. */
static void handle_packet(const packet_parser_t *p)
{
    if (p->type == PKT_SAMPLE && p->len == 10) {
        for (int i = 0; i < 5; i++)
            pearson[i] = packet_get_i16(&p->payload[i * 2]);
        pearson_ready = 1;
        serial_packets_ok++;
    } else if (p->type == PKT_WEIGHTS && p->len == NN_WEIGHTS_WORDS * 2) {
        static const int16_t header[5] = {3, 7, 16, 8, 1};
        for (int i = 0; i < 5; i++) {
            if (packet_get_i16(&p->payload[i * 2]) != header[i]) {
                serial_packets_bad++;              /* wrong network shape: keep the old weights */
                return;
            }
        }
        for (int i = 0; i < NN_WEIGHTS_WORDS; i++)
            nn_weights[i] = packet_get_i16(&p->payload[i * 2]);
        serial_packets_ok++;
    } else {
        serial_packets_bad++;                      /* unknown type or wrong length */
    }
}

void serial_poll(void)
{
    while (rx_tail != rx_head) {
        uint8_t b = rx_buf[rx_tail];
        rx_tail = (uint16_t)((rx_tail + 1u) & (RX_BUF_SIZE - 1u));
        if (packet_feed(&parser, b))
            handle_packet(&parser);
    }
}

void serial_send(uint8_t type, const uint8_t *payload, uint16_t len)
{
    uint8_t buf[32];                               /* only 'R' (7 bytes) is ever sent */
    if (len + PACKET_OVERHEAD > sizeof buf)
        return;
    size_t n = packet_encode(type, payload, len, buf);
    UART_WriteBlocking(SERIAL_UART, buf, n);
}
