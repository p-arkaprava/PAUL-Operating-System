/* src/drivers/vga.c - VGA text-mode driver, version 2.
 *
 * New in Week 2 (compared with the code in Week 1's kernel.c):
 *   - real SCROLLING instead of wrapping back to row 0
 *   - the blinking HARDWARE CURSOR follows the text (CRTC registers)
 *   - control characters: \n newline, \r carriage return,
 *     \t tab (to the next multiple of 8), \b backspace
 * New in Week 3 (Day 18):
 *   - an optional STATUS LINE: row 0 is excluded from scrolling and
 *     written directly (from the timer interrupt) without moving the
 *     text cursor
 *
 * Screen memory: 80x25 cells of 16 bits each, starting at physical 0xB8000.
 *     bits 0-7   : character (code page 437)
 *     bits 8-11  : foreground colour
 *     bits 12-15 : background colour (bit 15 = blink on some setups)
 */
#include "vga.h"
#include "io.h"

#ifdef PAULOS_HOST_TEST
extern uint16_t host_vga_buffer[VGA_WIDTH * VGA_HEIGHT];
#define VGA_MEMORY ((volatile uint16_t *)host_vga_buffer)
#else
#define VGA_MEMORY ((volatile uint16_t *)0xB8000)
#endif

/* The CRT controller is programmed through an INDEX/DATA port pair:
 * write a register number to 0x3D4, then read/write its value at 0x3D5. */
#define CRTC_INDEX        0x3D4
#define CRTC_DATA         0x3D5
#define CRTC_CURSOR_START 0x0A    /* bits 0-4: first scanline, bit 5: disable */
#define CRTC_CURSOR_END   0x0B    /* bits 0-4: last scanline                  */
#define CRTC_CURSOR_HIGH  0x0E    /* cursor position, high byte               */
#define CRTC_CURSOR_LOW   0x0F    /* cursor position, low byte                */

static size_t  cur_row;
static size_t  cur_col;
static uint8_t cur_attr;
static size_t  top_row;          /* first row that scrolls: 0, or 1 with a status line */

static inline uint8_t make_attr(uint8_t fg, uint8_t bg)
{
    return (uint8_t)(fg | bg << 4);
}

static inline uint16_t make_cell(unsigned char c, uint8_t attr)
{
    return (uint16_t)c | (uint16_t)attr << 8;
}

/* ---- hardware cursor ---------------------------------------------- */
static void cursor_enable(uint8_t start_line, uint8_t end_line)
{
    /* Keep the reserved upper bits of each register, change only ours. */
    outb(CRTC_INDEX, CRTC_CURSOR_START);
    outb(CRTC_DATA, (inb(CRTC_DATA) & 0xC0) | start_line);
    outb(CRTC_INDEX, CRTC_CURSOR_END);
    outb(CRTC_DATA, (inb(CRTC_DATA) & 0xE0) | end_line);
}

static void cursor_update(void)
{
    /* The CRTC wants a linear cell index, not (x, y). */
    uint16_t pos = (uint16_t)(cur_row * VGA_WIDTH + cur_col);
    outb(CRTC_INDEX, CRTC_CURSOR_LOW);
    outb(CRTC_DATA, (uint8_t)(pos & 0xFF));
    outb(CRTC_INDEX, CRTC_CURSOR_HIGH);
    outb(CRTC_DATA, (uint8_t)(pos >> 8));
}

