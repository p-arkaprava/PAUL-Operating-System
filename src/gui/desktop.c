/* src/gui/desktop.c - wallpaper, icons, taskbar, start menu (Day 37).
 *
 * The wallpaper is drawn ONCE into its own canvas (it is the slowest
 * thing on screen: gradients, translucent shapes, waves) and then simply
 * copied at the start of every frame. */
#include "datetime.h"
#include "desktop.h"
#include "format.h"
#include "heap.h"
#include "random.h"
#include "rtc.h"
#include "statusbar.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "version.h"
#include "wm.h"

#define CELL_W   92
#define CELL_H   90
#define START_W  100
#define MENU_W   344
#define FOOT_W   108
#define ITEM_H   44
#define CTX_W    210
#define CTX_H    30

static struct canvas wall;
static uint32_t     *wall_px;
static int           scr_w, scr_h, wallpaper = 0;
static int           selected = -1;              /* desktop icon */
static int           start_open, ctx_open, ctx_x, ctx_y;
static int           mouse_x, mouse_y;
static enum desktop_exit exit_action;
static char          toast_text[64];
static uint64_t      toast_until;
static uint32_t      last_minute = 0xFFFFFFFF;
static struct rtc_time today;

/* ---- wallpapers --------------------------------------------------------------- */
static const char *const wall_names[] = { "Aurora", "Sunset", "Ocean", "Synthwave", "Slate" };
#define NWALL ((int)(sizeof wall_names / sizeof wall_names[0]))

static void wall_aurora(struct canvas *c)
{
    gfx_gradient(c, 0, 0, c->w, c->h, RGB(10, 14, 38), RGB(58, 24, 96));
    uint32_t seed = 12345;
    for (int i = 0; i < 220; i++) {                       /* stars */
        seed = seed * 1103515245 + 12345;
        int x = (int)(seed >> 8) % c->w, y = (int)((seed >> 4) % (unsigned)(c->h * 2 / 3));
        gfx_pixel(c, x, y, gfx_blend(RGB(10, 14, 38), 0xFFFFFF, 80 + (seed >> 24) % 170));
    }
    /* aurora ribbons: soft translucent discs along sine curves */
    static const uint32_t colors[] = { 0x3CF0B4, 0x5FD7E8, 0xB06CFF };
    for (int band = 0; band < 3; band++)
        for (int x = -60; x < c->w + 60; x += 6) {
            int y = c->h / 3 + band * 60 +
                    gfx_sin(x / 3 + band * 70) * 50 / 1024 + gfx_sin(x + band * 40) * 12 / 1024;
            gfx_fill_circle_alpha(c, x, y, 34 - band * 6, colors[band], 7);
        }
    for (int i = 0; i < 5; i++)                           /* glow at the bottom */
        gfx_fill_circle_alpha(c, c->w * (i + 1) / 6, c->h + 120, 260, 0x8040C0, 14);
}

static void ridge(struct canvas *c, int base, int amp1, int f1, int amp2, int f2, uint32_t col)
{
    for (int x = 0; x < c->w; x++) {
        int y = base + gfx_sin(x * f1 / 10) * amp1 / 1024 + gfx_sin(x * f2 / 10 + 40) * amp2 / 1024;
        gfx_vline(c, x, y, c->h - y, col);
    }
}

static void wall_sunset(struct canvas *c)
{
    int horizon = c->h * 62 / 100;
    gfx_gradient(c, 0, 0, c->w, horizon, RGB(36, 22, 80), RGB(255, 140, 92));
    gfx_gradient(c, 0, horizon, c->w, c->h - horizon, RGB(255, 140, 92), RGB(60, 20, 70));
    int sx = c->w * 64 / 100, sy = horizon - 40, r = 110;
    for (int dy = -r; dy <= r; dy++) {                    /* a striped retro sun */
        if (dy > 10 && ((dy / 6) % 3) == 0)
            continue;
        int half = 0;
        while ((half + 1) * (half + 1) + dy * dy <= r * r)
            half++;
        gfx_hline(c, sx - half, sy + dy, 2 * half + 1,
                  gfx_mix(RGB(255, 236, 120), RGB(255, 90, 120), (unsigned)(dy + r), (unsigned)(2 * r)));
    }
    ridge(c, horizon + 20, 40, 3, 15, 11, RGB(120, 50, 110));
    ridge(c, horizon + 70, 30, 5, 12, 17, RGB(70, 30, 80));
    ridge(c, horizon + 130, 25, 7, 8, 23, RGB(36, 16, 50));
}

