/* src/kernel/monitor.c - the kernel monitor: a tiny command loop.
 *
 * Not yet a real shell: commands are C functions inside the kernel, and
 * everything runs in ring 0. But it is the first time Paul OS WAITS for a
 * person and REACTS - an interactive system.
 *
 * Week 5: colours (Day 29), line editing and history (Day 30), files
 * (Day 31), more commands (Day 32).
 */
#include <stdint.h>
#include "cmdline.h"
#include "cpu.h"
#include "console.h"
#include "demos.h"
#include "gdt.h"
#include "heap.h"
#include "idt.h"
#include "input.h"
#include "irq.h"
#include "keyboard.h"
#include "monitor.h"
#include "multiboot.h"
#include "paging.h"
#include "pmm.h"
#include "readline.h"
#include "splash.h"
#include "theme.h"
#include "string.h"
#include "timer.h"
#include "vga.h"
#include "vmm.h"

struct command {
    const char *name;
    const char *help;
    void      (*fn)(const char *args);
};

/* paul@os >   (0xAF is the CP437 "double right angle" character) */
#define PROMPT "\033[92mpaul\033[90m@\033[96mos \033[93m\xAF\033[0m "

static void cmd_help(const char *args);
static const struct multiboot_info *boot_info;
static struct history history;           /* Day 30 */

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

static void cmd_tables(const char *args)
{
    if (strcmp(args, "gdt") == 0)
        gdt_dump();
    else if (strcmp(args, "idt") == 0)
        idt_dump(0, 48);
    else
        kprintf("usage: tables gdt|idt\n");
}

static void cmd_crash(const char *args)
{
    if (*args == '\0' || demos_run_one(args) < 0) {
        kprintf("usage: crash <demo>   (catch and int3 survive; the rest halt)\n");
        demos_list();
    }
}

static void cmd_showkeys(const char *args)
{
    int on = strcmp(args, "off") != 0;
    kbd_set_showkeys(on);
    kprintf("showkeys %s%s\n", on ? "on" : "off",
            on ? " - type 'showkeys off' (you will see the scancodes)" : "");
}

static void cmd_info(const char *args)
{
    (void)args;
    if (boot_info)
        multiboot_print_info(boot_info);
    cpu_print_info();
}

static void cmd_heap(const char *args)
{
    (void)args;
    heap_dump();
}

/* "1234", "0x1f00" -> number. Returns 0 if the text is not a number. */
static int parse_number(const char *s, uint32_t *out)
{
    uint32_t v = 0, base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s += 2;
    }
    if (*s == '\0')
        return 0;
    for (; *s && *s != ' '; s++) {
        uint32_t d;
        if (*s >= '0' && *s <= '9')                    d = (uint32_t)(*s - '0');
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = (uint32_t)(*s - 'a' + 10);
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = (uint32_t)(*s - 'A' + 10);
        else return 0;
        v = v * base + d;
    }
    *out = v;
    return 1;
}

static void cmd_meminfo(const char *args)
{
    (void)args;
    pmm_print_stats();
    pmm_print_map();
    struct heap_stats st;
    heap_get_stats(&st);
    kprintf("kernel heap: %u KiB mapped at %#x, %u bytes in %u blocks used, "
            "%u free\n", (unsigned)(st.heap_bytes / 1024), (unsigned)KHEAP_START,
            (unsigned)st.used_bytes, st.used_blocks, (unsigned)st.free_bytes);
}

static void cmd_translate(const char *args)
{
    uint32_t va, pa;
    if (!parse_number(args, &va)) {
        kprintf("usage: translate <virtual address>, e.g. translate 0xb8000\n");
        return;
    }
    kprintf("virtual %#010x: PD index %u, PT index %u, offset %#x\n",
            (unsigned)va, (unsigned)PD_INDEX(va), (unsigned)PT_INDEX(va),
            (unsigned)PAGE_OFFSET(va));
    if (!(pd_view()[PD_INDEX(va)] & PG_PRESENT)) {
        kprintf("  no page table for this 4 MiB region: unmapped\n");
        return;
    }
    if (vmm_translate(va, &pa) != 0) {
        kprintf("  page table present, but this page is unmapped\n");
        return;
    }
    uint32_t f = vmm_flags(va);
    kprintf("  -> physical %#010x  [%s %s %s%s]\n", (unsigned)pa,
            (f & PG_WRITE) ? "read/write" : "read-only",
            (f & PG_USER) ? "user" : "kernel",
            (f & PG_ACCESSED) ? "accessed" : "not accessed",
            (f & PG_DIRTY) ? " dirty" : "");
}

static void cmd_paging(const char *args)
{
    (void)args;
    paging_dump();
}

static void cmd_alloc(const char *args)
{
    uint32_t n;
    if (!parse_number(args, &n) || n == 0) {
        kprintf("usage: alloc <bytes>\n");
        return;
    }
    void *p = kmalloc(n);
    kprintf("kmalloc(%u) = %p\n", (unsigned)n, p);
}

static void cmd_free(const char *args)
{
    uint32_t a;
    if (!parse_number(args, &a)) {
        kprintf("usage: free <address from 'alloc'>  (a wrong one panics!)\n");
        return;
    }
    kfree((void *)(uintptr_t)a);
    kprintf("freed %#x\n", (unsigned)a);
}

/* ---- Day 29: colours ------------------------------------------------ */
static const char *const color_names[16] = {
    "black", "blue", "green", "cyan", "red", "magenta", "brown", "lightgrey",
    "darkgrey", "lightblue", "lightgreen", "lightcyan", "lightred",
    "lightmagenta", "yellow", "white",
};

