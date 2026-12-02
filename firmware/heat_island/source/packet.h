/*
 * packet.h - The serial packet format (README "Serial protocol"), with no
 * hardware in it, so it can also be compiled and tested on a PC.
 *
 *   0xAA | type | len lo | len hi | payload (len bytes) | checksum
 *   checksum = XOR of type, both length bytes and every payload byte
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#ifndef PACKET_H
#define PACKET_H

#include <stdint.h>
#include <stddef.h>

#define PACKET_START        0xAAu
#define PACKET_MAX_PAYLOAD  556u     /* the largest packet: 'W' = weights.bin */
#define PACKET_OVERHEAD     5u       /* start + type + 2 length + checksum */

#define PKT_WEIGHTS  'W'   /* PC -> board: weights.bin, 556 bytes */
#define PKT_SAMPLE   'S'   /* PC -> board: 5 x int16 (temp10, rh10, wind10, hour, doy), 10 bytes */
#define PKT_RESULT   'R'   /* board -> PC: int16 block10, expected10, measured10, uint8 flag: 7 bytes */

#define RESULT_NORMAL     0
#define RESULT_HOT_SPOT   1
#define RESULT_SENSOR_ERR 2

typedef struct {
    uint8_t  state;
    uint8_t  type;
    uint16_t len;
    uint16_t pos;
    uint8_t  sum;
    uint8_t  payload[PACKET_MAX_PAYLOAD];
} packet_parser_t;

/* Start (or restart) a parser: it waits for 0xAA. */
void packet_parser_reset(packet_parser_t *p);

/* Feed one received byte. Returns 1 when a whole packet with a good checksum has
 * just arrived: it is in p->type, p->len, p->payload until the next call.
 * An unknown type, a too-long length or a bad checksum drops the packet and
 * waits for the next 0xAA. */
int packet_feed(packet_parser_t *p, uint8_t byte);

/* Build a packet into out (room for len + PACKET_OVERHEAD bytes). Returns its size. */
size_t packet_encode(uint8_t type, const uint8_t *payload, uint16_t len, uint8_t *out);

/* Little-endian int16 helpers, for payloads. */
int16_t packet_get_i16(const uint8_t *p);
void    packet_put_i16(uint8_t *p, int16_t v);

#endif /* PACKET_H */