static void wall_ocean(struct canvas *c)
{
    gfx_gradient(c, 0, 0, c->w, c->h, RGB(150, 225, 235), RGB(10, 60, 120));
    gfx_fill_circle_alpha(c, c->w / 5, c->h / 6, 70, 0xFFFFFF, 120);
    gfx_fill_circle_alpha(c, c->w / 5, c->h / 6, 110, 0xFFFFFF, 30);
    static const uint32_t cols[] = { 0x7FD0E0, 0x3FA0D0, 0x2070B0, 0x104C90, 0x083470 };
    for (int layer = 0; layer < 5; layer++) {
        int base = c->h * 45 / 100 + layer * 70;
        for (int x = 0; x < c->w; x++) {
            int y = base + gfx_sin(x * (3 + layer) / 4 + layer * 50) * (14 + layer * 4) / 1024 +
                    gfx_sin(x * 2 + layer * 90) * 4 / 1024;
            gfx_fill_alpha(c, x, y, 1, c->h - y, cols[layer], 150);
            gfx_fill_alpha(c, x, y, 1, 2, 0xFFFFFF, 60);    /* foam */
        }
    }
}

static void wall_synthwave(struct canvas *c)
{
    int horizon = c->h / 2 + 40;
    gfx_gradient(c, 0, 0, c->w, horizon, RGB(14, 6, 40), RGB(140, 30, 120));
    gfx_fill(c, 0, horizon, c->w, c->h - horizon, RGB(18, 6, 36));
    int sx = c->w / 2, r = 140;
    for (int dy = -r; dy <= 0; dy++) {
        int half = 0;
        while ((half + 1) * (half + 1) + dy * dy <= r * r)
            half++;
        if (dy > -60 && ((-dy / 5) % 3) == 0)
            continue;
        gfx_hline(c, sx - half, horizon + dy, 2 * half + 1,
                  gfx_mix(RGB(255, 230, 90), RGB(255, 60, 160), (unsigned)(dy + r), (unsigned)r));
    }
    for (int k = 1; k < 24; k++) {                         /* perspective grid */
        int y = horizon + k * k * 2;
        if (y >= c->h)
            break;
        gfx_hline(c, 0, y, c->w, gfx_mix(RGB(90, 20, 120), RGB(255, 60, 200), (unsigned)k, 12));
    }
    for (int k = -20; k <= 20; k++)
        gfx_line(c, sx + k * 30, horizon, sx + k * 160, c->h, RGB(220, 50, 190));
    gfx_hline(c, 0, horizon, c->w, RGB(255, 120, 220));
}

static void wall_slate(struct canvas *c)
{
    gfx_gradient(c, 0, 0, c->w, c->h, RGB(52, 60, 78), RGB(24, 28, 38));
    for (int y = 0; y < c->h; y += 32)
        for (int x = (y / 32) % 2 * 16; x < c->w; x += 32)
            gfx_fill_alpha(c, x, y, 2, 2, 0xFFFFFF, 25);
    icon_draw(c, ICON_LOGO, c->w / 2 - 96, c->h / 2 - 140, 192);
    gfx_fill_alpha(c, 0, 0, c->w, c->h, RGB(40, 46, 60), 150);
}

void desktop_draw_wallpaper(struct canvas *c, int i)
{
    static void (*const draw[])(struct canvas *) = {
        wall_aurora, wall_sunset, wall_ocean, wall_synthwave, wall_slate };
    if (i >= 0 && i < NWALL)
        draw[i](c);
}

static void render_wallpaper(void)
{
    desktop_draw_wallpaper(&wall, wallpaper);
}

int         desktop_wallpaper(void)       { return wallpaper; }
int         desktop_wallpaper_count(void) { return NWALL; }
const char *desktop_wallpaper_name(int i) { return i >= 0 && i < NWALL ? wall_names[i] : "?"; }

