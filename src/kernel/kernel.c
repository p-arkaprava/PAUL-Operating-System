/* src/kernel/kernel.c - Paul OS kernel (Week 2, Day 9).
 * The VGA code now lives in src/drivers/vga.c. kernel.c only USES it. */
#include <stdint.h>
#include "string.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002

/* No printf until tomorrow, so a tiny decimal printer for today's demo. */
static void print_dec(unsigned v)
{
    char digits[10];
    int n = 0;
    do {
        digits[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n--)
        vga_putc(digits[n]);
}

void kernel_main(uint32_t magic, uint32_t mbi_addr)
{
    (void)mbi_addr;
    vga_init();

    /* 1. Scrolling: 40 lines on a 25-line screen. Lines 1-15 scroll off
     *    the top; with Week 1's driver they would have overwritten row 0. */
    for (unsigned i = 1; i <= 40; i++) {
        vga_set_color(i % 2 ? VGA_COLOR_LIGHT_GREY : VGA_COLOR_DARK_GREY,
                      VGA_COLOR_BLACK);
        vga_write("scroll test line ");
        print_dec(i);
        vga_putc('\n');
    }

    /* 2. Control characters */
    vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLACK);
    vga_write("tabs:\tcol8\tcol16\tcol24\n");
    vga_write("backspace: Paul OX\bS\n");          /* shows "Paul OS"  */
    vga_write("carriage return: wrong\rcarriage return: right\n");

    /* 3. All 16 colours as backgrounds */
    for (uint8_t c = 0; c < 16; c++) {
        vga_set_color(c < 8 ? VGA_COLOR_WHITE : VGA_COLOR_BLACK, c);
        vga_write("  ");
        print_dec(c);
        vga_write(c < 10 ? "  " : " ");
    }
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_putc('\n');

    vga_set_color(magic == MULTIBOOT_BOOTLOADER_MAGIC ? VGA_COLOR_LIGHT_GREEN
                                                      : VGA_COLOR_LIGHT_RED,
                  VGA_COLOR_BLACK);
    vga_write("Day 9 complete: scrolling + hardware cursor. CPU halting.\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_write("The cursor should blink right here -> ");
}
