/* src/gui/wm.c - the window manager (Day 37). See wm.h.
 *
 * THE LOOP, about 50 times a second:
 *   1. mouse events  -> drag / resize / title buttons / the app / desktop
 *   2. keys          -> desktop menus (Esc) or the focused window
 *   3. ticks         -> apps that animate (clock, games, monitors)
 *   4. if anything changed: draw the whole scene into the back buffer
 *      (wallpaper, windows bottom to top, taskbar, menus), present it
 *   5. move the pointer (cheap: only its 16x20 pixels)
 *   6. HLT until the next interrupt - an idle desktop uses no CPU
 *
 * The STACK is an array of windows, [0] at the bottom; the focused window
 * is the top visible one. Clicking a window moves it to the top. */
#include "console.h"
#include "cpu.h"
#include "desktop.h"
#include "format.h"
#include "heap.h"
#include "input.h"
#include "irqflags.h"
#include "mouse.h"
#include "screen.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "wm.h"

#define WIN_CLOSING 0x80
#define BTN_W       40
#define GRIP        14

enum { BTN_NONE, BTN_CLOSE, BTN_MAX, BTN_MIN };
enum drag_mode { DRAG_NONE, DRAG_MOVE, DRAG_RESIZE, DRAG_BUTTON, DRAG_CONTENT };

static struct window *stack[WM_MAX_WINDOWS];
static int            count, running, dirty, scr_w, scr_h, opened;
static int            mouse_x, mouse_y;
static uint64_t       frames;

static struct {
    enum drag_mode mode;
    struct window *win;
    int            off_x, off_y, button;
} drag;

static struct {
    uint64_t ms;
    int      x, y;
    void    *target;
} last_click;

static char desktop_target;              /* "the desktop", for double-clicks */

/* CPU load: the share of time NOT spent halted, measured with the TSC
 * around the HLT at the end of every frame. */
static uint64_t idle_cycles, window_start;
static unsigned load_percent;

unsigned wm_cpu_load(void) { return load_percent; }

static void measured_halt(void)
{
    uint64_t t0 = rdtsc();
    sti_hlt();
    uint64_t t1 = rdtsc();
    idle_cycles += t1 - t0;
    if (t1 - window_start >= 500ull * 1000 * cpu_mhz() || cpu_mhz() == 0) {
        uint64_t total = t1 - window_start;
        load_percent = total ? (unsigned)(100 - idle_cycles * 100 / total) : 0;
        if (load_percent > 100)
            load_percent = 0;
        window_start = t1;
        idle_cycles = 0;
    }
}

/* ---- the stack ------------------------------------------------------------- */
static int visible(const struct window *w)
{
    return !(w->flags & (WIN_MINIMIZED | WIN_CLOSING));
}

static int index_of(const struct window *w)
{
    for (int i = 0; i < count; i++)
        if (stack[i] == w)
            return i;
    return -1;
}

struct window *wm_focused(void)
{
    for (int i = count - 1; i >= 0; i--)
        if (visible(stack[i]))
            return stack[i];
    return NULL;
}

void wm_focus(struct window *w)
{
    int i = index_of(w);
    if (i < 0)
        return;
    for (; i < count - 1; i++)
        stack[i] = stack[i + 1];
    stack[count - 1] = w;
    w->flags &= ~WIN_MINIMIZED;
    dirty = 1;
}

struct window *wm_find(const char *app)
{
    for (int i = count - 1; i >= 0; i--)
        if (!(stack[i]->flags & WIN_CLOSING) && stack[i]->app && strcmp(stack[i]->app, app) == 0)
            return stack[i];
    return NULL;
}

int wm_window_count(void)
{
    int n = 0;
    for (int i = 0; i < count; i++)
        n += !(stack[i]->flags & WIN_CLOSING);
    return n;
}

struct window *wm_window_at(int i)
{
    for (int k = 0; k < count; k++)
        if (!(stack[k]->flags & WIN_CLOSING) && i-- == 0)
            return stack[k];
    return NULL;
}

