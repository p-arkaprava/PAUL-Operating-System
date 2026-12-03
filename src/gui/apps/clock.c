/* src/gui/apps/clock.c - an analog clock (Day 37).
 *
 * A hand at angle a (clockwise from 12) ends at
 *     x = cx + sin(a) * length,   y = cy - cos(a) * length
 * (minus, because screen y grows DOWN). The hour hand moves 30 degrees
 * an hour PLUS half a degree a minute, so it creeps between the numbers. */
#include "apps.h"
#include "datetime.h"
#include "format.h"
#include "rtc.h"
#include "statusbar.h"
#include "ui.h"
#include "wm.h"

#define W 320
#define H 400
#define CX (W / 2)
#define CY 160
#define R  130

static void hand(struct canvas *c, int deg, int len, int width, uint32_t col)
{
    int x = CX + gfx_sin(deg) * len / 1024, y = CY - gfx_cos(deg) * len / 1024;
    int bx = CX - gfx_sin(deg) * len / 6 / 1024, by = CY + gfx_cos(deg) * len / 6 / 1024;
    gfx_thick_line(c, bx, by, x, y, width, col);
}

static void paint(struct window *w, struct canvas *c)
{
    (void)w;
    unsigned h, m, s;
    statusbar_time_of_day(&h, &m, &s);
    uint32_t face = ui.dark ? RGB(40, 45, 60) : 0xFFFFFF, ink = ui.text;

    gfx_fill_circle_alpha(c, CX, CY + 6, R + 8, 0, 40);           /* shadow */
    gfx_fill_circle(c, CX, CY, R + 6, ui.accent_dark);
    gfx_fill_circle(c, CX, CY, R, face);
    for (int i = 0; i < 60; i++) {
        int a = i * 6, outer = R - 8, inner = i % 5 ? R - 14 : R - 24;
        int x0 = CX + gfx_sin(a) * inner / 1024, y0 = CY - gfx_cos(a) * inner / 1024;
        int x1 = CX + gfx_sin(a) * outer / 1024, y1 = CY - gfx_cos(a) * outer / 1024;
        if (i % 5)
            gfx_line(c, x0, y0, x1, y1, ui.text_dim);
        else
            gfx_thick_line(c, x0, y0, x1, y1, 3, ink);
    }
    for (int n = 1; n <= 12; n++) {
        char num[4];
        ksnprintf(num, sizeof num, "%d", n);
        int rr = R - 42, a = n * 30;
        int x = CX + gfx_sin(a) * rr / 1024 - gfx_text_width(num) / 2;
        int y = CY - gfx_cos(a) * rr / 1024 - 8;
        gfx_text_bold(c, x, y, num, ink);
    }
    gfx_text(c, CX - gfx_text_width("PAUL OS") / 2, CY + 40, "PAUL OS", ui.text_dim);

    hand(c, (int)((h % 12) * 30 + m / 2), R - 62, 7, ink);
    hand(c, (int)(m * 6 + s / 10), R - 30, 5, ink);
    hand(c, (int)(s * 6), R - 20, 2, RGB(230, 70, 70));
    gfx_fill_circle(c, CX, CY, 7, RGB(230, 70, 70));
    gfx_fill_circle(c, CX, CY, 3, face);

    char line[48];
    ksnprintf(line, sizeof line, "%02u:%02u:%02u", h, m, s);
    gfx_text_scaled(c, CX - gfx_text_width(line), CY + R + 26, line, ink, 2);
    struct rtc_time t;
    rtc_read(&t);
    ksnprintf(line, sizeof line, "%s, %u %s %u", weekday_name(day_of_week(t.year, t.month, t.day)),
              t.day, month_name(t.month), t.year);
    ui_text_center(c, 0, CY + R + 68, W, line, ui.text_dim);
}

static int tick(struct window *w, uint64_t now)
{
    (void)now;
    uintptr_t s = statusbar_seconds() + 1;     /* +1: never 0, the initial value */
    if (s != (uintptr_t)w->data) {
        w->data = (void *)s;                    /* the last second we drew */
        return 1;
    }
    return 0;
}

void clock_open(void)
{
    struct window *w = wm_open("clock", "Clock", ICON_CLOCK, W, H);
    if (!w)
        return;
    w->paint = paint;
    w->tick = tick;
}
