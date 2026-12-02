/* src/arch/i386/isr.c - C side of interrupt handling (Day 15 version).
 *
 * isr.asm saved every register into a struct regs on the stack and called
 * isr_dispatch(). Today every exception is fatal: we print WHAT happened,
 * WHERE (EIP), the full register state and a stack trace, then halt.
 */
#include <stdint.h>
#include "console.h"
#include "cpu.h"
#include "io.h"
#include "isr.h"
#include "panic.h"
#include "vga.h"

static const char *const exception_names[32] = {
    "Divide Error (#DE)",              "Debug (#DB)",
    "Non-Maskable Interrupt (NMI)",    "Breakpoint (#BP)",
    "Overflow (#OF)",                  "Bound Range Exceeded (#BR)",
    "Invalid Opcode (#UD)",            "Device Not Available (#NM)",
    "Double Fault (#DF)",              "Coprocessor Segment Overrun",
    "Invalid TSS (#TS)",               "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)",       "General Protection Fault (#GP)",
    "Page Fault (#PF)",                "Reserved (15)",
    "x87 Floating-Point Error (#MF)",  "Alignment Check (#AC)",
    "Machine Check (#MC)",             "SIMD Floating-Point (#XM)",
    "Virtualization (#VE)",            "Control Protection (#CP)",
    "Reserved (22)", "Reserved (23)", "Reserved (24)", "Reserved (25)",
    "Reserved (26)", "Reserved (27)",
    "Hypervisor Injection (#HV)",      "VMM Communication (#VC)",
    "Security (#SX)",                  "Reserved (31)",
};

const char *exception_name(uint32_t vector)
{
    return vector < 32 ? exception_names[vector] : "Interrupt";
}

void regs_dump(const struct regs *r)
{
    kprintf("EAX=%08x EBX=%08x ECX=%08x EDX=%08x\n",
            (unsigned)r->eax, (unsigned)r->ebx, (unsigned)r->ecx, (unsigned)r->edx);
    kprintf("ESI=%08x EDI=%08x EBP=%08x ESP=%08x\n",
            (unsigned)r->esi, (unsigned)r->edi, (unsigned)r->ebp,
            /* The interrupted code's ESP: the address just above the
             * CPU-pushed eip/cs/eflags (no ring change, so no ss:esp). */
            (unsigned)((uintptr_t)&r->useresp));
    kprintf("EIP=%08x EFLAGS=%08x  CS=%04x DS=%04x ES=%04x FS=%04x GS=%04x\n",
            (unsigned)r->eip, (unsigned)r->eflags, (unsigned)(r->cs & 0xFFFF),
            (unsigned)(r->ds & 0xFFFF), (unsigned)(r->es & 0xFFFF),
            (unsigned)(r->fs & 0xFFFF), (unsigned)(r->gs & 0xFFFF));
    kprintf("CR0=%08x CR2=%08x  vector=%u error=%#x\n",
            (unsigned)read_cr0(), (unsigned)read_cr2(),
            (unsigned)r->vector, (unsigned)r->err_code);
}

/* Fatal: report and stop. Shaped like panic_at(), but the interesting
 * state is the INTERRUPTED code's (in r), not ours. */
static void __attribute__((noreturn)) exception_fatal(const struct regs *r)
{
    cli();
    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_RED);
    kprintf("\n *** CPU EXCEPTION %u: %s *** ", (unsigned)r->vector,
            exception_name(r->vector));
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    kprintf("\nat EIP=%p   decode it with:  make addr A=%p\n",
            (void *)r->eip, (void *)r->eip);
    regs_dump(r);
    /* Start the trace at the interrupted function's frame, not ours. */
    print_stack_trace_from(r->ebp);
    kputs("System halted.\n");
    halt_forever();
}

void isr_dispatch(struct regs *r)
{
    exception_fatal(r);
}