void desktop_set_wallpaper(int i)
{
    wallpaper = ((i % NWALL) + NWALL) % NWALL;
    if (wall_px)
        render_wallpaper();
    wm_invalidate();
}

/* ---- set up ------------------------------------------------------------------------ */
int desktop_init(int w, int h)
{
    scr_w = w;
    scr_h = h;
    wall_px = kmalloc((size_t)w * (size_t)h * 4);
    if (!wall_px)
        return -1;
    canvas_init(&wall, wall_px, w, h, w);
    render_wallpaper();
    start_open = ctx_open = 0;
    selected = -1;
    exit_action = EXIT_TO_SHELL;
    last_minute = 0xFFFFFFFF;
    toast_until = 0;
    return 0;
}

void desktop_free(void)
{
    kfree(wall_px);
    wall_px = NULL;
}

enum desktop_exit desktop_exit_action(void) { return exit_action; }

void desktop_toast(const char *m)
{
    strncpy(toast_text, m, sizeof toast_text - 1);
    toast_text[sizeof toast_text - 1] = '\0';
    toast_until = timer_uptime_ms() + 2500;
}

/* ---- desktop icons --------------------------------------------------------------- */
static void icon_cell(int i, int *x, int *y)
{
    int per_col = (scr_h - WM_TASKBAR_H - 16) / CELL_H;
    *x = 12 + (i / per_col) * CELL_W;
    *y = 12 + (i % per_col) * CELL_H;
}

static int icon_at(int x, int y)
{
    for (int i = 0; i < app_count; i++) {
        int cx, cy;
        icon_cell(i, &cx, &cy);
        if (x >= cx && y >= cy && x < cx + CELL_W - 4 && y < cy + CELL_H - 4)
            return i;
    }
    return -1;
}

void desktop_draw_back(struct canvas *c)
{
    gfx_blit(c, 0, 0, &wall);
    int hover = (!start_open && !ctx_open) ? icon_at(mouse_x, mouse_y) : -1;
    for (int i = 0; i < app_count; i++) {
        int x, y;
        icon_cell(i, &x, &y);
        if (i == selected)
            gfx_round_rect(c, x, y, CELL_W - 4, CELL_H - 4, 8,
                           gfx_blend(gfx_get(c, x + 4, y + 4), ui.accent, 150));
        else if (i == hover)
            gfx_fill_alpha(c, x, y, CELL_W - 4, CELL_H - 4, 0xFFFFFF, 40);
        icon_draw(c, app_list[i].icon, x + (CELL_W - 4 - 48) / 2, y + 6, 48);
        const char *name = app_list[i].name;
        int tw = gfx_text_width(name);
        if (tw > CELL_W - 6) {                 /* two words? use the first */
            char shortname[16];
            int n = 0;
            while (name[n] && name[n] != ' ' && n < 15)
                shortname[n] = name[n], n++;
            shortname[n] = '\0';
            ui_text_shadow(c, x + (CELL_W - 4 - gfx_text_width(shortname)) / 2, y + 60,
                           shortname, 0xFFFFFF);
        } else {
            ui_text_shadow(c, x + (CELL_W - 4 - tw) / 2, y + 60, name, 0xFFFFFF);
        }
    }
}

/* ---- taskbar ---------------------------------------------------------------------------- */
static int taskbar_y(void) { return scr_h - WM_TASKBAR_H; }

static int task_button_w(int n)
{
    int avail = scr_w - START_W - 12 - 170;
    int w = n ? avail / n : 0;
    return w > 180 ? 180 : w;
}

static struct window *task_at(int x, int y)
{
    if (y < taskbar_y() + 4 || y >= scr_h - 4)
        return NULL;
    int n = wm_window_count(), bw = task_button_w(n);
    for (int i = 0; i < n; i++) {
        int bx = START_W + 12 + i * bw;
        if (x >= bx && x < bx + bw - 4)
            return wm_window_at(i);
    }
    return NULL;
}

