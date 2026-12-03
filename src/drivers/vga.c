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
 * New in Week 5 (Day 29):
 *   - ANSI ESCAPE SEQUENCES: "\033[92m" turns the text bright green, the
 *     same bytes a Linux terminal understands. So one string looks the
 *     same on the VGA screen and in the serial terminal.
 *   - the PALETTE: the 16 text colours are entries in the VGA DAC, a
 *     table of real RGB values we can reprogram (themes)
 *   - 16 background colours (the blink bit is turned off) and
 *     box drawing with code page 437 line characters
 * New in Week 5 (Day 30):
 *   - SCROLLBACK: every line that scrolls off the top is copied into a
 *     ring of 200 lines; PgUp/PgDn show them again. The screen is the
 *     only place text lives, so whatever we don't save is gone.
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
#define VGA_HARDWARE ((volatile uint16_t *)host_vga_buffer)
#else
#define VGA_HARDWARE ((volatile uint16_t *)0xB8000)
#endif

/* Week 6 (Day 34): all text goes through this pointer. Normally it is
 * the real screen; in graphics mode it points at a SHADOW copy, so the
 * shell keeps "printing" invisibly and the screen comes back intact. */
static volatile uint16_t *vga_mem = VGA_HARDWARE;
#define VGA_MEMORY vga_mem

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
static uint8_t default_attr;     /* what ESC[0m goes back to */

/* ANSI escape parser state: ESC [ p1 ; p2 ... final-letter */
enum { ANSI_NONE, ANSI_ESC, ANSI_CSI };
#define ANSI_MAX_PARAMS 4
static int      ansi_state;
static unsigned ansi_params[ANSI_MAX_PARAMS];
static int      ansi_nparams;
static int      ansi_bold;       /* ESC[1m: later 30-37 colours come out bright */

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
    if (vga_mem != VGA_HARDWARE)     /* graphics mode: no text cursor */
        return;
    /* The CRTC wants a linear cell index, not (x, y). */
    uint16_t pos = (uint16_t)(cur_row * VGA_WIDTH + cur_col);
    outb(CRTC_INDEX, CRTC_CURSOR_LOW);
    outb(CRTC_DATA, (uint8_t)(pos & 0xFF));
    outb(CRTC_INDEX, CRTC_CURSOR_HIGH);
    outb(CRTC_DATA, (uint8_t)(pos >> 8));
}

/* ---- scrollback (Day 30) -------------------------------------------- */
#define SB_LINES 200
static uint16_t sb_ring[SB_LINES][VGA_WIDTH];
static unsigned sb_count;              /* lines saved (at most SB_LINES)   */
static unsigned sb_next;               /* ring slot for the next line      */
static unsigned sb_view;               /* lines scrolled back; 0 = live    */
static uint16_t sb_live[VGA_HEIGHT][VGA_WIDTH];   /* the live screen, saved */

static void sb_save_line(size_t row)
{
    for (size_t x = 0; x < VGA_WIDTH; x++)
        sb_ring[sb_next][x] = VGA_MEMORY[row * VGA_WIDTH + x];
    sb_next = (sb_next + 1) % SB_LINES;
    if (sb_count < SB_LINES)
        sb_count++;
}

/* ---- scrolling ---------------------------------------------------- */
static void scroll_up(void)
{
    sb_save_line(top_row);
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
    vga_scrollback(-(int)sb_view);           /* back to the live screen first */
    for (size_t i = top_row * VGA_WIDTH; i < VGA_WIDTH * VGA_HEIGHT; i++)
        VGA_MEMORY[i] = make_cell(' ', cur_attr);
    cur_row = top_row;
    cur_col = 0;
    cursor_update();
}

