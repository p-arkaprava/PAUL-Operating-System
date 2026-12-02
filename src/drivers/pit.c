/* src/drivers/pit.c - the 8253/8254 Programmable Interval Timer.
 *
 * The PIT has a crystal-driven input clock of 1.193182 MHz (a number that
 * comes from the original IBM PC: 14.31818 MHz TV colour-burst crystal
 * divided by 12). Channel 0 counts down from a DIVISOR we choose; each
 * time it reaches 0 it raises IRQ0 and starts again. So:
 *
 *        interrupt rate = 1193182 / divisor        (divisor 1..65536)
 *
 * 100 Hz -> divisor 11932 -> one tick every 10.0002 ms.
 *
 * This regular tick is the kernel's HEARTBEAT: Ch 1.4.3 of the textbook
 * ("Timer") explains that it is how the OS takes the CPU back from a
 * program that never gives it up - the base of preemptive scheduling in
 * Phase 4.
 */
#include "timer.h"
#include "console.h"
#include "cpu.h"
#include "io.h"
#include "irq.h"
#include "irqflags.h"
#include "panic.h"
#include "pic.h"

#define PIT_CH0_DATA 0x40
#define PIT_COMMAND  0x43

/* Command byte 0x36 = 00 11 011 0
 *                     |  |  |   +- binary counting (not BCD)
 *                     |  |  +----- mode 3: square wave generator
 *                     |  +-------- access: low byte, then high byte
 *                     +----------- channel 0 */
#define PIT_CMD_CH0_SQUARE 0x36

static volatile uint64_t ticks;     /* 64 bits: never wraps (5.8 billion years) */
static uint32_t          hz;
static void            (*tick_hook)(uint64_t);

static void timer_irq(struct regs *r)
{
    (void)r;
    ticks++;
    if (tick_hook)
        tick_hook(ticks);
}

void timer_init(uint32_t want_hz)
{
    uint16_t div = pit_divisor_for(want_hz);
    uint32_t real_div = div ? div : 65536;
    hz = (PIT_BASE_HZ + real_div / 2) / real_div;

    uint32_t flags = irq_save();       /* the two data bytes must not be  */
    outb(PIT_COMMAND, PIT_CMD_CH0_SQUARE);    /* split by an interrupt */
    outb(PIT_CH0_DATA, (uint8_t)(div & 0xFF));
    outb(PIT_CH0_DATA, (uint8_t)(div >> 8));
    ticks = 0;
    irq_install(IRQ_TIMER, timer_irq);
    irq_restore(flags);

    klog(LOG_OK, "PIT channel 0: divisor %u -> %u Hz (one tick = %u us)",
         (unsigned)real_div, (unsigned)hz,
         (unsigned)((real_div * 1000000ull) / PIT_BASE_HZ));
}

uint32_t timer_hz(void)
{
    return hz;
}

/* A 64-bit read on a 32-bit CPU takes TWO instructions. If IRQ0 fires
 * between them and the low half wraps (0xFFFFFFFF -> 0), we would
 * combine the old high half with the new low half: a value 4 billion
 * ticks wrong. Reading with interrupts off makes it atomic. */
uint64_t timer_ticks(void)
{
    uint32_t flags = irq_save();
    uint64_t t = ticks;
    irq_restore(flags);
    return t;
}

uint64_t timer_uptime_ms(void)
{
    return hz ? timer_ticks() * 1000 / hz : 0;
}

void timer_sleep_ms(uint32_t ms)
{
    kassert(irqs_enabled());           /* with IF=0 we would sleep forever */
    uint64_t wait = ((uint64_t)ms * hz + 999) / 1000;   /* round UP   */
    uint64_t end  = timer_ticks() + (wait ? wait : 1);
    while (timer_ticks() < end)
        hlt();                         /* wake up at the next interrupt */
}

void timer_set_tick_hook(void (*hook)(uint64_t))
{
    tick_hook = hook;
}

/* The TSC counts CPU clock cycles. Count how many go by in a known
 * number of PIT ticks, and you know the CPU frequency. Start at a tick
 * EDGE, or you measure a random fraction of a tick too much. */
uint64_t timer_measure_tsc_hz(uint32_t sample_ms)
{
    uint64_t n = ((uint64_t)sample_ms * hz) / 1000;
    if (n == 0)
        n = 1;
    uint64_t t0 = timer_ticks();
    while (timer_ticks() == t0)
        hlt();
    uint64_t start_tick = timer_ticks();
    uint64_t start_tsc  = rdtsc();
    while (timer_ticks() < start_tick + n)
        hlt();
    uint64_t cycles = rdtsc() - start_tsc;
    return cycles * hz / n;
}
