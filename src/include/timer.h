/* src/include/timer.h - system time from the 8253/8254 PIT (IRQ 0). */
#ifndef PAULOS_TIMER_H
#define PAULOS_TIMER_H

#include <stdint.h>

#define PIT_BASE_HZ  1193182u   /* the PIT's input clock (Hz)          */
#define TIMER_HZ     100u       /* Paul OS's tick rate: every 10 ms    */

void     timer_init(uint32_t hz);       /* program channel 0, install IRQ0 */
uint32_t timer_hz(void);                /* the rate we actually got        */
uint64_t timer_ticks(void);             /* ticks since timer_init          */
uint64_t timer_uptime_ms(void);
void     timer_sleep_ms(uint32_t ms);   /* needs interrupts ON             */

/* Called on every tick, from the interrupt handler (keep it SHORT). */
void     timer_set_tick_hook(void (*hook)(uint64_t ticks));

/* PIT divisor for a wanted frequency, rounded to the nearest integer.
 * The PIT reads a divisor of 0 as 65536, the slowest rate (~18.2 Hz). */
static inline uint16_t pit_divisor_for(uint32_t want_hz)
{
    if (want_hz == 0)
        want_hz = 1;
    uint32_t div = (PIT_BASE_HZ + want_hz / 2) / want_hz;
    if (div < 1)
        div = 1;
    if (div > 65535)
        div = 0;
    return (uint16_t)div;
}

/* Measure the CPU's time-stamp counter against the PIT (Day 18). */
uint64_t timer_measure_tsc_hz(uint32_t sample_ms);

#endif