struct window *wm_open(const char *app, const char *title, enum icon_id icon, int cw, int ch)
{
    if (count == WM_MAX_WINDOWS) {
        wm_toast("Too many windows open");
        return NULL;
    }
    struct window *w = kcalloc(1, sizeof *w);
    if (!w)
        return NULL;
    w->app = app;
    w->icon = icon;
    strncpy(w->title, title, sizeof w->title - 1);
    w->w = cw + 2;
    w->h = ch + WM_TITLE_H + 1;
    if (w->w > scr_w) w->w = scr_w;
    if (w->h > scr_h - WM_TASKBAR_H) w->h = scr_h - WM_TASKBAR_H;
    int step = (opened++ % 6) * 28;                       /* a cascade */
    w->x = (scr_w - w->w) / 2 - 70 + step;
    w->y = (scr_h - WM_TASKBAR_H - w->h) / 2 - 50 + step;
    if (w->x < 0) w->x = 0;
    if (w->y < 0) w->y = 0;
    if (w->x + w->w > scr_w) w->x = scr_w - w->w;
    if (w->y + w->h > scr_h - WM_TASKBAR_H) w->y = scr_h - WM_TASKBAR_H - w->h;
    w->min_w = 220;
    w->min_h = 140;
    stack[count++] = w;
    dirty = 1;
    return w;
}

/* Closing is DEFERRED: an app may close its own window from inside one of
 * its callbacks, and the loop may still be holding the pointer. The
 * window is freed at the end of the frame, in reap(). */
void wm_close(struct window *w)
{
    if (w && index_of(w) >= 0)
        w->flags |= WIN_CLOSING;
    dirty = 1;
}

static void reap(void)
{
    for (int i = 0; i < count; i++) {
        struct window *w = stack[i];
        if (!(w->flags & WIN_CLOSING))
            continue;
        if (w->close)
            w->close(w);
        if (drag.win == w)
            drag.mode = DRAG_NONE, drag.win = NULL;
        for (int k = i; k < count - 1; k++)
            stack[k] = stack[k + 1];
        count--;
        i--;
        kfree(w);
    }
}

void wm_set_title(struct window *w, const char *title)
{
    strncpy(w->title, title, sizeof w->title - 1);
    w->title[sizeof w->title - 1] = '\0';
    dirty = 1;
}

void wm_content(const struct window *w, struct rect *r)
{
    r->x = w->x + 1;
    r->y = w->y + WM_TITLE_H;
    r->w = w->w - 2;
    r->h = w->h - WM_TITLE_H - 1;
}

void wm_mouse_pos(const struct window *w, int *x, int *y)
{
    struct rect r;
    wm_content(w, &r);
    *x = mouse_x - r.x;
    *y = mouse_y - r.y;
}

void wm_invalidate(void)      { dirty = 1; }
void wm_toast(const char *m)  { desktop_toast(m); dirty = 1; }
int  wm_screen_w(void)        { return scr_w; }
int  wm_screen_h(void)        { return scr_h; }
uint64_t wm_frame_count(void) { return frames; }
void wm_quit(void)            { running = 0; }
int  wm_running(void)         { return running; }

/* ---- geometry ----------------------------------------------------------------- */
static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static struct window *window_at(int x, int y)
{
    for (int i = count - 1; i >= 0; i--)
        if (visible(stack[i]) && inside(x, y, stack[i]->x, stack[i]->y, stack[i]->w, stack[i]->h))
            return stack[i];
    return NULL;
}

static int in_content(const struct window *w, int x, int y)
{
    struct rect r;
    wm_content(w, &r);
    return inside(x, y, r.x, r.y, r.w, r.h);
}

/* Title-bar buttons, right to left: close, maximize (if resizable), minimize. */
static int title_button_at(const struct window *w, int x, int y)
{
    if (y < w->y || y >= w->y + WM_TITLE_H)
        return BTN_NONE;
    int slot = (w->x + w->w - 1 - x) / BTN_W;
    if (x >= w->x + w->w - 1 || slot > 2)
        return BTN_NONE;
    if (slot == 0)
        return BTN_CLOSE;
    if (w->flags & WIN_RESIZABLE)
        return slot == 1 ? BTN_MAX : BTN_MIN;
    return slot == 1 ? BTN_MIN : BTN_NONE;
}

static int in_grip(const struct window *w, int x, int y)
{
    return (w->flags & WIN_RESIZABLE) && !(w->flags & WIN_MAXIMIZED) &&
           x >= w->x + w->w - GRIP && y >= w->y + w->h - GRIP;
}

static void toggle_maximize(struct window *w)
{
    if (w->flags & WIN_MAXIMIZED) {
        w->x = w->restore.x; w->y = w->restore.y;
        w->w = w->restore.w; w->h = w->restore.h;
        w->flags &= ~WIN_MAXIMIZED;
    } else {
        w->restore.x = w->x; w->restore.y = w->y;
        w->restore.w = w->w; w->restore.h = w->h;
        w->x = 0; w->y = 0;
        w->w = scr_w; w->h = scr_h - WM_TASKBAR_H;
        w->flags |= WIN_MAXIMIZED;
    }
    dirty = 1;
}