void vga_init(void)
{
    default_attr = make_attr(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    cur_attr = default_attr;
    ansi_state = ANSI_NONE;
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

/* ---- ANSI escape sequences (Day 29) ----------------------------------
 *
 *   ESC [ 0 m        reset colours          ESC [ 1 m     bright foreground
 *   ESC [ 30..37 m   foreground             ESC [ 90..97 m  bright foreground
 *   ESC [ 40..47 m   background             ESC [ 100..107 m bright background
 *   ESC [ 39 m / 49 m  default fg / bg      ESC [ 7 m     reverse video
 *   ESC [ 2 J        clear the screen       ESC [ K       erase to end of line
 *   ESC [ n C / D    cursor right / left    ESC [ n A / B cursor up / down
 *   ESC [ r ; c H    cursor to row r, column c (1-based)
 *
 * ANSI numbers its colours differently from VGA (ANSI 1 = red, VGA 1 = blue),
 * hence the table. */
static const uint8_t ansi_to_vga[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static void ansi_sgr(unsigned p)
{
    uint8_t fg = cur_attr & 0x0F, bg = cur_attr >> 4;
    if (p == 0)                    { fg = default_attr & 0x0F; bg = default_attr >> 4;
                                     ansi_bold = 0; }
    else if (p == 1)               { fg |= 8; ansi_bold = 1; }
    else if (p == 22)              { fg &= 7; ansi_bold = 0; }
    else if (p == 7)               { uint8_t t = fg; fg = bg; bg = t; }
    else if (p >= 30 && p <= 37)   fg = (uint8_t)(ansi_to_vga[p - 30] | (ansi_bold ? 8 : 0));
    else if (p == 39)              fg = default_attr & 0x0F;
    else if (p >= 40 && p <= 47)   bg = ansi_to_vga[p - 40];
    else if (p == 49)              bg = default_attr >> 4;
    else if (p >= 90 && p <= 97)   fg = (uint8_t)(ansi_to_vga[p - 90] | 8);
    else if (p >= 100 && p <= 107) bg = (uint8_t)(ansi_to_vga[p - 100] | 8);
    cur_attr = make_attr(fg, bg);
}

/* Move the cursor by n cells along the text, wrapping between rows. */
static void cursor_step(long n)
{
    long pos = (long)(cur_row * VGA_WIDTH + cur_col) + n;
    long min = (long)(top_row * VGA_WIDTH), max = VGA_WIDTH * VGA_HEIGHT - 1;
    if (pos < min) pos = min;
    if (pos > max) pos = max;
    cur_row = (size_t)pos / VGA_WIDTH;
    cur_col = (size_t)pos % VGA_WIDTH;
}

static void ansi_final(char c)
{
    unsigned n = ansi_nparams ? ansi_params[0] : 0;
    unsigned step = n ? n : 1;
    switch (c) {
    case 'm':
        if (ansi_nparams == 0)
            ansi_sgr(0);
        for (int i = 0; i < ansi_nparams; i++)
            ansi_sgr(ansi_params[i]);
        break;
    case 'J':
        if (n == 2) {
            vga_clear();
        } else {                                   /* 0: cursor to end */
            for (size_t i = cur_row * VGA_WIDTH + cur_col; i < VGA_WIDTH * VGA_HEIGHT; i++)
                VGA_MEMORY[i] = make_cell(' ', cur_attr);
        }
        break;
    case 'K':
        for (size_t x = cur_col; x < VGA_WIDTH; x++)
            VGA_MEMORY[cur_row * VGA_WIDTH + x] = make_cell(' ', cur_attr);
        break;
    case 'C': cursor_step((long)step);                    break;
    case 'D': cursor_step(-(long)step);                   break;
    case 'A': cursor_step(-(long)step * VGA_WIDTH);       break;
    case 'B': cursor_step((long)step * VGA_WIDTH);        break;
    case 'H': {
        size_t r = (ansi_nparams > 0 && ansi_params[0]) ? ansi_params[0] - 1 : 0;
        size_t col = (ansi_nparams > 1 && ansi_params[1]) ? ansi_params[1] - 1 : 0;
        if (r < top_row) r = top_row;
        if (r >= VGA_HEIGHT) r = VGA_HEIGHT - 1;
        if (col >= VGA_WIDTH) col = VGA_WIDTH - 1;
        cur_row = r;
        cur_col = col;
        break;
    }
    default:
        break;                                     /* unknown: ignore */
    }
}

/* Returns 1 if c was part of an escape sequence (so: don't print it). */
static int ansi_feed(char c)
{
    switch (ansi_state) {
    case ANSI_NONE:
        if (c != '\033')
            return 0;
        ansi_state = ANSI_ESC;
        return 1;
    case ANSI_ESC:
        if (c == '[') {
            ansi_state = ANSI_CSI;
            ansi_nparams = 0;
            ansi_params[0] = 0;
        } else {
            ansi_state = ANSI_NONE;                /* ESC x: not supported */
        }
        return 1;
    default:                                       /* ANSI_CSI */
        if (c >= '0' && c <= '9') {
            if (ansi_nparams == 0)
                ansi_nparams = 1;
            unsigned *p = &ansi_params[ansi_nparams - 1];
            if (*p < 10000)
                *p = *p * 10 + (unsigned)(c - '0');
        } else if (c == ';') {
            if (ansi_nparams == 0)
                ansi_nparams = 1;                  /* ";5" = "0;5" */
            if (ansi_nparams < ANSI_MAX_PARAMS)
                ansi_params[ansi_nparams++] = 0;
        } else if (c >= 0x40 && c <= 0x7E) {       /* the final byte */
            ansi_final(c);
            ansi_state = ANSI_NONE;
            cursor_update();
        } else {
            ansi_state = ANSI_NONE;                /* garbage: give up */
        }
        return 1;
    }
}

void vga_putc(char c)
{
    if (sb_view)                     /* new output: jump back to live */
        vga_scrollback(-(int)sb_view);
    if (ansi_feed(c))
        return;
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

size_t vga_top_row(void)
{
    return top_row;
}

/* Show the screen `lines` further back (negative: forward). Picture all
 * saved lines followed by the live rows as one long list; the screen is
 * a window onto its last rows, moved up by sb_view. */
void vga_scrollback(int lines)
{
    long v = (long)sb_view + lines;
    if (v < 0) v = 0;
    if (v > (long)sb_count) v = (long)sb_count;
    if ((unsigned)v == sb_view)
        return;

    size_t rows = VGA_HEIGHT - top_row;
    if (sb_view == 0)                              /* leaving live: save it */
        for (size_t y = 0; y < rows; y++)
            for (size_t x = 0; x < VGA_WIDTH; x++)
                sb_live[y][x] = VGA_MEMORY[(top_row + y) * VGA_WIDTH + x];
    sb_view = (unsigned)v;

    unsigned oldest = (sb_next + SB_LINES - sb_count) % SB_LINES;
    for (size_t y = 0; y < rows; y++) {
        size_t line = sb_count - sb_view + y;      /* index in the long list */
        const uint16_t *src = line < sb_count
            ? sb_ring[(oldest + line) % SB_LINES]
            : sb_live[line - sb_count];
        for (size_t x = 0; x < VGA_WIDTH; x++)
            VGA_MEMORY[(top_row + y) * VGA_WIDTH + x] = src[x];
    }
    if (sb_view) {                                 /* a marker, top right */
        char tag[24] = " scrollback -";
        unsigned n = sb_view, i = 13, k;
        char digits[8];
        for (k = 0; n || k == 0; n /= 10)
            digits[k++] = (char)('0' + n % 10);
        while (k)
            tag[i++] = digits[--k];
        tag[i++] = ' ';
        tag[i] = '\0';
        vga_write_at(VGA_WIDTH - i, top_row, tag,
                     make_attr(VGA_COLOR_BLACK, VGA_COLOR_YELLOW));
    }
    cursor_update();
}

unsigned vga_scrollback_lines(void)
{
    return sb_count;
}

/* ---- whole-screen save/restore (Day 33) ------------------------------- */
void vga_save_screen(uint16_t *buf)
{
    vga_scrollback(-(int)sb_view);
    for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
        buf[i] = VGA_MEMORY[i];
}

void vga_restore_screen(const uint16_t *buf)
{
    for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
        VGA_MEMORY[i] = buf[i];
    cursor_update();
}

/* ---- graphics mode (Day 34) -------------------------------------------- */
const volatile uint16_t *vga_cells(void)
{
    return vga_mem;
}

void vga_redirect(uint16_t *shadow)
{
    if (shadow && vga_mem == VGA_HARDWARE) {
        for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
            shadow[i] = VGA_HARDWARE[i];
        vga_mem = shadow;
    } else if (!shadow && vga_mem != VGA_HARDWARE) {
        for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
            VGA_HARDWARE[i] = vga_mem[i];
        vga_mem = VGA_HARDWARE;
        cursor_update();
    }
}

/* Bit 5 of the cursor-start register hides the cursor. */
void vga_cursor_visible(int on)
{
    outb(CRTC_INDEX, CRTC_CURSOR_START);
    uint8_t v = inb(CRTC_DATA);
    outb(CRTC_DATA, on ? (v & (uint8_t)~0x20) : (v | 0x20));
}

/* ---- drawing with characters (Day 29) ------------------------------- */
void vga_fill(size_t col, size_t row, size_t w, size_t h, char c, uint8_t attr)
{
    for (size_t y = row; y < row + h && y < VGA_HEIGHT; y++)
        for (size_t x = col; x < col + w && x < VGA_WIDTH; x++)
            vga_put_at(x, y, c, attr);
}

/* A frame of code page 437 line characters, single or double:
 *   single: DA C4 BF / B3 / C0 D9        double: C9 CD BB / BA / C8 BC */
void vga_box(size_t col, size_t row, size_t w, size_t h, uint8_t attr, int dbl)
{
    static const char single[6] = { '\xDA', '\xBF', '\xC0', '\xD9', '\xC4', '\xB3' };
    static const char dbl_[6]   = { '\xC9', '\xBB', '\xC8', '\xBC', '\xCD', '\xBA' };
    const char *k = dbl ? dbl_ : single;
    if (w < 2 || h < 2)
        return;
    size_t r = col + w - 1, b = row + h - 1;
    for (size_t x = col + 1; x < r; x++) {
        vga_put_at(x, row, k[4], attr);
        vga_put_at(x, b, k[4], attr);
    }
    for (size_t y = row + 1; y < b; y++) {
        vga_put_at(col, y, k[5], attr);
        vga_put_at(r, y, k[5], attr);
    }
    vga_put_at(col, row, k[0], attr);
    vga_put_at(r, row, k[1], attr);
    vga_put_at(col, b, k[2], attr);
    vga_put_at(r, b, k[3], attr);
}

/* ---- the palette (Day 29) --------------------------------------------
 *
 * Text colour 0-15 -> ATTRIBUTE CONTROLLER palette register -> DAC entry
 * -> RGB. The BIOS leaves a strange mapping in the AC (brown = DAC 20,
 * bright colours = DAC 56-63). We make it the identity, so text colour i
 * is simply DAC entry i, and turn off blinking so the attribute's bit 7
 * gives 8 more BACKGROUND colours instead.
 *
 * The AC is odd: index and data share port 0x3C0, and a flip-flop says
 * which one the next write is. Reading 0x3DA resets it to "index".
 * Bit 5 of the index (0x20) must be set again at the end, or the screen
 * stays blank. */
#define AC_INDEX      0x3C0
#define AC_READ       0x3C1
#define INPUT_STATUS  0x3DA
#define DAC_READ_IDX  0x3C7
#define DAC_WRITE_IDX 0x3C8
#define DAC_DATA      0x3C9

void vga_palette_init(void)
{
    for (uint8_t i = 0; i < 16; i++) {
        (void)inb(INPUT_STATUS);
        outb(AC_INDEX, i);
        outb(AC_INDEX, i);
    }
    (void)inb(INPUT_STATUS);
    outb(AC_INDEX, 0x10);                    /* mode control register */
    uint8_t mode = inb(AC_READ);
    (void)inb(INPUT_STATUS);
    outb(AC_INDEX, 0x10);
    outb(AC_INDEX, mode & (uint8_t)~0x08);   /* bit 3: blink off       */
    (void)inb(INPUT_STATUS);
    outb(AC_INDEX, 0x20);                    /* video on again         */
}

void vga_set_rgb(uint8_t color, uint8_t r, uint8_t g, uint8_t b)
{
    outb(DAC_WRITE_IDX, color);
    outb(DAC_DATA, r >> 2);                  /* the DAC has 6 bits per */
    outb(DAC_DATA, g >> 2);                  /* channel: 0-63          */
    outb(DAC_DATA, b >> 2);
}

void vga_get_rgb(uint8_t color, uint8_t *r, uint8_t *g, uint8_t *b)
{
    outb(DAC_READ_IDX, color);
    *r = (uint8_t)(inb(DAC_DATA) << 2);
    *g = (uint8_t)(inb(DAC_DATA) << 2);
    *b = (uint8_t)(inb(DAC_DATA) << 2);
}
