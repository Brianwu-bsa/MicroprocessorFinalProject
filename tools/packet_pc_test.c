/*
 * packet_pc_test.c - Runs the board's packet parser (packet.c) on a PC.
 * Used by tools/test_protocol.py; you don't need to run it by hand.
 *
 *   packet_pc_test <file>   feeds every byte of <file> to the parser and prints
 *                           one line per accepted packet: TYPE LEN FIRST_I16 LAST_I16
 *   then prints the bytes of one encoded 'R' packet as: R_HEX <hex>
 *
 * GenAI declaration: this file was written with Claude (Anthropic).
 */
#include <stdio.h>
#include "packet.h"

int main(int argc, char **argv)
{
    static packet_parser_t parser;
    FILE *f;
    int c;

    if (argc != 2 || (f = fopen(argv[1], "rb")) == NULL) {
        fprintf(stderr, "usage: packet_pc_test <stream file>\n");
        return 2;
    }
    packet_parser_reset(&parser);
    while ((c = fgetc(f)) != EOF) {
        if (packet_feed(&parser, (uint8_t)c)) {
            int first = parser.len >= 2 ? packet_get_i16(&parser.payload[0]) : 0;
            int last  = parser.len >= 2 ? packet_get_i16(&parser.payload[parser.len - 2]) : 0;
            printf("%c %u %d %d\n", parser.type, parser.len, first, last);
        }
    }
    fclose(f);

    uint8_t payload[7], out[16];
    packet_put_i16(&payload[0], 234);
    packet_put_i16(&payload[2], -12);
    packet_put_i16(&payload[4], 30);
    payload[6] = RESULT_HOT_SPOT;
    size_t n = packet_encode(PKT_RESULT, payload, 7, out);
    printf("R_HEX ");
    for (size_t i = 0; i < n; i++)
        printf("%02x", out[i]);
    printf("\n");
    return 0;
}
