/* src/drivers/display.c - text mode <-> graphics mode (Day 34).
 *
 * GOING TO GRAPHICS
 *   1. save every VGA register (BGA mode changes them behind our back)
 *   2. text output -> a shadow buffer (vga_redirect)
 *   3. BGA: disable, set width/height/32 bpp, enable with the linear
 *      framebuffer
 *   4. map the framebuffer's physical pages into our address space
 *
 * GOING BACK
 *   1. BGA off
 *   2. write all saved VGA registers back: we are in text mode again
 *   3. put the FONT back: it lives in the card's memory (plane 2), and the
 *      framebuffer we just drew on is that same memory - our pixels
 *      overwrote the letters' shapes
 *   4. copy the shadow text back onto the screen
 *
 * The font is copied out ONCE at boot, while it is intact. Bonus: the
 * graphics code uses the same 8x16 font to draw text in pixels. */
#include "console.h"
#include "display.h"
#include "io.h"
#include "paging.h"
#include "pci.h"
#include "string.h"
#include "vga.h"
#include "vmm.h"

/* ---- BGA ------------------------------------------------------------- */
#define VBE_INDEX       0x01CE
#define VBE_DATA        0x01CF
#define VBE_REG_ID      0
#define VBE_REG_XRES    1
#define VBE_REG_YRES    2
#define VBE_REG_BPP     3
#define VBE_REG_ENABLE  4
#define VBE_REG_VIRT_W  6
#define VBE_REG_VIRT_H  7
#define VBE_REG_X_OFF   8
#define VBE_REG_Y_OFF   9
#define VBE_ENABLED     0x01
#define VBE_LFB         0x40

static void bga_write(uint16_t reg, uint16_t v)
{
    outw(VBE_INDEX, reg);
    outw(VBE_DATA, v);
}

static uint16_t bga_read(uint16_t reg)
{
    outw(VBE_INDEX, reg);
    return inw(VBE_DATA);
}

/* ---- VGA registers ------------------------------------------------------ */
#define MISC_READ   0x3CC
#define MISC_WRITE  0x3C2
#define SEQ_INDEX   0x3C4
#define SEQ_DATA    0x3C5
#define GC_INDEX    0x3CE
#define GC_DATA     0x3CF
#define CRTC_INDEX  0x3D4
#define CRTC_DATA   0x3D5
#define AC_INDEX    0x3C0
#define AC_READ     0x3C1
#define INPUT_STAT  0x3DA

struct vga_regs {
    uint8_t misc, seq[5], crtc[25], gc[9], ac[21];
};

static void save_regs(struct vga_regs *r)
{
    r->misc = inb(MISC_READ);
    for (uint8_t i = 0; i < 5; i++)  { outb(SEQ_INDEX, i);  r->seq[i] = inb(SEQ_DATA); }
    for (uint8_t i = 0; i < 25; i++) { outb(CRTC_INDEX, i); r->crtc[i] = inb(CRTC_DATA); }
    for (uint8_t i = 0; i < 9; i++)  { outb(GC_INDEX, i);   r->gc[i] = inb(GC_DATA); }
    for (uint8_t i = 0; i < 21; i++) {
        (void)inb(INPUT_STAT);
        outb(AC_INDEX, i | 0x20);
        r->ac[i] = inb(AC_READ);
    }
    (void)inb(INPUT_STAT);
    outb(AC_INDEX, 0x20);
}

static void load_regs(const struct vga_regs *r)
{
    outb(MISC_WRITE, r->misc);
    for (uint8_t i = 0; i < 5; i++) { outb(SEQ_INDEX, i); outb(SEQ_DATA, r->seq[i]); }
    /* CRTC registers 0-7 are write-protected by bit 7 of register 0x11 */
    outb(CRTC_INDEX, 0x11);
    outb(CRTC_DATA, inb(CRTC_DATA) & 0x7F);
    for (uint8_t i = 0; i < 25; i++) {
        uint8_t v = r->crtc[i];
        if (i == 0x11)
            v &= 0x7F;                     /* keep them unlocked while we write */
        outb(CRTC_INDEX, i);
        outb(CRTC_DATA, v);
    }
    outb(CRTC_INDEX, 0x11);
    outb(CRTC_DATA, r->crtc[0x11]);        /* now the real value, lock and all */
    for (uint8_t i = 0; i < 9; i++) { outb(GC_INDEX, i); outb(GC_DATA, r->gc[i]); }
    for (uint8_t i = 0; i < 21; i++) {
        (void)inb(INPUT_STAT);
        outb(AC_INDEX, i);                 /* bit 5 clear: palette writable */
        outb(AC_INDEX, r->ac[i]);
    }
    (void)inb(INPUT_STAT);
    outb(AC_INDEX, 0x20);                  /* video on */
}

