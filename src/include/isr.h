/* src/include/isr.h - what an interrupt looks like from C.
 *
 * Every interrupt stub in isr.asm builds the SAME stack layout and then
 * calls isr_dispatch(struct regs *r). The struct below mirrors that layout
 * exactly, lowest address first. Read it bottom-up to see the order things
 * were pushed:
 *
 *   pushed by the CPU     : [ss, useresp only on a ring change] eflags cs eip
 *   pushed by our stub    : err_code (real or dummy 0), vector
 *   pushed by PUSHA       : eax ecx edx ebx esp ebp esi edi
 *   pushed by our stub    : ds es fs gs
 */
#ifndef PAULOS_ISR_H
#define PAULOS_ISR_H

#include <stdint.h>

struct regs {
    uint32_t gs, fs, es, ds;                         /* our pushes       */
    uint32_t edi, esi, ebp, esp_at_pusha;            /* PUSHA            */
    uint32_t ebx, edx, ecx, eax;
    uint32_t vector, err_code;                       /* our pushes       */
    uint32_t eip, cs, eflags;                        /* the CPU's pushes */
    uint32_t useresp, ss;            /* ONLY valid if we came from ring 3 */
};

/* If isr.asm and this struct ever disagree, every register we print is
 * wrong. Let the compiler check the offsets the assembly relies on. */
_Static_assert(__builtin_offsetof(struct regs, eax)    == 44, "regs layout");
_Static_assert(__builtin_offsetof(struct regs, vector) == 48, "regs layout");
_Static_assert(__builtin_offsetof(struct regs, eip)    == 56, "regs layout");

/* A C interrupt handler. It may READ and CHANGE *r: whatever it leaves
 * there is what IRET restores (that is how a debugger skips instructions
 * and how a scheduler will switch tasks in Phase 4). */
typedef void (*isr_handler_t)(struct regs *r);

void isr_register(uint8_t vector, isr_handler_t handler);

/* Install the default exception handlers (today: #BP breakpoint). */
void exceptions_init(void);

/* Count of every interrupt/exception taken, per vector. */
extern uint32_t interrupt_counts[256];

/* Called from isr_common in isr.asm for every interrupt and exception. */
void isr_dispatch(struct regs *r);

/* Print every register in r (used by exception reports and panics). */
void regs_dump(const struct regs *r);

/* Human name of an exception vector 0..31, e.g. "Divide Error (#DE)". */
const char *exception_name(uint32_t vector);

/* Addresses of the 32 exception stubs, filled in by isr.asm. */
extern uint32_t isr_stub_table[32];

#endif
