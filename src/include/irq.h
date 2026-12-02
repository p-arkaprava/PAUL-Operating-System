/* src/include/irq.h - hardware interrupts (IRQ 0-15) on top of the PIC. */
#ifndef PAULOS_IRQ_H
#define PAULOS_IRQ_H

#include <stdint.h>
#include "isr.h"

#define IRQ_BASE_VECTOR 32
#define IRQ_COUNT       16

/* Remap the PIC, install gates 32-47. Interrupts stay OFF (call sti()). */
void irq_init(void);

/* Install a handler for an IRQ line and unmask it. The handler runs with
 * interrupts disabled; irq.c sends the End Of Interrupt after it returns. */
void irq_install(uint8_t irq, isr_handler_t handler);

uint32_t irq_count(uint8_t irq);          /* how many times it fired     */
uint32_t irq_spurious_count(void);        /* spurious IRQ 7/15 ignored   */
void     irq_print_stats(void);

/* Addresses of the 16 IRQ stubs, filled in by isr.asm. */
extern uint32_t irq_stub_table[IRQ_COUNT];

#endif
