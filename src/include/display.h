/* src/include/display.h - switching between text and graphics (Day 34).
 *
 * Graphics use the "Bochs Graphics Adapter" (BGA): the virtual VGA card
 * in QEMU, Bochs and VirtualBox (PCI id 1234:1111). Two I/O ports set any
 * resolution, and its LINEAR FRAMEBUFFER - one big array of pixels,
 * 4 bytes each (blue, green, red, unused) - appears at the physical
 * address in the card's PCI BAR0. Real PCs need VBE (a BIOS call) or a
 * GPU driver instead; this is the simplest correct way in an emulator. */
#ifndef PAULOS_DISPLAY_H
#define PAULOS_DISPLAY_H

#include <stdint.h>

struct framebuffer {
    uint32_t *pixels;            /* pixel (x, y) is pixels[y * pitch + x] */
    uint32_t  width, height;
    uint32_t  pitch;             /* pixels per row (may exceed width)    */
    uint32_t  phys;              /* physical address (for the curious)   */
};

#define FONT_W 8
#define FONT_H 16

int  display_init(void);         /* find the card, keep the text font; 0 = ok */
int  display_available(void);
int  display_graphics(uint32_t width, uint32_t height, struct framebuffer *fb);
void display_text(void);         /* back to 80x25 text, exactly as before    */
int  display_is_graphics(void);
const uint8_t *display_font(void);   /* 256 chars x 16 rows, 1 bit per pixel */
uint16_t display_bga_version(void);
int display_font_intact(void);   /* self-test: plane 2 == the saved font    */

#endif