static void draw_taskbar(struct canvas *c)
{
    int y0 = taskbar_y();
    gfx_fill_alpha(c, 0, y0, scr_w, WM_TASKBAR_H, RGB(12, 15, 26), 215);
    gfx_fill_alpha(c, 0, y0, scr_w, 1, 0xFFFFFF, 40);

    /* start button */
    int hover = mouse_y >= y0 && mouse_x < START_W + 6;
    if (start_open || hover)
        gfx_round_rect(c, 6, y0 + 5, START_W - 6, WM_TASKBAR_H - 10, 8,
                       start_open ? ui.accent : gfx_blend(RGB(12, 15, 26), 0xFFFFFF, 50));
    icon_draw(c, ICON_LOGO, 14, y0 + 10, 24);
    gfx_text_bold(c, 46, y0 + 14, "Paul", 0xFFFFFF);

    /* one button per window */
    struct window *top = wm_focused();
    int n = wm_window_count(), bw = task_button_w(n);
    for (int i = 0; i < n; i++) {
        struct window *w = wm_window_at(i);
        int bx = START_W + 12 + i * bw;
        int active = w == top, over = task_at(mouse_x, mouse_y) == w;
        unsigned a = active ? 70 : over ? 45 : 22;
        gfx_set_clip(c, bx, y0 + 5, bw - 4, WM_TASKBAR_H - 10);
        gfx_round_rect(c, bx, y0 + 5, bw - 4, WM_TASKBAR_H - 10, 6,
                       gfx_blend(RGB(12, 15, 26), 0xFFFFFF, a));
        if (active)
            gfx_round_rect(c, bx + (bw - 4) / 2 - 12, y0 + WM_TASKBAR_H - 8, 24, 3, 1, ui.accent_light);
        icon_draw(c, w->icon, bx + 8, y0 + 14, 16);
        ui_text_clipped(c, bx + 30, y0 + 14, bw - 40, w->title,
                        (w->flags & WIN_MINIMIZED) ? RGB(150, 156, 170) : 0xFFFFFF);
        gfx_reset_clip(c);
    }

    /* the clock */
    unsigned h, m, s;
    char line[32];
    statusbar_time_of_day(&h, &m, &s);
    ksnprintf(line, sizeof line, "%02u:%02u", h, m);
    gfx_text_bold(c, scr_w - 16 - gfx_text_width(line), y0 + 5, line, 0xFFFFFF);
    ksnprintf(line, sizeof line, "%.3s %u %.3s %u",
              weekday_name(day_of_week(today.year, today.month, today.day)),
              today.day, month_name(today.month), today.year);
    gfx_text(c, scr_w - 14 - gfx_text_width(line), y0 + 22, line, RGB(180, 188, 205));
}

/* ---- start menu --------------------------------------------------------------------------- */
#define MENU_HEADER 76
#define MENU_FOOTER 56
static int menu_h(void) { return MENU_HEADER + app_count * ITEM_H + MENU_FOOTER + 8; }
static int menu_x(void) { return 6; }
static int menu_y(void) { return taskbar_y() - menu_h() - 6; }

static int menu_item_at(int x, int y)
{
    int mx = menu_x(), my = menu_y() + MENU_HEADER;
    if (x < mx + 6 || x >= mx + MENU_W - 6 || y < my)
        return -1;
    int i = (y - my) / ITEM_H;
    return i < app_count ? i : -1;
}

/* footer buttons: 0 = text mode, 1 = restart, 2 = shut down */
static int footer_at(int x, int y)
{
    int fy = menu_y() + menu_h() - MENU_FOOTER;
    if (y < fy + 10 || y >= fy + 46 || x < menu_x() + 10)
        return -1;
    int i = (x - menu_x() - 10) / FOOT_W;
    return i < 3 ? i : -1;
}