static void press_button(struct window *w, int b)
{
    if (b == BTN_CLOSE)
        wm_close(w);
    else if (b == BTN_MAX)
        toggle_maximize(w);
    else if (b == BTN_MIN)
        w->flags |= WIN_MINIMIZED;
    dirty = 1;
}

/* ---- drawing ------------------------------------------------------------------- */
static void draw_button_glyph(struct canvas *c, int b, int x, int y, uint32_t col)
{
    int cx = x + BTN_W / 2, cy = y + WM_TITLE_H / 2;
    if (b == BTN_CLOSE) {
        gfx_line(c, cx - 5, cy - 5, cx + 5, cy + 5, col);
        gfx_line(c, cx - 4, cy - 5, cx + 5, cy + 4, col);
        gfx_line(c, cx + 5, cy - 5, cx - 5, cy + 5, col);
        gfx_line(c, cx + 4, cy - 5, cx - 5, cy + 4, col);
    } else if (b == BTN_MAX) {
        gfx_rect(c, cx - 5, cy - 5, 10, 10, col);
        gfx_hline(c, cx - 5, cy - 4, 10, col);
    } else {
        gfx_fill(c, cx - 5, cy, 11, 2, col);
    }
}

static void draw_window(struct canvas *c, struct window *w, int focused)
{
    int maxed = w->flags & WIN_MAXIMIZED;
    if (!maxed)
        gfx_shadow(c, w->x, w->y, w->w, w->h, focused ? 16 : 9);
    uint32_t border = focused ? ui.accent_dark : ui.border;
    int r = maxed ? 0 : 8;
    gfx_round_rect(c, w->x, w->y, w->w, WM_TITLE_H + 12, r, border);
    gfx_fill(c, w->x, w->y + 12, w->w, w->h - 12, border);

    /* the title bar: a gradient, cut to rounded top corners */
    gfx_set_clip(c, w->x + 1, w->y + 1, w->w - 2, WM_TITLE_H - 1);
    gfx_round_gradient(c, w->x + 1, w->y + 1, w->w - 2, WM_TITLE_H + 12, r ? r - 1 : 0,
                       focused ? ui.accent_light : ui.title_top,
                       focused ? ui.accent : ui.title_bottom);
    uint32_t tcol = focused ? 0xFFFFFF : ui.title_text;
    icon_draw(c, w->icon, w->x + 10, w->y + 8, 16);
    int nbuttons = w->flags & WIN_RESIZABLE ? 3 : 2;
    gfx_set_clip(c, w->x + 1, w->y + 1, w->w - 2 - nbuttons * BTN_W - 4, WM_TITLE_H - 1);
    if (focused)
        gfx_text_bold(c, w->x + 34, w->y + 8, w->title, tcol);
    else
        gfx_text(c, w->x + 34, w->y + 8, w->title, tcol);
    gfx_reset_clip(c);

    for (int slot = 0; slot < nbuttons; slot++) {
        int b = slot == 0 ? BTN_CLOSE : (nbuttons == 3 && slot == 1) ? BTN_MAX : BTN_MIN;
        int bx = w->x + w->w - 1 - (slot + 1) * BTN_W, by = w->y;
        int hover = title_button_at(w, mouse_x, mouse_y) == b && window_at(mouse_x, mouse_y) == w;
        int down = hover && drag.mode == DRAG_BUTTON && drag.win == w && drag.button == b;
        uint32_t col = tcol;
        if (hover) {
            uint32_t bg = b == BTN_CLOSE ? RGB(232, 17, 35) : gfx_blend(0, 0xFFFFFF, 60);
            if (b == BTN_CLOSE) {
                if (slot == 0 && !maxed) {        /* keep the rounded corner */
                    gfx_set_clip(c, bx, by + 1, BTN_W, WM_TITLE_H - 1);
                    gfx_round_rect(c, bx - 10, by + 1, BTN_W + 10, WM_TITLE_H + 10, 7,
                                   down ? RGB(160, 10, 25) : bg);
                    gfx_reset_clip(c);
                } else {
                    gfx_fill(c, bx, by + 1, BTN_W, WM_TITLE_H - 1, down ? RGB(160, 10, 25) : bg);
                }
                col = 0xFFFFFF;
            } else {
                gfx_fill_alpha(c, bx, by + 1, BTN_W, WM_TITLE_H - 1, 0xFFFFFF, down ? 90 : 50);
            }
        }
        if (b == BTN_MAX && maxed) {               /* "restore": two windows */
            int cx = bx + BTN_W / 2, cy = by + WM_TITLE_H / 2;
            gfx_rect(c, cx - 3, cy - 6, 9, 9, col);
            gfx_fill(c, cx - 6, cy - 3, 9, 9, gfx_get(c, cx - 7, cy - 4));
            gfx_rect(c, cx - 6, cy - 3, 9, 9, col);
        } else {
            draw_button_glyph(c, b, bx, by, col);
        }
    }

    struct rect cr;
    wm_content(w, &cr);
    struct canvas sub;
    canvas_sub(&sub, c, cr.x, cr.y, cr.w, cr.h);
    gfx_fill(&sub, 0, 0, cr.w, cr.h, w->bg ? w->bg : ui.win_bg);
    if (w->paint)
        w->paint(w, &sub);

    if ((w->flags & WIN_RESIZABLE) && !maxed) {      /* the resize grip */
        for (int i = 0; i < 3; i++)
            for (int k = 0; k <= i; k++)
                gfx_fill(c, w->x + w->w - 5 - (i - k) * 4, w->y + w->h - 5 - k * 4, 2, 2,
                         ui.text_dim);
    }
}

