/* src/include/mouse.h - the PS/2 mouse (Day 36).
 *
 * The mouse sends PACKETS of 3 bytes (4 with a scroll wheel):
 *
 *   byte 0   bit 7 Y overflow   bit 6 X overflow   bit 5 Y sign   bit 4 X sign
 *            bit 3 ALWAYS 1     bit 2 middle       bit 1 right    bit 0 left
 *   byte 1   X movement, low 8 bits  (9-bit two's complement with the sign)
 *   byte 2   Y movement, low 8 bits  (+ = UP, the opposite of the screen)
 *   byte 3   wheel: -8..7 (only after the "IntelliMouse" handshake)
 *
 * Bit 3 of byte 0 is how we find the start of a packet again if a byte
 * was ever lost. The decoder is plain C, tested on Linux. */
#ifndef PAULOS_MOUSE_H
#define PAULOS_MOUSE_H

#include <stdint.h>

#define MOUSE_LEFT   0x01
#define MOUSE_RIGHT  0x02
#define MOUSE_MIDDLE 0x04

struct mouse_packet {
    int     dx, dy;          /* screen direction: +dy = down        */
    int     wheel;           /* + = towards you (scroll down)        */
    uint8_t buttons;
};

struct mouse_decoder {
    uint8_t bytes[4];
    int     count;
    int     size;            /* 3, or 4 with a wheel                 */
    unsigned dropped;        /* bytes thrown away to re-synchronise  */
};

void mouse_decoder_init(struct mouse_decoder *d, int packet_size);
/* Feed one byte; returns 1 (and fills *p) when a packet is complete. */
int  mouse_decode(struct mouse_decoder *d, uint8_t byte, struct mouse_packet *p);

/* ---- the driver ---------------------------------------------------- */
struct mouse_event {
    int     x, y;            /* position after this event (clamped)  */
    int     dx, dy, wheel;
    uint8_t buttons;         /* held now                              */
    uint8_t pressed;         /* went down in this event               */
    uint8_t released;        /* went up in this event                 */
};

int  mouse_init(void);                        /* 0 = a mouse answered   */
int  mouse_present(void);
int  mouse_has_wheel(void);
void mouse_set_bounds(int width, int height); /* and centre the pointer */
int  mouse_poll(struct mouse_event *ev);      /* 1 = got one (no wait)  */
void mouse_flush(void);
void mouse_position(int *x, int *y, uint8_t *buttons);
uint32_t mouse_packet_count(void);

#endif