/* ---- scrolling ---------------------------------------------------- */
static void scroll_up(void)
{
    /* Move rows 1..24 up to rows 0..23. A plain loop (not memmove)
     * because VGA_MEMORY is volatile: every access must really happen,
     * and memmove's prototype would force us to cast volatile away. */
    for (size_t i = top_row * VGA_WIDTH; i < (VGA_HEIGHT - 1) * VGA_WIDTH; i++)
        VGA_MEMORY[i] = VGA_MEMORY[i + VGA_WIDTH];

    /* Blank the new bottom row in the current colour. */
    for (size_t x = 0; x < VGA_WIDTH; x++)
        VGA_MEMORY[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = make_cell(' ', cur_attr);

    cur_row = VGA_HEIGHT - 1;
}

static void newline(void)
{
    cur_col = 0;
    if (++cur_row == VGA_HEIGHT)
        scroll_up();
}

/* ---- public API ----------------------------------------------------- */
void vga_clear(void)
{
    for (size_t i = top_row * VGA_WIDTH; i < VGA_WIDTH * VGA_HEIGHT; i++)
        VGA_MEMORY[i] = make_cell(' ', cur_attr);
    cur_row = top_row;
    cur_col = 0;
    cursor_update();
}

void vga_init(void)
{
    cur_attr = make_attr(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    cursor_enable(14, 15);           /* underline cursor: scanlines 14-15 */
    vga_clear();
}

void vga_set_color(uint8_t fg, uint8_t bg)
{
    cur_attr = make_attr(fg, bg);
}

uint8_t vga_get_color(void)
{
    return cur_attr;
}

void vga_set_attr(uint8_t attr)
{
    cur_attr = attr;
}

void vga_putc(char c)
{
    switch (c) {
    case '\n':
        newline();
        break;
    case '\r':
        cur_col = 0;
        break;
    case '\t':
        /* At least one space, then up to the next tab stop (every 8). */
        do {
            VGA_MEMORY[cur_row * VGA_WIDTH + cur_col] = make_cell(' ', cur_attr);
            if (++cur_col == VGA_WIDTH)
                newline();
        } while (cur_col % 8 != 0);
        break;
    case '\b':
        /* Step back (into the previous line if needed) and erase. */
        if (cur_col > 0) {
            cur_col--;
        } else if (cur_row > top_row) {
            cur_row--;
            cur_col = VGA_WIDTH - 1;
        }
        VGA_MEMORY[cur_row * VGA_WIDTH + cur_col] = make_cell(' ', cur_attr);
        break;
    default:
        VGA_MEMORY[cur_row * VGA_WIDTH + cur_col] = make_cell((unsigned char)c, cur_attr);
        if (++cur_col == VGA_WIDTH)
            newline();
        break;
    }
    cursor_update();
}

void vga_write(const char *s)
{
    while (*s)
        vga_putc(*s++);
}

void vga_set_cursor(size_t col, size_t row)
{
    if (col >= VGA_WIDTH || row >= VGA_HEIGHT)
        return;
    cur_col = col;
    cur_row = row;
    cursor_update();
}

void vga_get_cursor(size_t *col, size_t *row)
{
    if (col) *col = cur_col;
    if (row) *row = cur_row;
}

/* ---- status line (Day 18) ------------------------------------------- */
void vga_reserve_status_line(void)
{
    if (top_row == 1)
        return;
    top_row = 1;
    if (cur_row == 0)            /* text was on row 0: move it out of the way */
        newline();
    for (size_t x = 0; x < VGA_WIDTH; x++)
        VGA_MEMORY[x] = make_cell(' ', make_attr(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY));
    cursor_update();
}

/* Write straight into a cell. Touches neither the cursor nor cur_attr, so
 * it is safe to call from an interrupt handler while the main code is in
 * the middle of printing. */
void vga_put_at(size_t col, size_t row, char c, uint8_t attr)
{
    if (col < VGA_WIDTH && row < VGA_HEIGHT)
        VGA_MEMORY[row * VGA_WIDTH + col] = make_cell((unsigned char)c, attr);
}

void vga_write_at(size_t col, size_t row, const char *s, uint8_t attr)
{
    while (*s && col < VGA_WIDTH)
        vga_put_at(col++, row, *s++, attr);
}

uint16_t vga_read_cell(size_t col, size_t row)
{
    return VGA_MEMORY[row * VGA_WIDTH + col];
}
