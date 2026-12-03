/* src/lib/mousepkt.c - decode PS/2 mouse packets (Day 36). See mouse.h. */
#include "mouse.h"

void mouse_decoder_init(struct mouse_decoder *d, int size)
{
    d->count = 0;
    d->size = size == 4 ? 4 : 3;
    d->dropped = 0;
}

int mouse_decode(struct mouse_decoder *d, uint8_t byte, struct mouse_packet *p)
{
    if (d->count == 0 && !(byte & 0x08)) {     /* not a first byte: resync */
        d->dropped++;
        return 0;
    }
    d->bytes[d->count++] = byte;
    if (d->count < d->size)
        return 0;
    d->count = 0;

    uint8_t flags = d->bytes[0];
    /* 9-bit values: the sign bit lives in byte 0. Sign-extend by hand. */
    int dx = d->bytes[1] - ((flags & 0x10) ? 256 : 0);
    int dy = d->bytes[2] - ((flags & 0x20) ? 256 : 0);
    if (flags & 0xC0)                          /* overflowed: unreliable  */
        dx = dy = 0;
    p->dx = dx;
    p->dy = -dy;                               /* mice count up as +      */
    p->buttons = flags & 0x07;
    p->wheel = 0;
    if (d->size == 4) {
        int w = d->bytes[3] & 0x0F;            /* 4-bit two's complement  */
        p->wheel = w >= 8 ? w - 16 : w;
    }
    return 1;
}
