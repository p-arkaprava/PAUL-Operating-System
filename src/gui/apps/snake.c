/* src/gui/apps/snake.c - Snake (Day 39).
 *
 * A game is a STATE plus a TICK. Every 120 ms (a bit less as you grow)
 * the snake moves one cell: a new head in front, the tail removed -
 * unless it just ate, then the tail stays and it is one cell longer.
 * The body is a RING BUFFER of cells: adding a head and dropping the
 * tail are both O(1), no shifting. Arrow keys queue a turn; reversing
 * straight into yourself is ignored. Only the focused window plays:
 * click elsewhere and the game pauses. */
#include "apps.h"
#include "format.h"
#include "heap.h"
#include "keymap.h"
#include "random.h"
#include "ui.h"
#include "wm.h"

#define COLS 24
#define ROWS 18
#define CELL 20
#define HEAD 40
#define W    (COLS * CELL)
#define H    (HEAD + ROWS * CELL)
#define MAXLEN (COLS * ROWS)

struct snake {
    uint8_t  x[MAXLEN], y[MAXLEN];
    int      head, len;              /* ring buffer: head index, length */
    int      dx, dy, next_dx, next_dy;
    int      apple_x, apple_y;
    int      score, over, started;
    uint64_t last_step;
};

static int best;

static int occupied(const struct snake *s, int x, int y)
{
    for (int i = 0; i < s->len; i++) {
        int k = (s->head - i + MAXLEN) % MAXLEN;
        if (s->x[k] == x && s->y[k] == y)
            return 1;
    }
    return 0;
}

static void place_apple(struct snake *s)
{
    do {
        s->apple_x = (int)(krandom() % COLS);
        s->apple_y = (int)(krandom() % ROWS);
    } while (occupied(s, s->apple_x, s->apple_y));
}

static void reset(struct snake *s)
{
    s->head = 2;
    s->len = 3;
    for (int i = 0; i < 3; i++) {
        s->x[i] = (uint8_t)(6 + i);
        s->y[i] = ROWS / 2;
    }
    s->dx = s->next_dx = 1;
    s->dy = s->next_dy = 0;
    s->score = 0;
    s->over = 0;
    place_apple(s);
}

static void step(struct snake *s)
{
    s->dx = s->next_dx;
    s->dy = s->next_dy;
    int nx = s->x[s->head] + s->dx, ny = s->y[s->head] + s->dy;
    int eat = nx == s->apple_x && ny == s->apple_y;
    /* moving onto the current tail is fine: it moves away this step */
    int tail = (s->head - s->len + 1 + MAXLEN) % MAXLEN;
    int hit_self = occupied(s, nx, ny) && !(nx == s->x[tail] && ny == s->y[tail] && !eat);
    if (nx < 0 || ny < 0 || nx >= COLS || ny >= ROWS || hit_self) {
        s->over = 1;
        if (s->score > best)
            best = s->score;
        return;
    }
    s->head = (s->head + 1) % MAXLEN;
    s->x[s->head] = (uint8_t)nx;
    s->y[s->head] = (uint8_t)ny;
    if (eat) {
        s->len++;
        s->score += 10;
        if (s->len < MAXLEN)
            place_apple(s);
    }
}