static void redraw(void)
{
    struct canvas *c = screen_back();
    desktop_draw_back(c);
    struct window *top = wm_focused();
    for (int i = 0; i < count; i++)
        if (visible(stack[i]))
            draw_window(c, stack[i], stack[i] == top);
    desktop_draw_front(c);
    screen_present();
    frames++;
}

/* ---- input ---------------------------------------------------------------------- */
static int is_double_click(void *target, int x, int y)
{
    uint64_t now = timer_uptime_ms();
    int dx = x - last_click.x, dy = y - last_click.y;
    int dbl = last_click.target == target && now - last_click.ms < 450 &&
              dx > -6 && dx < 6 && dy > -6 && dy < 6;
    last_click.ms = dbl ? 0 : now;
    last_click.x = x;
    last_click.y = y;
    last_click.target = dbl ? NULL : target;
    return dbl;
}

static void send_mouse(struct window *w, const struct mouse_event *ev, int dbl)
{
    if (!w->mouse)
        return;
    struct rect r;
    wm_content(w, &r);
    struct wm_mouse m = { ev->x - r.x, ev->y - r.y, ev->buttons, ev->pressed,
                          ev->released, ev->wheel, dbl };
    w->mouse(w, &m);
    dirty = 1;
}

static void handle_mouse(const struct mouse_event *ev)
{
    mouse_x = ev->x;
    mouse_y = ev->y;
    dirty = 1;

    /* 1. a drag in progress gets everything until the button comes up */
    if (drag.mode != DRAG_NONE && drag.win) {
        struct window *w = drag.win;
        if (drag.mode == DRAG_MOVE) {
            w->x = ev->x - drag.off_x;
            w->y = ev->y - drag.off_y;
            if (w->y < 0) w->y = 0;
            if (w->y > scr_h - WM_TASKBAR_H - WM_TITLE_H) w->y = scr_h - WM_TASKBAR_H - WM_TITLE_H;
            if (w->x < 80 - w->w) w->x = 80 - w->w;
            if (w->x > scr_w - 80) w->x = scr_w - 80;
        } else if (drag.mode == DRAG_RESIZE) {
            int nw = ev->x + drag.off_x - w->x, nh = ev->y + drag.off_y - w->y;
            if (nw < w->min_w) nw = w->min_w;
            if (nh < w->min_h) nh = w->min_h;
            if (w->x + nw > scr_w) nw = scr_w - w->x;
            if (w->y + nh > scr_h - WM_TASKBAR_H) nh = scr_h - WM_TASKBAR_H - w->y;
            w->w = nw;
            w->h = nh;
        } else if (drag.mode == DRAG_CONTENT) {
            send_mouse(w, ev, 0);
        }
        if (ev->released & MOUSE_LEFT) {
            if (drag.mode == DRAG_BUTTON && title_button_at(w, ev->x, ev->y) == drag.button)
                press_button(w, drag.button);
            drag.mode = DRAG_NONE;
            drag.win = NULL;
        }
        return;
    }

    /* 2. the taskbar and open menus sit above every window */
    if (desktop_overlay_mouse(ev))
        return;

    struct window *w = window_at(ev->x, ev->y);
    if (ev->pressed) {
        int dbl = is_double_click(w ? (void *)w : (void *)&desktop_target, ev->x, ev->y);
        if (!w) {
            desktop_mouse(ev, dbl);
            return;
        }
        wm_focus(w);
        if (ev->pressed & MOUSE_LEFT) {
            int b = title_button_at(w, ev->x, ev->y);
            if (b != BTN_NONE) {
                drag.mode = DRAG_BUTTON;
                drag.win = w;
                drag.button = b;
                return;
            }
            if (ev->y < w->y + WM_TITLE_H) {
                if (dbl && (w->flags & WIN_RESIZABLE)) {
                    toggle_maximize(w);
                } else if (!(w->flags & WIN_MAXIMIZED)) {
                    drag.mode = DRAG_MOVE;
                    drag.win = w;
                    drag.off_x = ev->x - w->x;
                    drag.off_y = ev->y - w->y;
                }
                return;
            }
            if (in_grip(w, ev->x, ev->y)) {
                drag.mode = DRAG_RESIZE;
                drag.win = w;
                drag.off_x = w->x + w->w - ev->x;
                drag.off_y = w->y + w->h - ev->y;
                return;
            }
            if (in_content(w, ev->x, ev->y)) {     /* capture: the drag is the app's */
                drag.mode = DRAG_CONTENT;
                drag.win = w;
            }
        }
        if (in_content(w, ev->x, ev->y))
            send_mouse(w, ev, dbl);
        return;
    }
    if (w && in_content(w, ev->x, ev->y) && w == wm_focused())
        send_mouse(w, ev, 0);                 /* moves, wheel, right release */
    else if (w && ev->wheel && in_content(w, ev->x, ev->y))
        send_mouse(w, ev, 0);
}