static void draw_start_menu(struct canvas *c)
{
    int x = menu_x(), y = menu_y(), h = menu_h();
    gfx_shadow(c, x, y, MENU_W, h, 16);
    gfx_round_rect(c, x, y, MENU_W, h, 10, ui.dark ? RGB(10, 12, 18) : RGB(170, 176, 190));
    gfx_round_rect(c, x + 1, y + 1, MENU_W - 2, h - 2, 9, ui.win_bg);
    gfx_set_clip(c, x + 1, y + 1, MENU_W - 2, MENU_HEADER - 1);
    gfx_round_gradient(c, x + 1, y + 1, MENU_W - 2, MENU_HEADER + 10, 9, ui.accent_light, ui.accent_dark);
    gfx_reset_clip(c);
    icon_draw(c, ICON_LOGO, x + 16, y + 16, 44);
    gfx_text_scaled(c, x + 72, y + 14, "Paul OS", 0xFFFFFF, 2);
    gfx_text(c, x + 74, y + 48, "paul@os  -  v" PAULOS_VERSION, RGB(220, 230, 255));

    int hover = menu_item_at(mouse_x, mouse_y);
    for (int i = 0; i < app_count; i++) {
        int iy = y + MENU_HEADER + i * ITEM_H;
        if (i == hover)
            gfx_round_rect(c, x + 6, iy + 2, MENU_W - 12, ITEM_H - 4, 6, ui.selection);
        icon_draw(c, app_list[i].icon, x + 14, iy + 6, 32);
        gfx_text_bold(c, x + 58, iy + 5, app_list[i].name, ui.text);
        gfx_text(c, x + 58, iy + 22, app_list[i].desc, ui.text_dim);
    }

    int fy = y + h - MENU_FOOTER;
    gfx_hline(c, x + 1, fy, MENU_W - 2, ui.dark ? RGB(50, 56, 72) : RGB(222, 226, 234));
    static const char *const labels[] = { "Terminal", "Restart", "Shut down" };
    static const enum icon_id icons[] = { ICON_EXIT, ICON_LOGO, ICON_POWER };
    int fh = footer_at(mouse_x, mouse_y);
    for (int i = 0; i < 3; i++) {
        int bx = x + 10 + i * FOOT_W;
        if (fh == i)
            gfx_round_rect(c, bx, fy + 10, FOOT_W - 4, 36, 6, ui.selection);
        icon_draw(c, icons[i], bx + 6, fy + 18, 20);
        gfx_text(c, bx + 30, fy + 20, labels[i], ui.text);
    }
}

/* ---- context menu ------------------------------------------------------------------------- */
static const char *ctx_label(int i)
{
    static const char *const items[] = { "Open Terminal", "New note", "Next wallpaper",
                                         NULL, "About Paul OS" };
    if (i == 3)
        return ui.dark ? "Light mode" : "Dark mode";
    return items[i];
}
#define CTX_ITEMS 5

static int ctx_item_at(int x, int y)
{
    if (x < ctx_x || x >= ctx_x + CTX_W || y < ctx_y + 4)
        return -1;
    int i = (y - ctx_y - 4) / CTX_H;
    return i < CTX_ITEMS ? i : -1;
}

static void draw_ctx(struct canvas *c)
{
    int h = CTX_ITEMS * CTX_H + 8;
    gfx_shadow(c, ctx_x, ctx_y, CTX_W, h, 10);
    gfx_round_rect(c, ctx_x, ctx_y, CTX_W, h, 8, ui.dark ? RGB(10, 12, 18) : RGB(170, 176, 190));
    gfx_round_rect(c, ctx_x + 1, ctx_y + 1, CTX_W - 2, h - 2, 7, ui.panel);
    int hover = ctx_item_at(mouse_x, mouse_y);
    for (int i = 0; i < CTX_ITEMS; i++) {
        int iy = ctx_y + 4 + i * CTX_H;
        if (i == hover)
            gfx_round_rect(c, ctx_x + 4, iy, CTX_W - 8, CTX_H, 5, ui.accent);
        gfx_text(c, ctx_x + 16, iy + 7, ctx_label(i), i == hover ? 0xFFFFFF : ui.text);
    }
}

static void ctx_run(int i)
{
    switch (i) {
    case 0: app_launch(app_find("terminal")); break;
    case 1: app_launch(app_find("notepad"));  break;
    case 2: desktop_set_wallpaper(wallpaper + 1);
            desktop_toast(wall_names[wallpaper]); break;
    case 3: ui_set_dark(!ui.dark); break;
    case 4: app_launch(app_find("about"));    break;
    }
}

