/* src/kernel/statusbar.c - the status line at the top of the screen.
 *
 *   Day 18: uptime and ticks, redrawn from the timer interrupt
 *   Day 29: moved out of kernel.c; colour segments, a wall clock and the
 *           theme name
 *
 * The WALL CLOCK: reading the CMOS RTC means polling slow I/O ports and
 * waiting for its "update in progress" flag, too slow for an interrupt
 * handler that runs 10 times a second. So we read the RTC ONCE, remember
 * the uptime at that moment, and from then on
 *     time of day = RTC time at boot + (uptime now - uptime then)
 * This is how real kernels keep time too: read a slow clock rarely,
 * count fast ticks in between. */
#include <stdint.h>
#include "format.h"
#include "rtc.h"
#include "statusbar.h"
#include "theme.h"
#include "timer.h"
#include "version.h"
#include "vga.h"

#define BAR_ATTR   vga_attr(VGA_COLOR_WHITE, VGA_COLOR_BLUE)
#define LABEL_ATTR vga_attr(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_CYAN)
#define CLOCK_ATTR vga_attr(VGA_COLOR_YELLOW, VGA_COLOR_BLUE)
#define DIM_ATTR   vga_attr(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLUE)

static uint32_t rtc_seconds_of_day;      /* RTC time when we read it       */
static uint64_t rtc_read_at_ms;          /* uptime when we read it         */
static int      clock_valid;

void statusbar_init(void)
{
    vga_reserve_status_line();
    vga_fill(0, 0, VGA_WIDTH, 1, ' ', BAR_ATTR);
    vga_write_at(0, 0, " \x04 Paul OS " PAULOS_VERSION " ", LABEL_ATTR);
}

void statusbar_time_of_day(unsigned *h, unsigned *m, unsigned *s)
{
    uint32_t sod = 0;
    if (clock_valid)
        sod = (uint32_t)((rtc_seconds_of_day +
                          (timer_uptime_ms() - rtc_read_at_ms) / 1000) % 86400);
    *h = sod / 3600;
    *m = sod / 60 % 60;
    *s = sod % 60;
}

uint32_t statusbar_seconds(void)
{
    unsigned h, m, s;
    statusbar_time_of_day(&h, &m, &s);
    return h * 3600u + m * 60u + s;
}

/* Runs on every timer tick, inside the IRQ0 handler: redraw 10 times a
 * second. vga_write_at writes cells directly, so it never disturbs the
 * text cursor of the code it interrupted. */
static void statusbar_tick(uint64_t ticks)
{
    uint32_t hz = timer_hz();
    if (ticks % (hz / 10 ? hz / 10 : 1) != 0)
        return;

    char buf[40];
    unsigned h, m, s;
    uint64_t ms = ticks * 1000 / hz;
    unsigned up = (unsigned)(ms / 1000);

    ksnprintf(buf, sizeof buf, " theme: %-10s", theme_current()->name);
    vga_write_at(24, 0, buf, DIM_ATTR);

    statusbar_time_of_day(&h, &m, &s);
    ksnprintf(buf, sizeof buf, " %02u:%02u:%02u ", h, m, s);
    vga_write_at(VGA_WIDTH - 31, 0, buf, CLOCK_ATTR);
    vga_put_at(VGA_WIDTH - 21, 0, '\xB3', BAR_ATTR);
    ksnprintf(buf, sizeof buf, " up %02u:%02u:%02u.%u ", up / 3600, up / 60 % 60,
              up % 60, (unsigned)(ms % 1000 / 100));
    vga_write_at(VGA_WIDTH - 20, 0, buf, BAR_ATTR);
}

void statusbar_start_clock(void)
{
    struct rtc_time now;
    rtc_read(&now);
    rtc_seconds_of_day = now.hour * 3600u + now.minute * 60u + now.second;
    rtc_read_at_ms = timer_uptime_ms();
    clock_valid = 1;
    timer_set_tick_hook(statusbar_tick);
}
