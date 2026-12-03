/* src/gui/apps/calculator.c - a calculator (Day 39).
 *
 * The buttons only BUILD a text expression; the maths is the same
 * recursive-descent parser as the shell's `calc` (Day 32), so 2+3*4 is
 * 14, not 20, and brackets work. Whole numbers (64-bit); % is the
 * remainder. The keyboard works too. */
#include "apps.h"
#include "calc.h"
#include "format.h"
#include "heap.h"
#include "mouse.h"
#include "string.h"
#include "ui.h"
#include "wm.h"

#define W 312
#define H 464
#define BW 68
#define BH 56
#define GAP 8
#define GRID_Y 136

static const char *const keys[5][4] = {
    { "C", "(", ")", "/" },
    { "7", "8", "9", "*" },
    { "4", "5", "6", "-" },
    { "1", "2", "3", "+" },
    { "0", "%", "<", "=" },
};

struct calc {
    char expr[64];
    char result[64];
    char hex[40];
    int  error, done;
};

static void evaluate(struct calc *k)
{
    int64_t v;
    const char *err;
    int pos;
    if (!k->expr[0])
        return;
    if (calc_eval(k->expr, &v, &err, &pos) == 0) {
        ksnprintf(k->result, sizeof k->result, "%lld", (long long)v);
        ksnprintf(k->hex, sizeof k->hex, "hex %#llx", (unsigned long long)v);
        k->error = 0;
    } else {
        ksnprintf(k->result, sizeof k->result, "%s", err);
        k->hex[0] = '\0';
        k->error = 1;
    }
    k->done = 1;
}

static void press(struct calc *k, const char *key)
{
    size_t n = strlen(k->expr);
    if (strcmp(key, "C") == 0) {
        k->expr[0] = k->result[0] = k->hex[0] = '\0';
        k->done = k->error = 0;
    } else if (strcmp(key, "<") == 0) {
        if (n)
            k->expr[n - 1] = '\0';
        k->done = 0;
    } else if (strcmp(key, "=") == 0) {
        evaluate(k);
    } else if (n + 1 < sizeof k->expr) {
        if (k->done && !k->error && strchr("+-*/%", key[0])) {
            strcpy(k->expr, k->result);              /* keep going from the answer */
            n = strlen(k->expr);
        } else if (k->done) {
            k->expr[0] = '\0';
            n = 0;
        }
        k->done = 0;
        k->expr[n] = key[0];
        k->expr[n + 1] = '\0';
    }
}

static void paint(struct window *w, struct canvas *c)
{
    struct calc *k = w->data;
    /* the display */
    gfx_round_gradient(c, 12, 12, W - 24, 112, 10, RGB(40, 46, 62), RGB(24, 28, 40));
    ui_text_clipped(c, 26, 26, W - 52, k->expr[0] ? k->expr : "0", RGB(160, 170, 190));
    const char *big = k->done ? k->result : k->expr[0] ? k->expr : "0";
    int scale = gfx_text_width(big) * 3 <= W - 52 ? 3 : 2;
    if (gfx_text_width(big) * scale > W - 52)
        scale = 1;
    gfx_text_scaled(c, W - 26 - gfx_text_width(big) * scale, 54, big,
                    k->error ? RGB(255, 120, 120) : 0xFFFFFF, scale);
    if (k->done && k->hex[0])
        gfx_text(c, W - 26 - gfx_text_width(k->hex), 102, k->hex, RGB(126, 224, 138));

    for (int r = 0; r < 5; r++)
        for (int col = 0; col < 4; col++) {
            int x = 12 + col * (BW + GAP), y = GRID_Y + r * (BH + GAP);
            const char *key = keys[r][col];
            int op = col == 3 || r == 0, eq = key[0] == '=';
            int hover = ui_hover(w, x, y, BW, BH);
            uint32_t bg = eq ? ui.accent : op ? (ui.dark ? RGB(58, 64, 84) : RGB(226, 230, 240))
                                              : ui.panel;
            if (hover)
                bg = gfx_lighten(bg, ui.dark || eq ? 20 : -14);
            gfx_round_rect(c, x, y + 2, BW, BH, 10, gfx_lighten(bg, -30));
            gfx_round_rect(c, x, y, BW, BH, 10, bg);
            const char *label = key[0] == '<' ? "<-" : key;
            gfx_text_scaled(c, x + (BW - gfx_text_width(label) * 2) / 2, y + (BH - 32) / 2,
                            label, eq ? 0xFFFFFF : op ? ui.accent : ui.text, 2);
        }
}

static void mouse(struct window *w, const struct wm_mouse *m)
{
    if (!(m->pressed & MOUSE_LEFT))
        return;
    for (int r = 0; r < 5; r++)
        for (int col = 0; col < 4; col++)
            if (ui_hit(m, 12 + col * (BW + GAP), GRID_Y + r * (BH + GAP), BW, BH))
                press(w->data, keys[r][col]);
}

static void key(struct window *w, int k)
{
    char s[2] = { (char)k, 0 };
    if (k == '\n' || k == '\r' || k == '=')
        press(w->data, "=");
    else if (k == '\b' || k == 0x7F)
        press(w->data, "<");
    else if (k == 27 || k == 'c' || k == 'C')
        press(w->data, "C");
    else if ((k >= '0' && k <= '9') || (k > 0 && k < 0x80 && strchr("+-*/%()", k)))
        press(w->data, s);
}

static void on_close(struct window *w)
{
    kfree(w->data);
}

void calculator_open(void)
{
    struct calc *k = kcalloc(1, sizeof *k);
    if (!k)
        return;
    struct window *w = wm_open("calc", "Calculator", ICON_CALC, W, H);
    if (!w) {
        kfree(k);
        return;
    }
    w->data = k;
    w->paint = paint;
    w->mouse = mouse;
    w->key = key;
    w->close = on_close;
}
