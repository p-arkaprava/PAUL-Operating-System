/* tests/host/test_mouse.c - the PS/2 packet decoder (Day 36). */
#include <stdio.h>
#include "mouse.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static int feed(struct mouse_decoder *d, const uint8_t *b, int n, struct mouse_packet *p)
{
    int got = 0;
    for (int i = 0; i < n; i++)
        got += mouse_decode(d, b[i], p);
    return got;
}

int main(void)
{
    struct mouse_decoder d;
    struct mouse_packet p;
    mouse_decoder_init(&d, 3);

    /* right 5, up 3 (mouse +3 -> screen -3), no buttons */
    const uint8_t a[] = { 0x08, 5, 3 };
    CHECK(feed(&d, a, 3, &p) == 1 && p.dx == 5 && p.dy == -3 && p.buttons == 0);

    /* left 1, down 2: negative values use the sign bits */
    const uint8_t b[] = { 0x08 | 0x10 | 0x20, 0xFF, 0xFE };
    CHECK(feed(&d, b, 3, &p) == 1 && p.dx == -1 && p.dy == 2);

    /* -256 is the smallest 9-bit value */
    const uint8_t c[] = { 0x08 | 0x10, 0x00, 0x00 };
    CHECK(feed(&d, c, 3, &p) == 1 && p.dx == -256 && p.dy == 0);

    /* buttons */
    const uint8_t e[] = { 0x08 | MOUSE_LEFT | MOUSE_MIDDLE, 0, 0 };
    CHECK(feed(&d, e, 3, &p) == 1 && p.buttons == (MOUSE_LEFT | MOUSE_MIDDLE));

    /* overflow: movement thrown away, buttons kept */
    const uint8_t o[] = { 0x08 | 0x40 | MOUSE_RIGHT, 200, 10 };
    CHECK(feed(&d, o, 3, &p) == 1 && p.dx == 0 && p.dy == 0 && p.buttons == MOUSE_RIGHT);

    /* a partial packet is not a packet */
    CHECK(mouse_decode(&d, 0x08, &p) == 0 && mouse_decode(&d, 1, &p) == 0);
    CHECK(mouse_decode(&d, 1, &p) == 1 && p.dx == 1 && p.dy == -1);

    /* resynchronise: junk without bit 3 is skipped */
    mouse_decoder_init(&d, 3);
    const uint8_t junk[] = { 0x00, 0x05, 0x08, 7, 0 };
    CHECK(feed(&d, junk, 5, &p) == 1 && p.dx == 7 && d.dropped == 2);

    /* wheel mice: 4-byte packets, wheel is 4-bit signed */
    mouse_decoder_init(&d, 4);
    const uint8_t w1[] = { 0x08, 0, 0, 0x01 };
    CHECK(feed(&d, w1, 4, &p) == 1 && p.wheel == 1);
    const uint8_t w2[] = { 0x08, 0, 0, 0x0F };
    CHECK(feed(&d, w2, 4, &p) == 1 && p.wheel == -1);
    const uint8_t w3[] = { 0x08, 2, 0 };
    CHECK(feed(&d, w3, 3, &p) == 0);           /* needs the 4th byte */
    CHECK(mouse_decode(&d, 0x08, &p) == 1 && p.dx == 2 && p.wheel == -8);
    CHECK(d.size == 4);
    mouse_decoder_init(&d, 7);
    CHECK(d.size == 3);

    printf("mouse: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