/* ---- the overlay: taskbar + menus + toast ------------------------------------------------- */
void desktop_draw_front(struct canvas *c)
{
    draw_taskbar(c);
    if (start_open)
        draw_start_menu(c);
    if (ctx_open)
        draw_ctx(c);
    if (toast_until && timer_uptime_ms() < toast_until) {
        int w = gfx_text_width(toast_text) + 40, h = 40;
        int x = scr_w - w - 16, y = taskbar_y() - h - 16;
        gfx_shadow(c, x, y, w, h, 10);
        gfx_round_rect(c, x, y, w, h, 10, RGB(30, 34, 46));
        gfx_fill_circle(c, x + 16, y + h / 2, 4, ui.accent_light);
        gfx_text(c, x + 28, y + 12, toast_text, 0xFFFFFF);
    }
}

int desktop_overlay_mouse(const struct mouse_event *ev)
{
    mouse_x = ev->x;
    mouse_y = ev->y;
    int left = ev->pressed & MOUSE_LEFT;

    if (start_open) {
        int inside = ev->x >= menu_x() && ev->x < menu_x() + MENU_W &&
                     ev->y >= menu_y() && ev->y < menu_y() + menu_h();
        if (inside) {
            if (left) {
                int i = menu_item_at(ev->x, ev->y), f = footer_at(ev->x, ev->y);
                if (i >= 0) {
                    start_open = 0;
                    app_launch(&app_list[i]);
                } else if (f >= 0) {
                    start_open = 0;
                    exit_action = (enum desktop_exit)f;
                    wm_quit();
                }
            }
            return 1;
        }
        if (ev->pressed && !(ev->y >= taskbar_y() && ev->x < START_W + 6)) {
            start_open = 0;                    /* a click elsewhere closes it */
            return 1;
        }
    }
    if (ctx_open) {
        int i = ctx_item_at(ev->x, ev->y);
        if (ev->pressed) {
            ctx_open = 0;
            if (i >= 0 && left)
                ctx_run(i);
            return 1;
        }
        if (i >= 0)
            return 1;
    }
    if (ev->y >= taskbar_y()) {
        if (left) {
            if (ev->x < START_W + 6) {
                start_open = !start_open;
            } else {
                struct window *w = task_at(ev->x, ev->y);
                if (w && w == wm_focused())
                    w->flags |= WIN_MINIMIZED;     /* click the active one: hide */
                else if (w)
                    wm_focus(w);
            }
        }
        return 1;
    }
    return 0;
}

void desktop_mouse(const struct mouse_event *ev, int dbl)
{
    int i = icon_at(ev->x, ev->y);
    if (ev->pressed & MOUSE_LEFT) {
        selected = i;
        if (i >= 0 && dbl)
            app_launch(&app_list[i]);
    } else if (ev->pressed & MOUSE_RIGHT) {
        ctx_open = 1;
        ctx_x = ev->x;
        ctx_y = ev->y;
        if (ctx_x + CTX_W > scr_w) ctx_x = scr_w - CTX_W;
        if (ctx_y + CTX_ITEMS * CTX_H + 8 > taskbar_y())
            ctx_y = taskbar_y() - CTX_ITEMS * CTX_H - 8;
    }
}

int desktop_key(int key)
{
    if (key == 27 && (start_open || ctx_open)) {
        start_open = ctx_open = 0;
        return 1;
    }
    return 0;
}

int desktop_tick(uint64_t now)
{
    uint32_t minute = statusbar_seconds() / 60;
    int changed = 0;
    if (minute != last_minute) {
        last_minute = minute;
        rtc_read(&today);
        changed = 1;
    }
    if (toast_until && now >= toast_until) {
        toast_until = 0;
        changed = 1;
    }
    return changed;
}

int desktop_cursor(int x, int y, enum cursor_shape *shape)
{
    if ((start_open && (menu_item_at(x, y) >= 0 || footer_at(x, y) >= 0)) ||
        (ctx_open && ctx_item_at(x, y) >= 0) ||
        (y >= taskbar_y() && (x < START_W + 6 || task_at(x, y)))) {
        *shape = CURSOR_HAND;
        return 1;
    }
    return 0;
}
