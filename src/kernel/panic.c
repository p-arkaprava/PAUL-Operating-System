/* src/kernel/panic.c - kernel panic, register dump and stack trace.
 *
 * A panic means "the kernel found itself in a state it cannot safely
 * continue from". The best thing to do is stop immediately, before more
 * damage is done, and print everything that helps find the bug.
 */
#include <stdint.h>
#include "console.h"
#include "cpu.h"
#include "display.h"
#include "io.h"
#include "panic.h"
#include "vga.h"

/* Defined in boot.asm (made global in Week 2). */
extern char stack_bottom[];
extern char stack_top[];

/* With frame pointers on (-fno-omit-frame-pointer), every function starts
 *     push ebp        ; save caller's frame pointer
 *     mov  ebp, esp   ; EBP now points at that saved value
 * so the stack holds a LINKED LIST of frames:
 *     [ebp]   -> caller's saved EBP   (next node)
 *     [ebp+4] -> return address       (where the caller continues)
 * boot.asm set EBP = 0 before calling kernel_main, which ends the list. */
struct stack_frame {
    struct stack_frame *next;
    uint32_t            return_addr;
};

void print_stack_trace_from(uint32_t ebp)
{
    struct stack_frame *frame = (struct stack_frame *)(uintptr_t)ebp;

    kprintf("Stack trace (most recent call first):\n");
    for (int depth = 0; frame != 0 && depth < 20; depth++) {
        /* Never follow a pointer outside our stack: a corrupted frame
         * could otherwise send us reading random memory. */
        if ((char *)frame < stack_bottom ||
            (char *)frame + sizeof(*frame) > stack_top) {
            kprintf("  (frame %p is outside the kernel stack, stopping)\n",
                    (void *)frame);
            break;
        }
        kprintf("  #%-2d return address %p\n", depth, (void *)frame->return_addr);
        frame = frame->next;
    }
    kprintf("Decode on your PC:  i686-elf-addr2line -f -i -e build/paulos.bin <address>\n");
}

void print_stack_trace(void)
{
    print_stack_trace_from((uint32_t)(uintptr_t)__builtin_frame_address(0));
}

void panic_at(const char *file, int line, const char *fmt, ...)
{
    static int in_panic;

    cli();                       /* nothing may interrupt us now          */
    if (in_panic)                /* panic inside panic: don't loop        */
        halt_forever();
    in_panic = 1;
    display_text();              /* in graphics mode? the report must show */

    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_RED);
    kputs("\n *** KERNEL PANIC *** ");
    vga_set_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    kprintf(" at %s:%d\n", file, line);

    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    va_list ap;
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
    kputc('\n');

    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    /* (unsigned) casts: on i686-elf, uint32_t is 'unsigned long', and
     * GCC's format checker wants exactly 'unsigned int' for %x. */
    kprintf("CS=%04x DS=%04x SS=%04x ESP=%08x EFLAGS=%08x CR0=%08x\n",
            read_cs(), read_ds(), read_ss(), (unsigned)read_esp(),
            (unsigned)read_eflags(), (unsigned)read_cr0());
    print_stack_trace();

    kputs("System halted.\n");
    halt_forever();
}
