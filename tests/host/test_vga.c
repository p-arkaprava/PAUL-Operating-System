/* tests/host/test_vga.c - run the VGA driver against a fake screen.
 *
 * Compiled with -DPAULOS_HOST_TEST, src/drivers/vga.c writes into
 * host_vga_buffer instead of 0xB8000, and calls our fake outb/inb below
 * instead of real port I/O. We play the role of the CRT controller. */
#include <stdio.h>
#include <stdint.h>
#include "vga.h"

uint16_t host_vga_buffer[VGA_WIDTH * VGA_HEIGHT];

/* ---- a tiny fake CRT controller ---------------------------------- */
static uint8_t crtc_index;
static uint8_t crtc_regs[256];

void outb(uint16_t port, uint8_t val)
{
    if (port == 0x3D4) crtc_index = val;
    else if (port == 0x3D5) crtc_regs[crtc_index] = val;
}

uint8_t inb(uint16_t port)
{
    return port == 0x3D5 ? crtc_regs[crtc_index] : 0;
}

static unsigned hw_cursor(void)
{
    return (unsigned)crtc_regs[0x0E] << 8 | crtc_regs[0x0F];
}

static char ch(int col, int row)
{
    return (char)(vga_read_cell(col, row) & 0xFF);
}

/* ---- tests ---------------------------------------------------------- */
static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

int main(void)
{
    size_t col, row;

    vga_init();
    CHECK(ch(0, 0) == ' ' && hw_cursor() == 0);
    CHECK((crtc_regs[0x0A] & 0x1F) == 14 && (crtc_regs[0x0B] & 0x1F) == 15);

    /* plain text + attribute byte */
    vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLUE);
    vga_write("Hi");
    CHECK(vga_read_cell(0, 0) == (uint16_t)('H' | (0x1E << 8)));
    CHECK(hw_cursor() == 2);

    /* \n and \r */
    vga_write("\nab\rX");
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 1 && ch(0, 1) == 'X' && ch(1, 1) == 'b');
    CHECK(hw_cursor() == 1 * VGA_WIDTH + 1);

    /* \t goes to the next multiple of 8 */
    vga_clear();
    vga_write("abc\tX");
    CHECK(ch(8, 0) == 'X');
    vga_write("\t");
    vga_get_cursor(&col, &row);
    CHECK(col == 16);

    /* \b erases and can step back into the previous line */
    vga_clear();
    vga_write("abc\b");
    CHECK(ch(2, 0) == ' ');
    vga_get_cursor(&col, &row);
    CHECK(col == 2);
    vga_write("\nX\b\b");
    vga_get_cursor(&col, &row);
    CHECK(row == 0 && col == VGA_WIDTH - 1);

    /* line wrap at column 80 */
    vga_clear();
    for (int i = 0; i < VGA_WIDTH; i++)
        vga_putc('=');
    vga_get_cursor(&col, &row);
    CHECK(row == 1 && col == 0);

    /* scrolling: write 30 numbered lines; the last 25 must be visible */
    vga_clear();
    for (int i = 0; i < 30; i++) {
        vga_putc((char)('A' + i % 26));
        vga_putc('\n');
    }
    /* after 30 lines + newline, line 'F'(5) is at row 0, row 24 is blank */
    CHECK(ch(0, 0) == 'A' + 6);
    CHECK(ch(0, 23) == 'A' + (29 % 26));
    CHECK(ch(0, 24) == ' ');
    vga_get_cursor(&col, &row);
    CHECK(row == VGA_HEIGHT - 1 && col == 0);
    CHECK(hw_cursor() == (VGA_HEIGHT - 1) * VGA_WIDTH);

    /* vga_set_cursor ignores out-of-range positions */
    vga_set_cursor(10, 5);
    vga_set_cursor(80, 5);
    vga_get_cursor(&col, &row);
    CHECK(col == 10 && row == 5);

    printf("vga: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