static void paint(struct window *w, struct canvas *c)
{
    struct snake *s = w->data;
    char buf[64];
    gfx_gradient(c, 0, 0, W, HEAD, RGB(30, 90, 55), RGB(20, 64, 40));
    icon_draw(c, ICON_SNAKE, 8, 6, 28);
    ksnprintf(buf, sizeof buf, "Score %d", s->score);
    gfx_text_bold(c, 46, 12, buf, 0xFFFFFF);
    ksnprintf(buf, sizeof buf, "Best %d", best > s->score ? best : s->score);
    gfx_text(c, W - 12 - gfx_text_width(buf), 12, buf, RGB(190, 240, 200));

    for (int y = 0; y < ROWS; y++)                     /* a checkerboard field */
        for (int x = 0; x < COLS; x++)
            gfx_fill(c, x * CELL, HEAD + y * CELL, CELL, CELL,
                     (x + y) % 2 ? RGB(170, 215, 81) : RGB(162, 209, 73));
    int ax = s->apple_x * CELL, ay = HEAD + s->apple_y * CELL;
    gfx_fill_circle(c, ax + 10, ay + 11, 7, RGB(231, 71, 29));
    gfx_fill_circle(c, ax + 8, ay + 9, 2, RGB(255, 160, 140));
    gfx_fill(c, ax + 10, ay + 1, 2, 4, RGB(100, 60, 30));

    for (int i = s->len - 1; i >= 0; i--) {
        int k = (s->head - i + MAXLEN) % MAXLEN;
        int x = s->x[k] * CELL, y = HEAD + s->y[k] * CELL;
        uint32_t col = gfx_mix(RGB(78, 124, 246), RGB(40, 80, 200), (unsigned)i,
                               (unsigned)(s->len > 1 ? s->len : 2));
        gfx_round_rect(c, x + 1, y + 1, CELL - 2, CELL - 2, 6, col);
        if (i == 0) {                                   /* eyes look ahead */
            int ex = x + 10 + s->dx * 4, ey = y + 10 + s->dy * 4;
            gfx_fill_circle(c, ex - s->dy * 4, ey - s->dx * 4, 3, 0xFFFFFF);
            gfx_fill_circle(c, ex + s->dy * 4, ey + s->dx * 4, 3, 0xFFFFFF);
            gfx_fill_circle(c, ex - s->dy * 4 + s->dx, ey - s->dx * 4 + s->dy, 1, 0);
            gfx_fill_circle(c, ex + s->dy * 4 + s->dx, ey + s->dx * 4 + s->dy, 1, 0);
        }
    }

    const char *msg = NULL, *sub = NULL;
    if (!s->started)
        msg = "Snake", sub = "Arrow keys to move. Press Space to start.";
    else if (s->over)
        msg = "Game over", sub = "Press Space to play again.";
    else if (wm_focused() != w)
        msg = "Paused", sub = "Click the window to continue.";
    if (msg) {
        gfx_fill_alpha(c, 0, HEAD, W, ROWS * CELL, 0, 120);
        gfx_text_scaled(c, (W - gfx_text_width(msg) * 3) / 2, HEAD + 120, msg, 0xFFFFFF, 3);
        ui_text_center(c, 0, HEAD + 190, W, sub, RGB(230, 236, 245));
    }
}

static void key(struct window *w, int k)
{
    struct snake *s = w->data;
    if (k == ' ' && (!s->started || s->over)) {
        reset(s);
        s->started = 1;
        return;
    }
    if (k == KEY_UP && s->dy == 0)    s->next_dx = 0,  s->next_dy = -1;
    if (k == KEY_DOWN && s->dy == 0)  s->next_dx = 0,  s->next_dy = 1;
    if (k == KEY_LEFT && s->dx == 0)  s->next_dx = -1, s->next_dy = 0;
    if (k == KEY_RIGHT && s->dx == 0) s->next_dx = 1,  s->next_dy = 0;
}

static int tick(struct window *w, uint64_t now)
{
    struct snake *s = w->data;
    int speed = 130 - s->len * 2;
    if (speed < 60)
        speed = 60;
    if (!s->started || s->over || wm_focused() != w || now - s->last_step < (uint64_t)speed)
        return 0;
    s->last_step = now;
    step(s);
    return 1;
}

static void on_close(struct window *w)
{
    kfree(w->data);
}

void snake_open(void)
{
    struct snake *s = kcalloc(1, sizeof *s);
    if (!s)
        return;
    struct window *w = wm_open("snake", "Snake", ICON_SNAKE, W, H);
    if (!w) {
        kfree(s);
        return;
    }
    reset(s);
    w->data = s;
    w->paint = paint;
    w->key = key;
    w->tick = tick;
    w->close = on_close;
}
