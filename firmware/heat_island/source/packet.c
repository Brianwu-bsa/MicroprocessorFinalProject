/*
 * packet.c - Packet parser (a state machine fed one byte at a time) and encoder.
 * No hardware here: tools/packet_pc_test.c runs this same file on a PC.
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include "packet.h"

enum { WAIT_START, GET_TYPE, GET_LEN_LO, GET_LEN_HI, GET_PAYLOAD, GET_CHECKSUM };

void packet_parser_reset(packet_parser_t *p)
{
    p->state = WAIT_START;
}

int packet_feed(packet_parser_t *p, uint8_t b)
{
    switch (p->state) {
    case WAIT_START:
        if (b == PACKET_START)
            p->state = GET_TYPE;
        return 0;

    case GET_TYPE:
        if (b == PACKET_START)                     /* stray 0xAA: this one may be the real start */
            return 0;
        if (b != PKT_WEIGHTS && b != PKT_SAMPLE && b != PKT_RESULT) {
            p->state = WAIT_START;                 /* not a packet: look for the next 0xAA */
            return 0;
        }
        p->type  = b;
        p->sum   = b;
        p->state = GET_LEN_LO;
        return 0;

    case GET_LEN_LO:
        p->len   = b;
        p->sum  ^= b;
        p->state = GET_LEN_HI;
        return 0;

    case GET_LEN_HI:
        p->len  |= (uint16_t)(b << 8);
        p->sum  ^= b;
        p->pos   = 0;
        if (p->len > PACKET_MAX_PAYLOAD)
            p->state = WAIT_START;                 /* impossible length: drop */
        else
            p->state = (p->len == 0) ? GET_CHECKSUM : GET_PAYLOAD;
        return 0;

    case GET_PAYLOAD:
        p->payload[p->pos++] = b;
        p->sum ^= b;
        if (p->pos == p->len)
            p->state = GET_CHECKSUM;
        return 0;

    case GET_CHECKSUM:
        if (b == p->sum) {
            p->state = WAIT_START;
            return 1;
        }
        p->state = (b == PACKET_START) ? GET_TYPE : WAIT_START;   /* bad checksum: drop */
        return 0;
    }
    p->state = WAIT_START;
    return 0;
}

size_t packet_encode(uint8_t type, const uint8_t *payload, uint16_t len, uint8_t *out)
{
    uint8_t sum = type ^ (uint8_t)len ^ (uint8_t)(len >> 8);
    out[0] = PACKET_START;
    out[1] = type;
    out[2] = (uint8_t)len;
    out[3] = (uint8_t)(len >> 8);
    for (uint16_t i = 0; i < len; i++) {
        out[4 + i] = payload[i];
        sum ^= payload[i];
    }
    out[4 + len] = sum;
    return (size_t)len + PACKET_OVERHEAD;
}

int16_t packet_get_i16(const uint8_t *p)
{
    return (int16_t)(p[0] | (p[1] << 8));
}

void packet_put_i16(uint8_t *p, int16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)((uint16_t)v >> 8);
}
