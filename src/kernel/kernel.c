/* src/kernel/kernel.c - Paul OS kernel (Week 2, Day 8).
 *
 * This is still the Week 1 kernel: VGA code and all. Today only two
 * things change:
 *   - the file moved to src/kernel/ and is built by the new Makefile
 *   - kstrlen() is gone; we use strlen() from our own libk (src/lib)
 * Tomorrow the VGA code moves out into src/drivers/vga.c.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "string.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif
#if !defined(__i386__)
#error "Paul OS needs an ix86-elf compiler"
#endif

#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002

enum vga_color {
    VGA_COLOR_BLACK = 0, VGA_COLOR_BLUE = 1, VGA_COLOR_GREEN = 2,
    VGA_COLOR_CYAN = 3, VGA_COLOR_RED = 4, VGA_COLOR_MAGENTA = 5,
    VGA_COLOR_BROWN = 6, VGA_COLOR_LIGHT_GREY = 7, VGA_COLOR_DARK_GREY = 8,
    VGA_COLOR_LIGHT_BLUE = 9, VGA_COLOR_LIGHT_GREEN = 10,
    VGA_COLOR_LIGHT_CYAN = 11, VGA_COLOR_LIGHT_RED = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13, VGA_COLOR_LIGHT_BROWN = 14,
    VGA_COLOR_WHITE = 15,
};

static inline uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg)
{
    return fg | bg << 4;
}

static inline uint16_t vga_entry(unsigned char uc, uint8_t color)
{
    return (uint16_t)uc | (uint16_t)color << 8;
}

static const size_t VGA_WIDTH = 80;
static const size_t VGA_HEIGHT = 25;
static volatile uint16_t *const VGA_MEMORY = (volatile uint16_t *)0xB8000;

static size_t  terminal_row;
static size_t  terminal_column;
static uint8_t terminal_color;

static void terminal_initialize(void)
{
    terminal_row = 0;
    terminal_column = 0;
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    for (size_t y = 0; y < VGA_HEIGHT; y++)
        for (size_t x = 0; x < VGA_WIDTH; x++)
            VGA_MEMORY[y * VGA_WIDTH + x] = vga_entry(' ', terminal_color);
}

static void terminal_setcolor(uint8_t color)
{
    terminal_color = color;
}

static void terminal_putentryat(char c, uint8_t color, size_t x, size_t y)
{
    VGA_MEMORY[y * VGA_WIDTH + x] = vga_entry((unsigned char)c, color);
}

static void terminal_newline(void)
{
    terminal_column = 0;
    if (++terminal_row == VGA_HEIGHT)
        terminal_row = 0;            /* wrap to top; real scrolling = Day 9 */
}

static void terminal_putchar(char c)
{
    if (c == '\n') {
        terminal_newline();
        return;
    }
    terminal_putentryat(c, terminal_color, terminal_column, terminal_row);
    if (++terminal_column == VGA_WIDTH)
        terminal_newline();
}

static void terminal_write(const char *data, size_t size)
{
    for (size_t i = 0; i < size; i++)
        terminal_putchar(data[i]);
}

static void terminal_writestring(const char *data)
{
    terminal_write(data, strlen(data));          /* libk's strlen */
}

static void terminal_writehex(uint32_t value)
{
    const char *digits = "0123456789ABCDEF";
    terminal_writestring("0x");
    for (int shift = 28; shift >= 0; shift -= 4)
        terminal_putchar(digits[(value >> shift) & 0xF]);
}

void kernel_main(uint32_t magic, uint32_t mbi_addr)
{
    terminal_initialize();

    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    terminal_writestring("Hello from Paul OS!  (Week 2, Day 8: new layout)\n");

    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    terminal_writestring("Booted by GRUB. Boot magic = ");
    terminal_writehex(magic);
    if (magic == MULTIBOOT_BOOTLOADER_MAGIC) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
        terminal_writestring("  [OK]\n");
    } else {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("  [NOT MULTIBOOT!]\n");
    }

    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    terminal_writestring("Multiboot info structure at ");
    terminal_writehex(mbi_addr);

    /* Prove that libk is linked in and works. */
    char buf[16];
    memset(buf, 0, sizeof buf);
    memcpy(buf, "libk", 4);
    terminal_writestring("\nlibk: strlen(\"Paul OS\") = ");
    terminal_writehex((uint32_t)strlen("Paul OS"));
    terminal_writestring(strcmp(buf, "libk") == 0 ? "  memcpy/strcmp OK\n"
                                                  : "  memcpy/strcmp BROKEN\n");
    terminal_writestring("\nDay 8 complete. CPU halting.\n");
}
