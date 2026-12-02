/* src/include/irqflags.h - short "no interrupts, please" sections.
 *
 *     uint32_t flags = irq_save();     // remember IF, then CLI
 *     ... touch data an interrupt handler also touches ...
 *     irq_restore(flags);             // STI only if IF WAS set before
 *
 * Why not plain cli()/sti()? Because the code might ALREADY be running
 * with interrupts off (inside a handler, or inside another such section).
 * A blind sti() there would switch them on too early. Saving and
 * restoring the old state makes these sections safe to nest.
 */
#ifndef PAULOS_IRQFLAGS_H
#define PAULOS_IRQFLAGS_H

#include <stdint.h>
#include "cpu.h"
#include "io.h"

#define EFLAGS_IF 0x200u

static inline uint32_t irq_save(void)
{
    uint32_t flags = read_eflags();
    cli();
    return flags;
}

static inline void irq_restore(uint32_t flags)
{
    if (flags & EFLAGS_IF)
        sti();
}

static inline int irqs_enabled(void)
{
    return (read_eflags() & EFLAGS_IF) != 0;
}

/* Sleep until the next interrupt, WITHOUT the lost-wakeup race.
 * STI enables interrupts only after the NEXT instruction, so "sti; hlt"
 * cannot be split by an interrupt: if one is pending it wakes the HLT.
 * Call this with interrupts OFF, after checking your wake-up condition. */
static inline void sti_hlt(void)
{
    __asm__ volatile ("sti\n\thlt" ::: "memory");
}

#endif
