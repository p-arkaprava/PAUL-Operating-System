/* src/include/vga.h - VGA text-mode console (80x25, memory at 0xB8000). */
#ifndef PAULOS_VGA_H
#define PAULOS_VGA_H

#include <stddef.h>
#include <stdint.h>

#define VGA_WIDTH  80
#define VGA_HEIGHT 25

enum vga_color {
    VGA_COLOR_BLACK = 0,
    VGA_COLOR_BLUE = 1,
    VGA_COLOR_GREEN = 2,
    VGA_COLOR_CYAN = 3,
    VGA_COLOR_RED = 4,
    VGA_COLOR_MAGENTA = 5,
    VGA_COLOR_BROWN = 6,
    VGA_COLOR_LIGHT_GREY = 7,
    VGA_COLOR_DARK_GREY = 8,
    VGA_COLOR_LIGHT_BLUE = 9,
    VGA_COLOR_LIGHT_GREEN = 10,
    VGA_COLOR_LIGHT_CYAN = 11,
    VGA_COLOR_LIGHT_RED = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_YELLOW = 14,          /* "light brown" on real VGA */
    VGA_COLOR_WHITE = 15,
};

void     vga_init(void);                       /* clear screen, show cursor   */
void     vga_clear(void);
void     vga_set_color(uint8_t fg, uint8_t bg);
uint8_t  vga_get_color(void);                  /* packed attribute byte       */
void     vga_set_attr(uint8_t attr);           /* restore a packed attribute  */
void     vga_putc(char c);                     /* handles \n \r \t \b         */
void     vga_write(const char *s);
void     vga_set_cursor(size_t col, size_t row);
void     vga_get_cursor(size_t *col, size_t *row);
uint16_t vga_read_cell(size_t col, size_t row);/* char | attr<<8 (for tests)  */

/* Status line (Day 18): row 0 stops scrolling; write it with vga_*_at. */
void     vga_reserve_status_line(void);
void     vga_put_at(size_t col, size_t row, char c, uint8_t attr);
void     vga_write_at(size_t col, size_t row, const char *s, uint8_t attr);

static inline uint8_t vga_attr(uint8_t fg, uint8_t bg)
{
    return (uint8_t)(fg | bg << 4);
}

#endif
