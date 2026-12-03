/* src/gui/apps/sysmon.c - System Monitor (Day 38).
 *
 * Once a second it samples:
 *   CPU load      the share of time the desktop loop was NOT halted
 *                 (wm.c times every HLT with the TSC)
 *   memory        physical frames (pmm) and the kernel heap
 *   interrupts    how many of each IRQ arrived in the last second: move
 *                 the mouse and watch IRQ 12 jump
 * and keeps the last 60 samples for the graphs. */
#include "apps.h"
#include "format.h"
#include "heap.h"
#include "irq.h"
#include "pic.h"
#include "pmm.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "wm.h"

#define W 540
#define H 470
#define SAMPLES 60

struct sysmon {
    uint8_t  cpu[SAMPLES];               /* % */
    uint16_t irqs[SAMPLES];              /* all IRQs per second */
    int      count;
    uint32_t last_irq[16];
    unsigned rate[16];
    uint64_t last_sample;
    uint64_t last_frames;
    unsigned fps;
};

static void sample(struct sysmon *s, uint64_t now)
{
    memmove(s->cpu, s->cpu + 1, SAMPLES - 1);
    memmove(s->irqs, s->irqs + 1, (SAMPLES - 1) * sizeof s->irqs[0]);
    s->cpu[SAMPLES - 1] = (uint8_t)wm_cpu_load();
    unsigned total = 0;
    for (uint8_t i = 0; i < 16; i++) {
        uint32_t n = irq_count(i);
        s->rate[i] = s->count ? n - s->last_irq[i] : 0;
        s->last_irq[i] = n;
        total += s->rate[i];
    }
    s->irqs[SAMPLES - 1] = (uint16_t)(total > 65535 ? 65535 : total);
    uint64_t frames = wm_frame_count();
    s->fps = (unsigned)(frames - s->last_frames);
    s->last_frames = frames;
    if (s->count < SAMPLES)
        s->count++;
    s->last_sample = now;
}

/* An area graph of the last samples, newest on the right. */
static void graph(struct canvas *c, int x, int y, int w, int h, const uint16_t *v,
                  int n, unsigned max, uint32_t col)
{
    gfx_round_rect(c, x, y, w, h, 6, ui.dark ? RGB(22, 25, 34) : RGB(246, 248, 252));
    for (int g = 1; g < 4; g++)
        gfx_hline(c, x + 4, y + h * g / 4, w - 8, ui.dark ? RGB(45, 50, 66) : RGB(228, 232, 240));
    if (max == 0)
        max = 1;
    int px = -1, py = 0;
    for (int i = 0; i < n; i++) {
        int sx = x + 4 + (w - 8) * i / (SAMPLES - 1);
        int sy = y + h - 4 - (int)((h - 8) * (v[i] > max ? max : v[i]) / max);
        if (px >= 0) {
            for (int xx = px; xx <= sx; xx++) {           /* fill under the line */
                int yy = py + (sy - py) * (xx - px) / (sx - px ? sx - px : 1);
                gfx_fill_alpha(c, xx, yy, 1, y + h - 4 - yy, col, 60);
            }
            gfx_thick_line(c, px, py, sx, sy, 2, col);
        }
        px = sx;
        py = sy;
    }
}

static void paint(struct window *w, struct canvas *c)
{
    struct sysmon *s = w->data;
    char buf[80];
    int n = s->count;
    uint16_t cpu16[SAMPLES];
    for (int i = 0; i < SAMPLES; i++)
        cpu16[i] = s->cpu[i];

    /* CPU */
    ui_panel(c, 12, 12, W - 24, 140);
    icon_draw(c, ICON_MONITOR, 24, 22, 24);
    gfx_text_bold(c, 56, 26, "CPU load", ui.text);
    ksnprintf(buf, sizeof buf, "%u%%", n ? s->cpu[SAMPLES - 1] : 0);
    gfx_text_scaled(c, W - 40 - gfx_text_width(buf) * 2, 18, buf, ui.accent, 2);
    graph(c, 24, 56, W - 48, 86, cpu16 + SAMPLES - n, n, 100, ui.accent);

    /* memory */
    ui_panel(c, 12, 164, W - 24, 112);
    gfx_text_bold(c, 28, 176, "Memory", ui.text);
    uint32_t total = pmm_total_frames(), used = pmm_used_frames();
    ksnprintf(buf, sizeof buf, "physical  %u / %u MiB", (unsigned)(used / 256),
              (unsigned)(total / 256));
    gfx_text(c, 28, 200, buf, ui.text_dim);
    ui_progress(c, 260, 202, W - 300, 12, used, total, RGB(126, 200, 120));
    struct heap_stats hs;
    heap_get_stats(&hs);
    ksnprintf(buf, sizeof buf, "heap      %u / %u KiB", (unsigned)(hs.used_bytes / 1024),
              (unsigned)(hs.heap_bytes / 1024));
    gfx_text(c, 28, 224, buf, ui.text_dim);
    ui_progress(c, 260, 226, W - 300, 12, (unsigned)(hs.used_bytes / 1024),
                (unsigned)(hs.heap_bytes / 1024), RGB(255, 170, 70));
    ksnprintf(buf, sizeof buf, "%u heap blocks, largest free %u KiB", hs.blocks,
              (unsigned)(hs.largest_free / 1024));
    gfx_text(c, 28, 248, buf, ui.text_dim);

    /* interrupts */
    ui_panel(c, 12, 288, W - 24, 170);
    gfx_text_bold(c, 28, 300, "Interrupts per second", ui.text);
    static const struct { uint8_t irq; const char *name; uint32_t col; } lines[] = {
        { 0, "timer", 0x6C9EF8 }, { 1, "keyboard", 0xFFB86C },
        { 12, "mouse", 0x7EE08A }, { 4, "serial", 0xD58CFF },
    };
    for (unsigned i = 0; i < 4; i++) {
        int y = 326 + (int)i * 22;
        gfx_fill_circle(c, 34, y + 7, 5, lines[i].col);
        ksnprintf(buf, sizeof buf, "IRQ %-2u %-9s %4u", lines[i].irq, lines[i].name,
                  s->rate[lines[i].irq]);
        gfx_text(c, 46, y, buf, ui.text);
    }
    graph(c, 270, 322, W - 300, 92, s->irqs + SAMPLES - n, n, 400, RGB(126, 200, 120));
    uint64_t up = timer_uptime_ms() / 1000;
    ksnprintf(buf, sizeof buf, "uptime %u:%02u:%02u   %u frames/s   %d windows",
              (unsigned)(up / 3600), (unsigned)(up / 60 % 60), (unsigned)(up % 60), s->fps,
              wm_window_count());
    gfx_text(c, 28, 428, buf, ui.text_dim);
}

static int tick(struct window *w, uint64_t now)
{
    struct sysmon *s = w->data;
    if (now - s->last_sample >= 1000) {
        sample(s, now);
        return 1;
    }
    return 0;
}

static void on_close(struct window *w)
{
    kfree(w->data);
}

void sysmon_open(void)
{
    struct sysmon *s = kcalloc(1, sizeof *s);
    if (!s)
        return;
    struct window *w = wm_open("sysmon", "System Monitor", ICON_MONITOR, W, H);
    if (!w) {
        kfree(s);
        return;
    }
    s->last_frames = wm_frame_count();
    sample(s, timer_uptime_ms());
    w->data = s;
    w->paint = paint;
    w->tick = tick;
    w->close = on_close;
}
