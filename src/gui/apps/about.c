/* src/gui/apps/about.c - "About Paul OS" (Day 37). */
#include "apps.h"
#include "cpu.h"
#include "display.h"
#include "format.h"
#include "mouse.h"
#include "pmm.h"
#include "timer.h"
#include "ui.h"
#include "version.h"
#include "wm.h"

#define W 520
#define H 340

static void row(struct canvas *c, int y, const char *key, const char *value)
{
    gfx_text(c, 150, y, key, ui.text_dim);
    ui_text_clipped(c, 250, y, W - 260, value, ui.text);
}

static void paint(struct window *w, struct canvas *c)
{
    char buf[96];
    gfx_round_gradient(c, 0, 0, W, 120, 0, ui.accent_light, ui.accent_dark);
    for (int i = 0; i < 6; i++)                           /* soft rings */
        gfx_fill_circle_alpha(c, W - 40 - i * 10, 20 + i * 8, 60 + i * 12, 0xFFFFFF, 10);
    icon_draw(c, ICON_LOGO, 28, 22, 76);
    gfx_text_scaled(c, 130, 28, "Paul OS", 0xFFFFFF, 3);
    gfx_text(c, 134, 82, "version " PAULOS_VERSION, RGB(225, 233, 255));

    char cpu[49];
    cpu_brand(cpu);
    if (!cpu[0])
        cpu_vendor(cpu);
    const char *p = cpu;
    while (*p == ' ')
        p++;
    row(c, 140, "Processor", p);
    ksnprintf(buf, sizeof buf, "%u MiB (%u MiB free)", (unsigned)(pmm_total_frames() / 256),
              (unsigned)(pmm_free_frames() / 256));
    row(c, 162, "Memory", buf);
    ksnprintf(buf, sizeof buf, "%dx%d, 32-bit colour (BGA %#x)", wm_screen_w(), wm_screen_h(),
              (unsigned)display_bga_version());
    row(c, 184, "Display", buf);
    row(c, 206, "Mouse", mouse_has_wheel() ? "PS/2 with scroll wheel" : "PS/2");
    uint64_t s = timer_uptime_ms() / 1000;
    ksnprintf(buf, sizeof buf, "%u h %02u min %02u s", (unsigned)(s / 3600),
              (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    row(c, 228, "Uptime", buf);
    icon_draw(c, ICON_ABOUT, 40, 150, 64);

    gfx_hline(c, 24, H - 70, W - 48, ui.dark ? RGB(55, 60, 78) : RGB(222, 226, 234));
    gfx_text(c, 24, H - 54, "A hobby operating system, written from", ui.text_dim);
    gfx_text(c, 24, H - 36, "scratch, one day at a time.", ui.text_dim);
    ui_button(c, W - 110, H - 52, 90, 32, "OK", ui_hover(w, W - 110, H - 52, 90, 32), 1);
}

static void mouse(struct window *w, const struct wm_mouse *m)
{
    if ((m->released & MOUSE_LEFT) && ui_hit(m, W - 110, H - 52, 90, 32))
        wm_close(w);
}

static void key(struct window *w, int k)
{
    if (k == '\n' || k == 27)
        wm_close(w);
}

static int tick(struct window *w, uint64_t now)
{
    (void)w;
    static uint64_t last;
    if (now / 1000 != last) {                 /* the uptime line, once a second */
        last = now / 1000;
        return 1;
    }
    return 0;
}

void about_open(void)
{
    struct window *w = wm_open("about", "About Paul OS", ICON_ABOUT, W, H);
    if (!w)
        return;
    w->paint = paint;
    w->mouse = mouse;
    w->key = key;
    w->tick = tick;
}
