/* src/arch/i386/isr.c - C side of interrupt handling.
 *
 * isr.asm saved every register into a struct regs on the stack and called
 * isr_dispatch(). From there, in this order:
 *   1. a FAULT CATCHER is armed (self-tests)  -> jump back to it
 *   2. a HANDLER is registered for the vector -> call it, then IRET
 *   3. otherwise                              -> fatal report, halt
 */
#include <stdint.h>
#include "console.h"
#include "cpu.h"
#include "display.h"
#include "fault.h"
#include "io.h"
#include "isr.h"
#include "panic.h"
#include "vga.h"

static isr_handler_t handlers[256];
uint32_t interrupt_counts[256];      /* how often each vector happened */
static struct fault_catcher *catcher;

void isr_register(uint8_t vector, isr_handler_t handler)
{
    handlers[vector] = handler;
}

void fault_arm(struct fault_catcher *fc)
{
    fc->vector = fc->err_code = fc->eip = fc->cr2 = 0;
    catcher = fc;
}

void fault_disarm(void)
{
    catcher = 0;
}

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

/* Error codes, decoded.
 *
 * #TS #NP #SS #GP push a SELECTOR ERROR CODE:
 *     bits 3-15  index of the descriptor that caused the fault
 *     bit 2  TI  1 = the index is in the LDT          (Paul OS has none)
 *     bit 1  IDT 1 = the index is in the IDT, not the GDT
 *     bit 0  EXT 1 = caused by something external (a hardware interrupt)
 *
 * #PF pushes its own format (Week 4 uses it heavily):
 *     bit 0 P    0 = page not present      1 = protection violation
 *     bit 1 W/R  0 = read                  1 = write
 *     bit 2 U/S  0 = in kernel mode        1 = in user mode
 *     bit 3 RSVD a reserved bit was set in a page-table entry
 *     bit 4 I/D  1 = instruction fetch
 */
static void explain_error_code(const struct regs *r)
{
    uint32_t e = r->err_code;

    switch (r->vector) {
    case 10: case 11: case 12: case 13:
        if (e == 0) {
            kprintf("error code 0: not caused by a specific selector\n");
            break;
        }
        kprintf("error code %#x: %s entry %u%s\n", (unsigned)e,
                (e & 2) ? "IDT" : (e & 4) ? "LDT" : "GDT",
                (unsigned)((e >> 3) & 0x1FFF),
                (e & 1) ? " (external event)" : "");
        if (e & 2)
            kprintf("  -> vector %u has no usable gate in the IDT\n",
                    (unsigned)((e >> 3) & 0x1FFF));
        else
            kprintf("  -> selector %#x is invalid here\n", (unsigned)(e & ~3u));
        break;
    case 14:
        kprintf("page fault at address %p: %s, %s, %s mode%s%s\n",
                (void *)read_cr2(),
                (e & 1) ? "protection violation" : "page not present",
                (e & 2) ? "write" : "read",
                (e & 4) ? "user" : "kernel",
                (e & 8) ? ", reserved bit set" : "",
                (e & 16) ? ", instruction fetch" : "");
        if (read_cr2() < 0x1000)
            kprintf("  -> an address in the first page: a NULL pointer dereference?\n");
        else if (!(e & 1))
            kprintf("  -> nothing is mapped there (see 'paging' / vmm_map)\n");
        else if (e & 2)
            kprintf("  -> the page is mapped READ-ONLY\n");
        break;
    default:
        break;
    }
}

/* Fatal: report and stop. Shaped like panic_at(), but the interesting
 * state is the INTERRUPTED code's (in r), not ours. */
static void __attribute__((noreturn)) exception_fatal(const struct regs *r)
{
    cli();
    display_text();                      /* a crash in graphics mode: show it */
    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_RED);
    kprintf("\n *** CPU EXCEPTION %u: %s *** ", (unsigned)r->vector,
            exception_name(r->vector));
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    kprintf("\nat EIP=%p   decode it with:  make addr A=%p\n",
            (void *)r->eip, (void *)r->eip);
    explain_error_code(r);
    regs_dump(r);
    /* Start the trace at the interrupted function's frame, not ours. */
    print_stack_trace_from(r->ebp);
    kputs("System halted.\n");
    halt_forever();
}

/* #BP is a TRAP: when it arrives, EIP already points at the instruction
 * AFTER the 1-byte "int3" (0xCC). Returning simply carries on. A FAULT
 * (#DE, #UD, #GP, #PF...) leaves EIP ON the faulting instruction, so
 * returning would run it again - and fault again, forever. */
static void breakpoint_handler(struct regs *r)
{
    klog(LOG_INFO, "breakpoint (int3) at %p, EAX=%#x - continuing",
         (void *)(r->eip - 1), (unsigned)r->eax);
}

void exceptions_init(void)
{
    isr_register(3, breakpoint_handler);
}

void isr_dispatch(struct regs *r)
{
    interrupt_counts[r->vector & 0xFF]++;

    /* 1. A self-test said "I expect a fault here": hand it the details
     * and resume at its ksetjmp. #DB and #BP are not faults we catch. */
    if (catcher && r->vector < 32 && r->vector != 1 && r->vector != 3) {
        struct fault_catcher *fc = catcher;
        catcher = 0;                 /* one-shot: a second fault is fatal */
        fc->vector   = r->vector;
        fc->err_code = r->err_code;
        fc->eip      = r->eip;
        fc->cr2      = read_cr2();
        klongjmp(&fc->jb, 1);
    }

    /* 2. Somebody registered a handler: let it deal with it. */
    if (handlers[r->vector & 0xFF]) {
        handlers[r->vector & 0xFF](r);
        return;                      /* back to isr.asm -> IRET */
    }

    /* 3. Nobody expected this. */
    exception_fatal(r);
}
