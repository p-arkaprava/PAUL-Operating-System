/* src/drivers/mouse.c - PS/2 mouse on IRQ 12 (Day 36).
 *
 * The mouse hangs off the same 8042 controller as the keyboard, on its
 * second ("auxiliary") port:
 *   - command 0xA8 turns the aux port on
 *   - bit 1 of the controller's configuration byte enables IRQ 12
 *   - command 0xD4 means "send the next data byte to the MOUSE"; the
 *     mouse answers each command with 0xFA (ACK)
 *   - status bit 5 says whether the waiting byte came from the mouse
 *
 * IRQ 12 is on the SLAVE PIC, which reaches the CPU through IRQ 2 (the
 * cascade): both must be unmasked, and the EOI goes to both PICs
 * (irq.c already does that for IRQs 8-15). */
#include "console.h"
#include "io.h"
#include "irq.h"
#include "irqflags.h"
#include "mouse.h"
#include "pic.h"

#define DATA    0x60
#define STATUS  0x64
#define COMMAND 0x64
#define ST_OUT_FULL 0x01
#define ST_IN_FULL  0x02
#define ST_AUX      0x20

static struct mouse_decoder dec;
static int      present, wheel;
static int      pos_x, pos_y, max_x = 1023, max_y = 767;
static uint8_t  held;
static uint32_t packets;

/* A small queue of events: the IRQ handler adds, the GUI takes. */
#define QUEUE 64
static struct mouse_event queue[QUEUE];
static volatile unsigned q_head, q_tail;

static int wait_write(void)
{
    for (int i = 0; i < 100000; i++)
        if (!(inb(STATUS) & ST_IN_FULL))
            return 0;
    return -1;
}

static int wait_read(void)
{
    for (int i = 0; i < 100000; i++)
        if (inb(STATUS) & ST_OUT_FULL)
            return 0;
    return -1;
}

static int read_byte(void)
{
    return wait_read() == 0 ? inb(DATA) : -1;
}

static void controller_cmd(uint8_t c)
{
    wait_write();
    outb(COMMAND, c);
}

/* Send one byte to the mouse; 0 if it ACKed. */
static int mouse_cmd(uint8_t c)
{
    controller_cmd(0xD4);
    wait_write();
    outb(DATA, c);
    return read_byte() == 0xFA ? 0 : -1;
}

static int set_rate(uint8_t rate)
{
    return mouse_cmd(0xF3) || mouse_cmd(rate);
}

static void mouse_irq(struct regs *r)
{
    (void)r;
    uint8_t st = inb(STATUS);
    if (!(st & ST_OUT_FULL))
        return;
    uint8_t b = inb(DATA);
    if (!(st & ST_AUX))                       /* a keyboard byte? not ours */
        return;
    struct mouse_packet p;
    if (!mouse_decode(&dec, b, &p))
        return;
    packets++;

    pos_x += p.dx;
    pos_y += p.dy;
    if (pos_x < 0) pos_x = 0;
    if (pos_y < 0) pos_y = 0;
    if (pos_x > max_x) pos_x = max_x;
    if (pos_y > max_y) pos_y = max_y;

    struct mouse_event *ev = &queue[q_head % QUEUE];
    if (q_head - q_tail >= QUEUE)            /* full: drop the oldest */
        q_tail++;
    ev->x = pos_x;
    ev->y = pos_y;
    ev->dx = p.dx;
    ev->dy = p.dy;
    ev->wheel = p.wheel;
    ev->buttons = p.buttons;
    ev->pressed = (uint8_t)(p.buttons & ~held);
    ev->released = (uint8_t)(held & ~p.buttons);
    held = p.buttons;
    q_head++;
}

int mouse_init(void)
{
    uint32_t flags = irq_save();
    while (inb(STATUS) & ST_OUT_FULL)        /* drain leftovers */
        (void)inb(DATA);

    controller_cmd(0xA8);                     /* enable the aux port */
    controller_cmd(0x20);                     /* read configuration  */
    int cfg = read_byte();
    if (cfg < 0)
        goto fail;
    cfg = (cfg | 0x02) & ~0x20;               /* IRQ 12 on, aux clock on */
    controller_cmd(0x60);
    wait_write();
    outb(DATA, (uint8_t)cfg);

    if (mouse_cmd(0xF6))                      /* defaults */
        goto fail;
    /* The IntelliMouse "knock": sample rates 200, 100, 80, then ask for
     * the ID. A wheel mouse answers 3 instead of 0 and adds byte 3. */
    set_rate(200); set_rate(100); set_rate(80);
    int id = -1;
    if (mouse_cmd(0xF2) == 0)
        id = read_byte();
    wheel = id == 3;
    set_rate(100);
    if (mouse_cmd(0xF4))                      /* start streaming */
        goto fail;

    mouse_decoder_init(&dec, wheel ? 4 : 3);
    present = 1;
    irq_install(IRQ_MOUSE, mouse_irq);
    irq_restore(flags);
    klog(LOG_OK, "PS/2 mouse on IRQ 12%s", wheel ? " (with scroll wheel)" : "");
    return 0;
fail:
    irq_restore(flags);
    klog(LOG_WARN, "PS/2 mouse: no answer");
    return -1;
}

int mouse_present(void)   { return present; }
int mouse_has_wheel(void) { return wheel; }
uint32_t mouse_packet_count(void) { return packets; }

void mouse_set_bounds(int w, int h)
{
    uint32_t f = irq_save();
    max_x = w - 1;
    max_y = h - 1;
    pos_x = w / 2;
    pos_y = h / 2;
    irq_restore(f);
}

int mouse_poll(struct mouse_event *ev)
{
    uint32_t f = irq_save();
    int got = q_tail != q_head;
    if (got)
        *ev = queue[q_tail++ % QUEUE];
    irq_restore(f);
    return got;
}

void mouse_flush(void)
{
    uint32_t f = irq_save();
    q_tail = q_head;
    irq_restore(f);
}

void mouse_position(int *x, int *y, uint8_t *buttons)
{
    uint32_t f = irq_save();
    *x = pos_x;
    *y = pos_y;
    *buttons = held;
    irq_restore(f);
}
