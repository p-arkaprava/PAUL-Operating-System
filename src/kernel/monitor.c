/* src/kernel/monitor.c - the kernel monitor: a tiny command loop.
 *
 * Not yet a real shell (that is Days 29-30): commands are C functions
 * inside the kernel, and everything runs in ring 0. But it is the first
 * time Paul OS WAITS for a person and REACTS - an interactive system.
 */
#include <stdint.h>
#include "cmdline.h"
#include "console.h"
#include "demos.h"
#include "gdt.h"
#include "idt.h"
#include "input.h"
#include "irq.h"
#include "keyboard.h"
#include "monitor.h"
#include "readline.h"
#include "string.h"
#include "timer.h"
#include "vga.h"

struct command {
    const char *name;
    const char *help;
    void      (*fn)(const char *args);
};

static void cmd_help(const char *args);

static void cmd_uptime(const char *args)
{
    (void)args;
    uint64_t ms = timer_uptime_ms();
    kprintf("up %u.%03u s, %llu ticks at %u Hz\n", (unsigned)(ms / 1000),
            (unsigned)(ms % 1000), (unsigned long long)timer_ticks(),
            (unsigned)timer_hz());
}

static void cmd_irqs(const char *args)
{
    (void)args;
    irq_print_stats();
    kprintf("keyboard bytes: %u, input queue: %u waiting, %u dropped\n",
            (unsigned)kbd_scancode_count(), (unsigned)input_pending(),
            (unsigned)input_dropped());
}

static void cmd_clear(const char *args)
{
    (void)args;
    vga_clear();
}

static void cmd_echo(const char *args)
{
    kprintf("%s\n", args);
}

static void cmd_sleep(const char *args)
{
    unsigned ms = 0;
    while (*args >= '0' && *args <= '9')
        ms = ms * 10 + (unsigned)(*args++ - '0');
    if (ms == 0) {
        kprintf("usage: sleep <milliseconds>\n");
        return;
    }
    uint64_t t0 = timer_uptime_ms();
    timer_sleep_ms(ms);
    kprintf("slept %u ms\n", (unsigned)(timer_uptime_ms() - t0));
}

static void cmd_reboot(const char *args)
{
    (void)args;
    kprintf("rebooting...\n");
    kbd_reboot();
}

static const struct command commands[] = {
    { "help",   "list commands",                         cmd_help   },
    { "uptime", "time since boot",                       cmd_uptime },
    { "irqs",   "interrupt counters",                    cmd_irqs   },
    { "echo",   "print the rest of the line",            cmd_echo   },
    { "sleep",  "sleep N milliseconds (timer test)",     cmd_sleep  },
    { "clear",  "clear the screen",                      cmd_clear  },
    { "reboot", "reset the machine (also Ctrl+Alt+Del)", cmd_reboot },
};
#define NCOMMANDS (sizeof commands / sizeof commands[0])

static void cmd_help(const char *args)
{
    (void)args;
    for (unsigned i = 0; i < NCOMMANDS; i++)
        kprintf("  %-8s %s\n", commands[i].name, commands[i].help);
}

/* Split "sleep 500" into the command word and the rest ("500"). */
static void run(char *line)
{
    while (*line == ' ')
        line++;
    if (*line == '\0')
        return;

    char *args = line;
    while (*args && *args != ' ')
        args++;
    if (*args)
        *args++ = '\0';             /* terminate the command word */
    while (*args == ' ')
        args++;

    for (unsigned i = 0; i < NCOMMANDS; i++)
        if (strcmp(line, commands[i].name) == 0) {
            commands[i].fn(args);
            return;
        }
    kprintf("unknown command '%s' (try 'help')\n", line);
}

void monitor_run(void)
{
    char line[128];

    kprintf("Kernel monitor. Type 'help'. Input: PS/2 keyboard%s.\n",
            console_has_serial() ? " or this terminal (serial)" : "");
    for (;;) {
        if (kreadline("paul> ", line, sizeof line) >= 0)
            run(line);
    }
}
