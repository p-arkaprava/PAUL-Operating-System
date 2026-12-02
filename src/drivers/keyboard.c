/* src/drivers/keyboard.c - PS/2 keyboard via the 8042 controller.
 *
 * The 8042 ("keyboard controller") sits between the keyboard and the CPU:
 *   port 0x60  DATA    read: the next byte from the keyboard
 *   port 0x64  STATUS  read: bit 0 = output buffer full (a byte is waiting)
 *                            bit 1 = input buffer full (don't write yet)
 *   port 0x64  COMMAND write: commands to the controller itself
 *
 * Every time a byte arrives, the controller raises IRQ 1. Our handler MUST
 * read port 0x60: until it does, the controller holds the byte and sends
 * no more interrupts. A keyboard that "stops working after one key" is
 * almost always a handler that forgot to read 0x60 (or to send the EOI).
 */
#include "keyboard.h"
#include "console.h"
#include "input.h"
#include "io.h"
#include "irq.h"
#include "pic.h"

#define KBD_DATA    0x60
#define KBD_STATUS  0x64
#define KBD_COMMAND 0x64

#define STATUS_OUT_FULL 0x01
#define STATUS_IN_FULL  0x02

static struct kbd_state state;
static uint32_t scancodes;
static int      showkeys;

static void handle_event(const struct key_event *ev)
{
    if (!ev->pressed)
        return;

    /* Ctrl+Alt+Del: the classic "three-finger salute". */
    if ((ev->mods & MOD_CTRL) && (ev->mods & MOD_ALT) &&
        (ev->keycode == KEY_DELETE))
        kbd_reboot();

    /* Day 20: don't print here. Queue the byte and let whoever is
     * reading input decide what to do with it (echo, edit, ignore). */
    if (ev->ascii)
        input_push((uint8_t)ev->ascii);
    else if (ev->keycode >= 0x80)      /* arrows, Home, Delete...  */
        input_push(ev->keycode);
}

static void kbd_irq(struct regs *r)
{
    (void)r;
    uint8_t sc = inb(KBD_DATA);        /* read it, or the 8042 stalls */
    scancodes++;

    struct key_event ev;
    int done = kbd_decode(&state, sc, &ev);

    if (showkeys) {                    /* learning mode: show the bytes */
        kprintf("%02x ", sc);
        if (done) {
            kprintf("= %s %s", key_name(ev.keycode), ev.pressed ? "down" : "up");
            if (ev.ascii > ' ')
                kprintf(" '%c'", ev.ascii);
            kprintf("   mods=%08b\n", ev.mods);
        }
        return;
    }
    if (done)
        handle_event(&ev);
}

void kbd_init(void)
{
    /* Throw away anything left over from the BIOS / GRUB (e.g. the key
     * you used in the GRUB menu), so the first IRQ starts clean. */
    for (int i = 0; i < 32 && (inb(KBD_STATUS) & STATUS_OUT_FULL); i++)
        (void)inb(KBD_DATA);

    irq_install(IRQ_KEYBOARD, kbd_irq);
    klog(LOG_OK, "PS/2 keyboard on IRQ 1 (scancode set 1, US layout)");
}

void kbd_set_showkeys(int on)
{
    showkeys = on;
}

uint32_t kbd_scancode_count(void)
{
    return scancodes;
}

/* The 8042 also controls the CPU's RESET line (a 1980s trick to get an
 * 80286 back from protected mode). Command 0xFE pulses it: an instant
 * hardware reset. With -no-reboot, QEMU exits instead. */
void kbd_reboot(void)
{
    cli();
    for (int i = 0; i < 100000 && (inb(KBD_STATUS) & STATUS_IN_FULL); i++)
        ;
    outb(KBD_COMMAND, 0xFE);
    halt_forever();                    /* in case the reset didn't happen */
}