/* ---- the font in plane 2 ---------------------------------------------------
 * In text mode the card's memory is 4 "planes". Plane 2 holds the shapes
 * of the 256 characters, 32 bytes per character (we use the first 16:
 * an 8x16 font). To reach it: write-enable only plane 2, read plane 2,
 * turn off odd/even addressing, and map the memory at 0xA0000. */
static uint8_t font[256 * FONT_H];

static void plane2_access(int write, uint8_t *data)
{
    struct vga_regs saved;
    save_regs(&saved);
    outb(SEQ_INDEX, 2); outb(SEQ_DATA, 0x04);  /* map mask: plane 2       */
    outb(SEQ_INDEX, 4); outb(SEQ_DATA, 0x06);  /* sequential, no odd/even */
    outb(GC_INDEX, 4);  outb(GC_DATA, 0x02);   /* read map: plane 2       */
    outb(GC_INDEX, 5);  outb(GC_DATA, 0x00);   /* write mode 0            */
    outb(GC_INDEX, 6);  outb(GC_DATA, 0x04);   /* memory at 0xA0000, 64 K */
    outb(GC_INDEX, 1);  outb(GC_DATA, 0x00);   /* no set/reset            */
    outb(GC_INDEX, 3);  outb(GC_DATA, 0x00);   /* no rotate / logic op    */
    outb(GC_INDEX, 8);  outb(GC_DATA, 0xFF);   /* all bits writable       */
    volatile uint8_t *vram = (volatile uint8_t *)0xA0000;
    for (unsigned c = 0; c < 256; c++)
        for (unsigned row = 0; row < FONT_H; row++) {
            if (write)
                vram[c * 32 + row] = data[c * FONT_H + row];
            else
                data[c * FONT_H + row] = vram[c * 32 + row];
        }
    load_regs(&saved);
}

/* ---- state ------------------------------------------------------------------ */
static int             available, graphics;
static uint32_t        fb_phys, mapped_bytes;
static struct vga_regs text_regs;
static uint16_t        shadow[VGA_WIDTH * VGA_HEIGHT];

int display_init(void)
{
    plane2_access(0, font);                    /* keep the font, while intact */
    struct pci_device d;
    if (pci_find(0x1234, 0x1111, &d) != 0)
        return -1;
    uint16_t id = bga_read(VBE_REG_ID);
    if (id < 0xB0C0 || id > 0xB0CF)
        return -1;
    fb_phys = d.bar[0] & ~0xFu;
    available = 1;
    return 0;
}

/* For the self-test: is the font in video memory still the one we saved? */
int display_font_intact(void)
{
    static uint8_t now[256 * FONT_H];
    plane2_access(0, now);
    return memcmp(now, font, sizeof font) == 0;
}

int display_available(void)  { return available; }
int display_is_graphics(void) { return graphics; }
const uint8_t *display_font(void) { return font; }
uint16_t display_bga_version(void) { return available ? bga_read(VBE_REG_ID) : 0; }

/* Identity-map the framebuffer (virtual = physical, like the first 16 MiB):
 * write-through + cache-disable, as for any device memory. */
static int map_framebuffer(uint32_t bytes)
{
    for (uint32_t off = mapped_bytes; off < bytes; off += PAGE_SIZE) {
        int err = vmm_map(fb_phys + off, fb_phys + off, PG_WRITE | PG_PWT | PG_PCD);
        if (err != VMM_OK && err != VMM_EEXIST)
            return err;
        mapped_bytes = off + PAGE_SIZE;
    }
    return 0;
}

int display_graphics(uint32_t w, uint32_t h, struct framebuffer *fb)
{
    if (!available || w > 1920 || h > 1200 || w < 320 || h < 200)
        return -1;
    if (map_framebuffer(PAGE_ALIGN_UP(w * h * 4)) != 0)
        return -1;
    if (!graphics) {
        save_regs(&text_regs);
        vga_redirect(shadow);
    }
    bga_write(VBE_REG_ENABLE, 0);
    bga_write(VBE_REG_XRES, (uint16_t)w);
    bga_write(VBE_REG_YRES, (uint16_t)h);
    bga_write(VBE_REG_BPP, 32);
    bga_write(VBE_REG_VIRT_W, (uint16_t)w);
    bga_write(VBE_REG_X_OFF, 0);
    bga_write(VBE_REG_Y_OFF, 0);
    bga_write(VBE_REG_ENABLE, VBE_ENABLED | VBE_LFB);
    graphics = 1;

    fb->pixels = (uint32_t *)(uintptr_t)fb_phys;
    fb->width = bga_read(VBE_REG_XRES);
    fb->height = bga_read(VBE_REG_YRES);
    fb->pitch = bga_read(VBE_REG_VIRT_W);
    fb->phys = fb_phys;
    return 0;
}

void display_text(void)
{
    if (!graphics)
        return;
    bga_write(VBE_REG_ENABLE, 0);
    load_regs(&text_regs);
    plane2_access(1, font);
    graphics = 0;
    vga_redirect(NULL);
}