static void cmd_theme(const char *args)
{
    if (*args) {
        if (theme_set(args) != 0) {
            kprintf("no theme called '%s'\n", args);
            return;
        }
        kprintf("theme \033[95m%s\033[0m: %s\n", theme_current()->name,
                theme_current()->description);
        return;
    }
    kprintf("themes (use: theme <name>):\n");
    for (unsigned i = 0; i < theme_count(); i++) {
        const struct theme *t = theme_get(i);
        kprintf("  %s %-10s\033[0m %s\n",
                t == theme_current() ? "\033[93m\x10" : " ", t->name, t->description);
    }
}

/* Every colour as a swatch, with its number, name and the RGB value the
 * DAC really holds right now (read back from the hardware). */
static void cmd_colors(const char *args)
{
    (void)args;
    uint8_t saved = vga_get_color();
    for (unsigned i = 0; i < 16; i++) {
        uint8_t r, g, b;
        vga_get_rgb((uint8_t)i, &r, &g, &b);
        kprintf("  %2u ", i);
        vga_set_color(VGA_COLOR_BLACK, (uint8_t)i);
        kputs("      ");
        vga_set_attr(saved);
        kputc(' ');
        /* the name in its own colour, unless that is the background */
        vga_set_color(i == (unsigned)(saved >> 4) ? (saved & 0x0F) : (uint8_t)i,
                      saved >> 4);
        kprintf("%-13s", color_names[i]);
        vga_set_attr(saved);
        kprintf(" #%02x%02x%02x%s", r, g, b, i % 2 ? "\n" : "   ");
    }
    kprintf("theme '%s'. The same numbers, other RGB values: try 'theme amber'.\n",
            theme_current()->name);
}

static void cmd_dmesg(const char *args)
{
    (void)args;
    console_dmesg();
}

static void cmd_logo(const char *args)
{
    (void)args;
    splash_welcome();
}

/* ---- Day 30: history -------------------------------------------------- */
static void cmd_history(const char *args)
{
    (void)args;
    unsigned first = hist_first_number(&history);
    for (unsigned n = first; n <= history.added; n++)
        kprintf("  \033[90m%4u\033[0m  %s\n", n, hist_number(&history, n));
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
    { "info",   "boot information and CPU",              cmd_info   },
    { "tables", "dump a CPU table: tables gdt|idt",      cmd_tables },
    { "crash",  "run a demo: crash div0 | ud | catch...", cmd_crash  },
    { "showkeys", "print raw scancodes: showkeys [off]", cmd_showkeys },
    { "meminfo", "physical memory and heap usage",       cmd_meminfo },
    { "paging", "list the page directory",               cmd_paging },
    { "translate", "virtual -> physical: translate 0xb8000", cmd_translate },
    { "heap",   "list kernel heap blocks",               cmd_heap   },
    { "alloc",  "kmalloc N bytes and print the pointer", cmd_alloc  },
    { "free",   "kfree an address from 'alloc'",         cmd_free   },
    { "theme",  "colour theme: theme [name]",            cmd_theme  },
    { "colors", "show the 16 colours and their RGB",     cmd_colors },
    { "dmesg",  "show the kernel log again",             cmd_dmesg  },
    { "logo",   "the welcome screen",                    cmd_logo   },
    { "history", "commands you typed (!! and !n repeat)", cmd_history },
    { "reboot", "reset the machine (also Ctrl+Alt+Del)", cmd_reboot },
};
#define NCOMMANDS (sizeof commands / sizeof commands[0])

static void cmd_help(const char *args)
{
    (void)args;
    for (unsigned i = 0; i < NCOMMANDS; i++)
        kprintf("  \033[96m%-9s\033[0m %s\n", commands[i].name, commands[i].help);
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

/* Tab completion source for the first word: the command names. */
static const char *command_names(unsigned i, void *ctx)
{
    (void)ctx;
    return i < NCOMMANDS ? commands[i].name : NULL;
}

/* "!!" = the previous command, "!12" = command number 12 (see `history`).
 * Returns 0 if the line was not a history reference, -1 if it was a bad
 * one. The expanded line replaces the "!" entry in the history, as in bash. */
static int expand_history(char *line, size_t size)
{
    if (line[0] != '!')
        return 0;
    const char *found = NULL;
    if (line[1] == '!') {
        found = hist_back(&history, 1);          /* 0 is the "!!" itself */
    } else {
        unsigned n = 0;
        for (const char *p = line + 1; *p >= '0' && *p <= '9'; p++)
            n = n * 10 + (unsigned)(*p - '0');
        found = hist_number(&history, n);
    }
    if (!found || found[0] == '!') {
        kprintf("%s: event not found\n", line);
        return -1;
    }
    strncpy(line, found, size - 1);
    line[size - 1] = '\0';
    kprintf("\033[90m%s\033[0m\n", line);       /* show what will run */
    history.added--;                              /* replace the "!" line */
    hist_add(&history, line);
    return 1;
}

void monitor_run(const struct multiboot_info *mbi)
{
    char line[HIST_LEN];
    const struct rl_config rl = { &history, command_names, NULL, NULL };

    boot_info = mbi;
    console_log_boot_done();
    splash_welcome();
    for (;;) {
        if (kreadline_ex(PROMPT, line, sizeof line, &rl) < 0)
            continue;
        if (expand_history(line, sizeof line) < 0)
            continue;
        run(line);
    }
}
