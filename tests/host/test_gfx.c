/* tests/host/test_gfx.c - the drawing library on Linux (Day 35). */
#include <stdio.h>
#include <string.h>
#include "gfx.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

#define W 64
#define H 48
#define PITCH 70                       /* rows longer than the width */
static uint32_t px[PITCH * H + 16];    /* + a guard area after the end */

static int count(uint32_t color)
{
    int n = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            n += px[y * PITCH + x] == color;
    return n;
}

static int guard_intact(void)          /* pixels outside the canvas untouched */
{
    for (int y = 0; y < H; y++)
        for (int x = W; x < PITCH; x++)
            if (px[y * PITCH + x] != 0xDEAD)
                return 0;
    for (int i = 0; i < 16; i++)
        if (px[PITCH * H + i] != 0xDEAD)
            return 0;
    return 1;
}

static void reset(struct canvas *c)
{
    for (int i = 0; i < PITCH * H + 16; i++)
        px[i] = 0xDEAD;
    canvas_init(c, px, W, H, PITCH);
    gfx_fill(c, 0, 0, W, H, 0);
}

/* A fake font: every glyph is a solid 8x16 block, except ' ' (empty). */
static uint8_t font[256 * 16];

int main(void)
{
    struct canvas c;
    reset(&c);
    CHECK(count(0) == W * H && guard_intact());

    /* colours */
    CHECK(RGB(0x12, 0x34, 0x56) == 0x123456);
    CHECK(gfx_blend(0x000000, 0xFFFFFF, 255) == 0xFFFFFF);
    CHECK(gfx_blend(0x000000, 0xFFFFFF, 0) == 0x000000);
    CHECK(gfx_blend(0x000000, 0xFFFFFF, 128) == 0x808080);
    CHECK(gfx_blend(0xFF0000, 0x0000FF, 51) == RGB(204, 0, 51));  /* 20% blue */
    CHECK(gfx_mix(0x000000, 0x0000FF, 1, 2) == 0x00007F);
    CHECK(gfx_lighten(0x10F005, 20) == RGB(0x24, 0xFF, 0x19));
    CHECK(gfx_lighten(0x101010, -40) == 0x000000);

    /* rectangles and clipping */
    gfx_fill(&c, 10, 10, 5, 4, 0xFF);
    CHECK(count(0xFF) == 20 && gfx_get(&c, 10, 10) == 0xFF && gfx_get(&c, 15, 10) == 0);
    gfx_fill(&c, -10, -10, 1000, 1000, 0xAB);                /* way too big */
    CHECK(count(0xAB) == W * H && guard_intact());
    reset(&c);
    gfx_fill(&c, W - 2, H - 2, 10, 10, 0xCC);                /* off the corner */
    CHECK(count(0xCC) == 4 && guard_intact());
    gfx_fill(&c, 5, 5, 0, 3, 0xEE);                           /* empty */
    gfx_fill(&c, 5, 5, -3, 3, 0xEE);
    CHECK(count(0xEE) == 0);
    gfx_set_clip(&c, 20, 20, 10, 10);
    gfx_fill(&c, 0, 0, W, H, 0x11);
    CHECK(count(0x11) == 100 && gfx_get(&c, 19, 20) != 0x11 && gfx_get(&c, 29, 29) == 0x11);
    gfx_reset_clip(&c);
    gfx_set_clip(&c, 60, 40, 100, 100);                       /* clip clamps to canvas */
    CHECK(c.clip.w == 4 && c.clip.h == 8);
    gfx_reset_clip(&c);
    reset(&c);
    gfx_rect(&c, 0, 0, 10, 5, 0x22);
    CHECK(count(0x22) == 2 * 10 + 2 * 3 && gfx_get(&c, 5, 2) == 0);

    /* alpha fill */
    gfx_fill(&c, 0, 0, 4, 4, 0xFFFFFF);
    gfx_fill_alpha(&c, 0, 0, 2, 2, 0x000000, 128);
    CHECK(gfx_get(&c, 0, 0) == 0x7F7F7F && gfx_get(&c, 3, 3) == 0xFFFFFF);

    /* lines: both endpoints, the right number of pixels, any direction */
    reset(&c);
    gfx_line(&c, 2, 3, 20, 3, 0x33);
    CHECK(count(0x33) == 19 && gfx_get(&c, 2, 3) == 0x33 && gfx_get(&c, 20, 3) == 0x33);
    reset(&c);
    gfx_line(&c, 30, 30, 10, 10, 0x44);                       /* diagonal, backwards */
    CHECK(count(0x44) == 21 && gfx_get(&c, 20, 20) == 0x44);
    reset(&c);
    gfx_line(&c, 0, 0, 40, 10, 0x55);                         /* shallow */
    CHECK(count(0x55) == 41 && gfx_get(&c, 40, 10) == 0x55);
    gfx_line(&c, -50, -50, 200, 200, 0x66);                   /* clipped, no crash */
    CHECK(guard_intact());

    /* circles: symmetric, the right size, area close to pi r^2 */
    reset(&c);
    gfx_fill_circle(&c, 30, 24, 10, 0x77);
    /* exactly the points with dx^2+dy^2 <= r^2+r (the "+r" rounds small
     * circles nicely); about pi*(r^2+r) = 346 */
    int lattice = 0;
    for (int dy = -10; dy <= 10; dy++)
        for (int dx = -10; dx <= 10; dx++)
            lattice += dx * dx + dy * dy <= 110;
    CHECK(count(0x77) == lattice);
    CHECK(gfx_get(&c, 20, 24) == 0x77 && gfx_get(&c, 40, 24) == 0x77);
    CHECK(gfx_get(&c, 19, 24) == 0 && gfx_get(&c, 30, 13) == 0);
    int sym = 1;
    for (int dy = -10; dy <= 10; dy++)
        for (int dx = -10; dx <= 10; dx++)
            if (gfx_get(&c, 30 + dx, 24 + dy) != gfx_get(&c, 30 - dx, 24 - dy))
                sym = 0;
    CHECK(sym);
    reset(&c);
    gfx_circle(&c, 30, 24, 10, 0x88);
    CHECK(gfx_get(&c, 40, 24) == 0x88 && gfx_get(&c, 30, 14) == 0x88);
    CHECK(gfx_get(&c, 30, 24) == 0);                          /* hollow */
    gfx_fill_circle(&c, 0, 0, 30, 0x99);                      /* mostly off-canvas */
    CHECK(guard_intact());

    /* rounded rectangle: corners cut, edges full */
    reset(&c);
    gfx_round_rect(&c, 0, 0, 40, 20, 6, 0xAA);
    CHECK(gfx_get(&c, 0, 0) == 0 && gfx_get(&c, 39, 19) == 0);   /* corners empty */
    CHECK(gfx_get(&c, 20, 0) == 0xAA && gfx_get(&c, 0, 10) == 0xAA);
    CHECK(count(0xAA) < 40 * 20 && count(0xAA) > 40 * 20 - 4 * 36);
    reset(&c);
    gfx_round_rect_outline(&c, 0, 0, 40, 20, 6, 0xBB);
    CHECK(gfx_get(&c, 20, 10) == 0 && gfx_get(&c, 20, 0) == 0xBB && gfx_get(&c, 39, 10) == 0xBB);

    /* gradient: first and last rows are the end colours */
    reset(&c);
    gfx_gradient(&c, 0, 0, 10, 11, 0x000000, 0x0000FF);
    CHECK(gfx_get(&c, 5, 0) == 0 && gfx_get(&c, 5, 10) == 0xFF);
    CHECK((gfx_get(&c, 5, 5) & 0xFF) > 0x70 && (gfx_get(&c, 5, 5) & 0xFF) < 0x90);

    /* text */
    for (int ch = 0; ch < 256; ch++)
        if (ch != ' ')
            memset(font + ch * 16, 0xFF, 16);
    gfx_set_font(font);
    reset(&c);
    CHECK(gfx_text_width("abc") == 24 && gfx_text_width("ab\ncd") == 16);
    CHECK(gfx_text(&c, 0, 0, "a b", 0xCD) == 24);
    CHECK(count(0xCD) == 2 * 8 * 16);                         /* ' ' draws nothing */
    reset(&c);
    gfx_text_scaled(&c, 0, 0, "x", 0xDE, 2);
    CHECK(count(0xDE) == 16 * 32);
    gfx_text(&c, 60, 40, "clipped", 0xEF);
    CHECK(guard_intact());

    /* blit: copies with an offset, clipped */
    uint32_t spx[4 * 3];
    struct canvas src;
    canvas_init(&src, spx, 4, 3, 4);
    for (int i = 0; i < 12; i++)
        spx[i] = 0x100 + (uint32_t)i;
    reset(&c);
    gfx_blit(&c, 10, 20, &src);
    CHECK(gfx_get(&c, 10, 20) == 0x100 && gfx_get(&c, 13, 22) == 0x10B);
    gfx_blit(&c, -2, -1, &src);                               /* partly outside */
    CHECK(gfx_get(&c, 0, 0) == 0x100 + 4 + 2 && gfx_get(&c, 1, 1) == 0x100 + 8 + 3);
    gfx_blit(&c, W - 1, H - 1, &src);
    CHECK(gfx_get(&c, W - 1, H - 1) == 0x100 && guard_intact());

    /* trigonometry in integers */
    CHECK(gfx_sin(0) == 0 && gfx_sin(90) == 1024 && gfx_sin(270) == -1024);
    CHECK(gfx_cos(0) == 1024 && gfx_cos(180) == -1024 && gfx_cos(90) == 0);
    CHECK(gfx_sin(30) == 512 && gfx_sin(-30) == -512 && gfx_sin(390) == 512);
    CHECK(gfx_sin(150) == 512 && gfx_sin(210) == -512);

    /* sub-canvases: own origin, can't escape the parent or their size */
    reset(&c);
    struct canvas sub;
    canvas_sub(&sub, &c, 10, 5, 20, 10);
    gfx_fill(&sub, 0, 0, 1000, 1000, 0x5A);
    CHECK(count(0x5A) == 200 && gfx_get(&c, 10, 5) == 0x5A && gfx_get(&c, 29, 14) == 0x5A);
    CHECK(gfx_get(&c, 30, 5) == 0 && gfx_get(&sub, 0, 0) == 0x5A && gfx_get(&sub, 25, 0) == 0);
    reset(&c);
    canvas_sub(&sub, &c, -8, -4, 20, 10);                     /* hangs off top-left */
    gfx_fill(&sub, 0, 0, 20, 10, 0x5B);
    CHECK(count(0x5B) == 12 * 6 && guard_intact());
    gfx_set_clip(&sub, 0, 0, 20, 10);                         /* can't widen it */
    gfx_reset_clip(&sub);
    gfx_fill(&sub, -100, -100, 500, 500, 0x5C);
    CHECK(count(0x5C) == 12 * 6 && guard_intact());
    reset(&c);
    canvas_sub(&sub, &c, W - 4, H - 2, 30, 30);               /* hangs off bottom-right */
    gfx_text(&sub, 0, 0, "abc", 0x5D);
    CHECK(count(0x5D) == 4 * 2 && guard_intact());
    gfx_set_clip(&c, 0, 0, 10, 10);                           /* the parent's clip counts */
    canvas_sub(&sub, &c, 5, 5, 20, 20);
    gfx_fill(&sub, 0, 0, 20, 20, 0x5E);
    CHECK(count(0x5E) == 25);
    gfx_reset_clip(&c);

    printf("gfx: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