static enum cursor_shape pointer_shape(void)
{
    if (drag.mode == DRAG_MOVE || drag.mode == DRAG_RESIZE)
        return CURSOR_MOVE;
    enum cursor_shape s;
    if (desktop_cursor(mouse_x, mouse_y, &s))
        return s;
    struct window *w = window_at(mouse_x, mouse_y);
    if (w && in_grip(w, mouse_x, mouse_y))
        return CURSOR_MOVE;
    if (w && in_content(w, mouse_x, mouse_y))
        return w->cursor;
    return CURSOR_ARROW;
}

/* ---- the loop ------------------------------------------------------------------- */
int wm_run(void (*startup)(void))
{
    if (screen_open(1024, 768) != 0)
        return -1;
    scr_w = screen_back()->w;
    scr_h = screen_back()->h;
    if (!ui.win_bg)
        ui_set_dark(0);
    if (desktop_init(scr_w, scr_h) != 0) {
        screen_close();
        return -1;
    }
    mouse_set_bounds(scr_w, scr_h);
    mouse_flush();
    mouse_x = scr_w / 2;
    mouse_y = scr_h / 2;
    while (input_trygetc() >= 0)
        ;
    running = dirty = 1;
    drag.mode = DRAG_NONE;
    if (startup)
        startup();

    while (running) {
        struct mouse_event ev;
        int n = 0;
        while (n++ < 64 && mouse_poll(&ev))
            handle_mouse(&ev);

        int k;
        while ((k = input_trygetc()) >= 0) {
            if (desktop_key(k)) {
                dirty = 1;
                continue;
            }
            struct window *f = wm_focused();
            if (f && f->key) {
                f->key(f, k);
                dirty = 1;
            }
        }

        /* Tick from a SNAPSHOT of the stack: a tick may open, focus or
         * close windows, which reorders the stack under our feet - walking
         * the live array could tick a window twice, or skip one. */
        uint64_t now = timer_uptime_ms();
        struct window *snap[WM_MAX_WINDOWS];
        int nsnap = count;
        memcpy(snap, stack, sizeof(snap[0]) * (size_t)count);
        for (int i = 0; i < nsnap; i++)
            if (snap[i]->tick && !(snap[i]->flags & WIN_CLOSING) && snap[i]->tick(snap[i], now))
                dirty = 1;
        if (desktop_tick(now))
            dirty = 1;
        reap();

        if (dirty) {
            dirty = 0;
            redraw();
        }
        screen_pointer(mouse_x, mouse_y, pointer_shape(), 1);
        if (running)
            measured_halt();
    }

    for (int i = 0; i < count; i++)
        stack[i]->flags |= WIN_CLOSING;
    reap();
    opened = 0;
    desktop_free();
    screen_close();
    mouse_flush();
    return 0;
}
