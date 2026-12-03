/* src/gui/ui.c - the desktop's colours, and a few widgets (Day 37). */
#include "string.h"
#include "ui.h"

struct ui_style ui;

static void derive_accent(void)
{
    ui.accent_light = gfx_lighten(ui.accent, 40);
    ui.accent_dark = gfx_lighten(ui.accent, -50);
    ui.selection = gfx_blend(ui.win_bg, ui.accent, ui.dark ? 110 : 60);
}

void ui_set_dark(int dark)
{
    ui.dark = dark;
    if (dark) {
        ui.win_bg = RGB(30, 34, 46);    ui.panel = RGB(40, 45, 60);
        ui.text = RGB(230, 233, 239);   ui.text_dim = RGB(150, 160, 180);
        ui.border = RGB(12, 14, 20);
        ui.title_top = RGB(58, 64, 82); ui.title_bottom = RGB(46, 51, 66);
        ui.title_text = RGB(170, 178, 196);
    } else {
        ui.win_bg = RGB(245, 246, 250); ui.panel = RGB(255, 255, 255);
        ui.text = RGB(30, 34, 48);      ui.text_dim = RGB(107, 114, 128);
        ui.border = RGB(150, 158, 174);
        ui.title_top = RGB(236, 239, 244); ui.title_bottom = RGB(218, 222, 230);
        ui.title_text = RGB(90, 98, 115);
    }
    if (!ui.accent)
        ui.accent = RGB(61, 111, 224);
    derive_accent();
}

void ui_set_accent(uint32_t accent)
{
    ui.accent = accent;
    derive_accent();
}

int ui_hit(const struct wm_mouse *m, int x, int y, int w, int h)
{
    return m->x >= x && m->y >= y && m->x < x + w && m->y < y + h;
}

int ui_hover(const struct window *win, int x, int y, int w, int h)
{
    int mx, my;
    wm_mouse_pos(win, &mx, &my);
    return mx >= x && my >= y && mx < x + w && my < y + h && wm_focused() == win;
}

void ui_text_center(struct canvas *c, int x, int y, int w, const char *s, uint32_t color)
{
    gfx_text(c, x + (w - gfx_text_width(s)) / 2, y, s, color);
}

void ui_text_shadow(struct canvas *c, int x, int y, const char *s, uint32_t color)
{
    gfx_text(c, x + 1, y + 1, s, 0x000000);
    gfx_text(c, x, y, s, color);
}

void ui_button(struct canvas *c, int x, int y, int w, int h, const char *label,
               int hover, int primary)
{
    uint32_t bg = primary ? ui.accent : ui.panel;
    if (hover)
        bg = primary ? ui.accent_light : gfx_blend(ui.panel, ui.accent, 40);
    uint32_t edge = primary ? ui.accent_dark : (ui.dark ? RGB(70, 76, 96) : RGB(200, 205, 215));
    gfx_round_rect(c, x, y, w, h, 6, edge);
    gfx_round_rect(c, x + 1, y + 1, w - 2, h - 2, 5, bg);
    ui_text_center(c, x, y + (h - GFX_FONT_H) / 2, w, label,
                   primary ? 0xFFFFFF : ui.text);
}

void ui_progress(struct canvas *c, int x, int y, int w, int h, unsigned value,
                 unsigned max, uint32_t color)
{
    gfx_round_rect(c, x, y, w, h, h / 2, ui.dark ? RGB(55, 60, 78) : RGB(226, 230, 238));
    if (max == 0)
        return;
    int fill = (int)((uint64_t)value * (unsigned)w / max);
    if (fill > w)
        fill = w;
    if (fill >= h)
        gfx_round_rect(c, x, y, fill, h, h / 2, color);
    else if (fill > 0)
        gfx_fill_circle(c, x + h / 2, y + h / 2, h / 2, color);
}

void ui_panel(struct canvas *c, int x, int y, int w, int h)
{
    gfx_round_rect(c, x, y, w, h, 8, ui.dark ? RGB(55, 60, 78) : RGB(222, 226, 234));
    gfx_round_rect(c, x + 1, y + 1, w - 2, h - 2, 7, ui.panel);
}

void ui_text_clipped(struct canvas *c, int x, int y, int max_w, const char *s, uint32_t color)
{
    char buf[128];
    int max_chars = max_w / GFX_FONT_W;
    size_t n = strlen(s);
    if (max_chars <= 0)
        return;
    if ((int)n <= max_chars) {
        gfx_text(c, x, y, s, color);
        return;
    }
    if (max_chars > (int)sizeof buf - 1)
        max_chars = (int)sizeof buf - 1;
    memcpy(buf, s, (size_t)max_chars);
    if (max_chars >= 3)
        buf[max_chars - 1] = buf[max_chars - 2] = buf[max_chars - 3] = '.';
    buf[max_chars] = '\0';
    gfx_text(c, x, y, buf, color);
}
