/* src/gui/apps/settings.c - Settings (Day 39): wallpaper, accent colour,
 * light/dark windows, and the terminal's colour theme (the VGA palette,
 * the same as the shell's `theme` command). */
#include "apps.h"
#include "desktop.h"
#include "format.h"
#include "heap.h"
#include "mouse.h"
#include "string.h"
#include "theme.h"
#include "ui.h"
#include "wm.h"

#define W 560
#define H 470
#define TW 128                        /* thumbnail: the screen / 8 */
#define TH 96

static uint32_t *thumbs;              /* made once, kept */

static const uint32_t accents[] = {
    RGB(61, 111, 224), RGB(124, 77, 255), RGB(219, 61, 140), RGB(230, 76, 60),
    RGB(240, 140, 30), RGB(46, 160, 90), RGB(0, 150, 160), RGB(90, 100, 120),
};
#define NACC ((int)(sizeof accents / sizeof accents[0]))

/* Draw each wallpaper full size, then shrink it 8x by AVERAGING each 8x8
 * block (a "box filter"): smoother than taking every 8th pixel. */
static void make_thumbs(void)
{
    int n = desktop_wallpaper_count(), sw = wm_screen_w(), sh = wm_screen_h();
    uint32_t *big = kmalloc((size_t)sw * (size_t)sh * 4);
    thumbs = kmalloc((size_t)n * TW * TH * 4);
    if (!big || !thumbs) {
        kfree(big);
        kfree(thumbs);
        thumbs = NULL;
        return;
    }
    struct canvas c;
    canvas_init(&c, big, sw, sh, sw);
    for (int i = 0; i < n; i++) {
        desktop_draw_wallpaper(&c, i);
        for (int ty = 0; ty < TH; ty++)
            for (int tx = 0; tx < TW; tx++) {
                uint32_t r = 0, g = 0, b = 0;
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x++) {
                        uint32_t p = big[(ty * 8 + y) * sw + tx * 8 + x];
                        r += p >> 16 & 0xFF;
                        g += p >> 8 & 0xFF;
                        b += p & 0xFF;
                    }
                thumbs[(i * TH + ty) * TW + tx] = RGB(r / 64, g / 64, b / 64);
            }
    }
    kfree(big);
}

static void section(struct canvas *c, int y, const char *title)
{
    gfx_text_bold(c, 20, y, title, ui.text);
    gfx_hline(c, 20 + gfx_text_width(title) + 12, y + 8, W - 52 - gfx_text_width(title),
              ui.dark ? RGB(55, 60, 78) : RGB(222, 226, 234));
}

static void paint(struct window *w, struct canvas *c)
{
    section(c, 16, "Wallpaper");
    int n = desktop_wallpaper_count();
    for (int i = 0; i < n; i++) {
        int x = 20 + i * (TW / 4 * 3 + 10), y = 42;
        int tw = TW / 4 * 3, th = TH / 4 * 3;            /* shown at 96 x 72 */
        if (i == desktop_wallpaper())
            gfx_round_rect(c, x - 4, y - 4, tw + 8, th + 8, 8, ui.accent);
        else if (ui_hover(w, x, y, tw, th))
            gfx_round_rect(c, x - 4, y - 4, tw + 8, th + 8, 8, ui.selection);
        if (thumbs) {
            for (int ty = 0; ty < th; ty++)              /* 4:3 down again: nearest */
                for (int tx = 0; tx < tw; tx++)
                    gfx_pixel(c, x + tx, y + ty, thumbs[(i * TH + ty * 4 / 3) * TW + tx * 4 / 3]);
        }
        ui_text_center(c, x, y + th + 8, tw, desktop_wallpaper_name(i),
                       i == desktop_wallpaper() ? ui.accent : ui.text_dim);
    }

    section(c, 160, "Accent colour");
    for (int i = 0; i < NACC; i++) {
        int x = 34 + i * 48, y = 204;
        if (accents[i] == ui.accent)
            gfx_fill_circle(c, x, y, 19, ui.text);
        gfx_fill_circle(c, x, y, 16, accents[i]);
        if (accents[i] == ui.accent)
            gfx_fill_circle(c, x, y, 5, 0xFFFFFF);
    }

    section(c, 244, "Windows");
    ui_button(c, 20, 270, 120, 34, "Light", ui_hover(w, 20, 270, 120, 34), !ui.dark);
    ui_button(c, 150, 270, 120, 34, "Dark", ui_hover(w, 150, 270, 120, 34), ui.dark);

    section(c, 324, "Terminal colours");
    for (unsigned i = 0; i < theme_count(); i++) {
        const struct theme *t = theme_get(i);
        int x = 20 + (int)(i % 4) * 130, y = 350 + (int)(i / 4) * 44;
        ui_button(c, x, y, 122, 34, t->name, ui_hover(w, x, y, 122, 34), t == theme_current());
    }
}

static void mouse(struct window *w, const struct wm_mouse *m)
{
    (void)w;
    if (!(m->pressed & MOUSE_LEFT))
        return;
    for (int i = 0; i < desktop_wallpaper_count(); i++)
        if (ui_hit(m, 20 + i * (TW / 4 * 3 + 10), 42, TW / 4 * 3, TH / 4 * 3))
            desktop_set_wallpaper(i);
    for (int i = 0; i < NACC; i++) {
        int dx = m->x - (34 + i * 48), dy = m->y - 204;
        if (dx * dx + dy * dy <= 18 * 18)
            ui_set_accent(accents[i]);
    }
    if (ui_hit(m, 20, 270, 120, 34))
        ui_set_dark(0);
    if (ui_hit(m, 150, 270, 120, 34))
        ui_set_dark(1);
    for (unsigned i = 0; i < theme_count(); i++)
        if (ui_hit(m, 20 + (int)(i % 4) * 130, 350 + (int)(i / 4) * 44, 122, 34))
            theme_set(theme_get(i)->name);
}

void settings_open(void)
{
    if (!thumbs)
        make_thumbs();
    struct window *w = wm_open("settings", "Settings", ICON_SETTINGS, W, H);
    if (!w)
        return;
    w->paint = paint;
    w->mouse = mouse;
}
