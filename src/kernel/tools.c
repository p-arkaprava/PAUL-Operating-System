/* src/kernel/tools.c - the "tools" command group (Day 32).
 *
 *   calc date cal uname sysinfo lspci beep play random fact */
#include <stdint.h>
#include "calc.h"
#include "console.h"
#include "cpu.h"
#include "datetime.h"
#include "display.h"
#include "format.h"
#include "heap.h"
#include "pci.h"
#include "pmm.h"
#include "random.h"
#include "ramfs.h"
#include "rtc.h"
#include "shell.h"
#include "speaker.h"
#include "string.h"
#include "theme.h"
#include "timer.h"
#include "version.h"
#include "vga.h"

/* ---- calc --------------------------------------------------------------- */
static void print_binary(uint64_t v)
{
    int top = 63;
    while (top > 0 && !((v >> top) & 1))
        top--;
    kputs("0b");
    for (int b = top; b >= 0; b--) {
        kputc((char)('0' + ((v >> b) & 1)));
        if (b && b % 4 == 0)
            kputc('_');
    }
}

static void cmd_calc(const char *args)
{
    if (!*args) {
        kprintf("usage: calc <expression>   e.g. calc (1<<12) * 3 + 0x10\n"
                "operators: + - * / %% ** << >> & | ^ ~ ( )   "
                "numbers: 42 0x2a 0b101010 'A'\n");
        return;
    }
    int64_t v;
    const char *err;
    int pos;
    if (calc_eval(args, &v, &err, &pos) != 0) {
        /* point at the problem, under the text as it was typed */
        kprintf("  %s\n  %*s\033[91m^ %s\033[0m\n", args, pos, "", err);
        return;
    }
    kprintf("\033[93m= %lld\033[0m   \033[90m0x%llx  ", (long long)v,
            (unsigned long long)v);
    if (v >= 0 && v < 65536)
        print_binary((uint64_t)v);
    kputs("\033[0m\n");
}

/* ---- date and calendar ------------------------------------------------------ */
static void cmd_date(const char *args)
{
    (void)args;
    struct rtc_time t;
    rtc_read(&t);
    kprintf("%s, %u %s %u   \033[93m%02u:%02u:%02u\033[0m  (UTC)\n",
            weekday_name(day_of_week(t.year, t.month, t.day)), t.day,
            month_name(t.month), t.year, t.hour, t.minute, t.second);
}

static void cmd_cal(const char *args)
{
    struct rtc_time t;
    rtc_read(&t);
    int year = t.year, month = t.month;
    uint32_t a, b;
    char buf[32], *rest = buf;
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    char *w1 = next_word(&rest), *w2 = next_word(&rest);
    if (*w1 && parse_number(w1, &a) && a >= 1 && a <= 12) {
        month = (int)a;
        if (*w2 && parse_number(w2, &b) && b > 0)
            year = (int)b;
    } else if (*w1) {
        kprintf("usage: cal [month [year]]\n");
        return;
    }

    char title[32];
    ksnprintf(title, sizeof title, "%s %d", month_name(month), year);
    unsigned pad = (20 - (unsigned)strlen(title)) / 2;
    kprintf("%*s\033[93m%s\033[0m\n", (int)pad, "", title);
    kputs("\033[96mSu Mo Tu We Th Fr Sa\033[0m\n");
    int first = day_of_week(year, month, 1);
    int days = days_in_month(year, month);
    for (int i = 0; i < first; i++)
        kputs("   ");
    for (int d = 1; d <= days; d++) {
        int today = year == t.year && month == t.month && d == t.day;
        int weekend = (first + d - 1) % 7 == 0 || (first + d - 1) % 7 == 6;
        kprintf("%s%2d\033[0m%s", today ? "\033[30;103m" : weekend ? "\033[90m" : "",
                d, (first + d) % 7 == 0 ? "\n" : " ");
    }
    if ((first + days) % 7)
        kputc('\n');
}

/* ---- about the machine ------------------------------------------------------ */
static void cmd_uname(const char *args)
{
    (void)args;
    kprintf("Paul OS %s i686 (built %s %s)\n", PAULOS_VERSION, __DATE__, __TIME__);
}

static void bar(unsigned used, unsigned total, unsigned width)
{
    unsigned fill = total ? (unsigned)((uint64_t)used * width / total) : 0;
    if (used && !fill)
        fill = 1;
    kputs("\033[92m");
    for (unsigned i = 0; i < width; i++) {
        if (i == fill)
            kputs("\033[90m");
        kputc(i < fill ? '\xDB' : '\xB0');
    }
    kputs("\033[0m");
}

static void cmd_sysinfo(const char *args)
{
    (void)args;
    static const char *const logo[] = {          /* a stylised "P" chip */
        "\033[96m \xDC\xDC\xDC\xDC\xDC\xDC\xDC\xDC\xDC\xDC ",
        "\033[96m \xDB\xDB\xDB\xDB\xDB\xDB\xDB\xDB\xDC  ",
        "\033[94m \xDB\xDB\xDB   \xDB\xDB\xDB  ",
        "\033[94m \xDB\xDB\xDB\xDB\xDB\xDB\xDB\xDB\xDF  ",
        "\033[95m \xDB\xDB\xDB        ",
        "\033[95m \xDB\xDB\xDB  \033[93mOS\033[95m    ",
        "\033[91m \xDF\xDF\xDF\xDF\xDF\xDF\xDF\xDF\xDF\xDF ",
        "            ",
        "            ",
        "            ",
        "            ",
    };
    char cpu[49];
    struct heap_stats hs;
    struct fs_usage fu;
    struct pci_device pci[32];
    unsigned up = (unsigned)(timer_uptime_ms() / 1000);
    unsigned total = pmm_total_frames(), used = pmm_used_frames();
    cpu_brand(cpu);
    heap_get_stats(&hs);
    fs_usage(fs_root(), &fu);
    int npci = pci_scan(pci, 32);

    const char *info[11];
    char l[11][96];
    ksnprintf(l[0], 96, "\033[92mpaul\033[0m@\033[96mos\033[0m");
    ksnprintf(l[1], 96, "\033[90m-------\033[0m");
    ksnprintf(l[2], 96, "\033[93mOS\033[0m       Paul OS %s (i686)", PAULOS_VERSION);
    ksnprintf(l[3], 96, "\033[93mKernel\033[0m   monolithic, ring 0, C + asm");
    ksnprintf(l[4], 96, "\033[93mUptime\033[0m   %uh %um %us", up / 3600, up / 60 % 60, up % 60);
    ksnprintf(l[5], 96, "\033[93mCPU\033[0m      %.36s (~%u MHz)", cpu, cpu_mhz());
    ksnprintf(l[6], 96, "\033[93mMemory\033[0m   %u.%u / %u MiB  ", used / 256,
              used % 256 * 10 / 256, total / 256);
    ksnprintf(l[7], 96, "\033[93mHeap\033[0m     %u KiB, %u blocks in use",
              (unsigned)(hs.heap_bytes / 1024), hs.used_blocks);
    ksnprintf(l[8], 96, "\033[93mFiles\033[0m    %u files, %u dirs in ramfs", fu.files, fu.dirs + 1);
    if (display_is_graphics())
        ksnprintf(l[9], 96, "\033[93mDisplay\033[0m  1024x768x32 desktop, theme %s",
                  theme_current()->name);
    else
        ksnprintf(l[9], 96, "\033[93mDisplay\033[0m  VGA text 80x25, theme %s",
                  theme_current()->name);
    ksnprintf(l[10], 96, "\033[93mDevices\033[0m  %d on the PCI bus", npci);
    for (int i = 0; i < 11; i++)
        info[i] = l[i];

    kputc('\n');
    for (int i = 0; i < 11; i++) {
        kprintf("  %s\033[0m  %s", logo[i], info[i]);
        if (i == 6)
            bar(used, total, 16);
        kputc('\n');
    }
    kputs("                ");
    uint8_t saved = vga_get_color();
    for (uint8_t c = 0; c < 16; c++) {           /* the palette, like neofetch */
        vga_set_color(c, c);
        kputs("\xDB\xDB");
    }
    vga_set_attr(saved);
    kputs("\n\n");
}

static void cmd_lspci(const char *args)
{
    (void)args;
    struct pci_device d[32];
    int n = pci_scan(d, 32);
    for (int i = 0; i < n && i < 32; i++) {
        const char *name = pci_device_name(d[i].vendor, d[i].device);
        kprintf("\033[90m%02x:%02x.%u\033[0m \033[96m%04x:%04x\033[0m %-22s %.33s\n",
                d[i].bus, d[i].dev, d[i].func, d[i].vendor, d[i].device,
                pci_class_name(d[i].class_code, d[i].subclass), name ? name : "");
        for (int b = 0; b < 6; b++) {
            if (!d[i].bar[b])
                continue;
            if (d[i].bar[b] & 1)
                kprintf("            BAR%d: I/O ports at %#x\n", b,
                        (unsigned)(d[i].bar[b] & ~3u));
            else
                kprintf("            BAR%d: memory at %#010x%s\n", b,
                        (unsigned)(d[i].bar[b] & ~15u),
                        (d[i].bar[b] & 8) ? " (prefetchable)" : "");
        }
    }
    kprintf("%d device%s\n", n, n == 1 ? "" : "s");
}

/* ---- sound ------------------------------------------------------------------- */
static void cmd_beep(const char *args)
{
    uint32_t hz = 880, ms = 200;
    char buf[32], *rest = buf;
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    char *a = next_word(&rest), *b = next_word(&rest);
    if (*a) parse_number(a, &hz);
    if (*b) parse_number(b, &ms);
    if (hz < 20 || hz > 20000 || ms > 5000) {
        kprintf("usage: beep [hz 20-20000] [ms up to 5000]\n");
        return;
    }
    kprintf("beep: %u Hz for %u ms (PIT channel 2 divisor %u)\n", (unsigned)hz,
            (unsigned)ms, (unsigned)pit_divisor_for(hz));
    speaker_beep(hz, ms);
}

/* Notes as frequencies (Hz): C4 = 262 ... C6 = 1047. 0 = a rest. */
enum { C4 = 262, D4 = 294, E4 = 330, F4 = 349, G4 = 392, A4 = 440, B4 = 494,
       C5 = 523, D5 = 587, E5 = 659, G5 = 784, C6 = 1047, REST = 0 };
struct note { uint16_t hz, ms; };

static const struct note scale[] = {
    {C4,180},{D4,180},{E4,180},{F4,180},{G4,180},{A4,180},{B4,180},{C5,360},
    {B4,180},{A4,180},{G4,180},{F4,180},{E4,180},{D4,180},{C4,360}, {0,0} };
static const struct note boot[] = {              /* Paul OS's own jingle */
    {C5,120},{E5,120},{G5,120},{C6,300},{REST,80},{G5,120},{C6,450}, {0,0} };
static const struct note alarm[] = {
    {A4,150},{E5,150},{A4,150},{E5,150},{A4,150},{E5,150}, {0,0} };

static void cmd_play(const char *args)
{
    const struct note *tune = strcmp(args, "scale") == 0 ? scale
                            : strcmp(args, "alarm") == 0 ? alarm
                            : strcmp(args, "boot") == 0 || !*args ? boot : 0;
    if (!tune) {
        kprintf("usage: play [boot | scale | alarm]\n");
        return;
    }
    for (; tune->ms; tune++) {
        kputc(tune->hz ? '\x0E' : '.');            /* a little note symbol */
        speaker_beep(tune->hz, tune->ms);
        timer_sleep_ms(20);                        /* gap between notes */
    }
    kputc('\n');
}

/* ---- random numbers and facts ----------------------------------------------- */
/* xorshift32 (George Marsaglia, 2003): three shifts and XORs give a full
 * period of 2^32-1. Not cryptographic, but plenty for games. Seeded from
 * the CPU's cycle counter, which differs on every run. */
static uint32_t rng_state;

uint32_t krandom(void)
{
    if (!rng_state)
        rng_state = (uint32_t)rdtsc() | 1;
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_state = x;
}

static void cmd_random(const char *args)
{
    uint32_t max = 100;
    if (*args && (!parse_number(args, &max) || max == 0)) {
        kprintf("usage: random [max]\n");
        return;
    }
    kprintf("%u\n", (unsigned)(krandom() % max + (max > 1 ? 1 : 0)));
}

static const char *const facts[] = {
    "The PIT's clock, 1193182 Hz, is a third of the NTSC colour-burst frequency: "
    "IBM reused one crystal for the CPU and the TV signal.",
    "Text cell 0 of the screen is at physical address 0xB8000 - memory that "
    "belongs to the video card, not to RAM.",
    "Paging uses a two-level table: 1024 page tables x 1024 pages x 4 KiB = 4 GiB.",
    "The A20 line exists because the 8086 wrapped addresses at 1 MiB and some "
    "DOS programs depended on it.",
    "Ctrl+Alt+Del works here by asking the KEYBOARD controller to pulse the CPU's "
    "reset line.",
    "A triple fault (an exception while handling a double fault) makes the CPU "
    "reset itself - that is why early OS bugs look like reboots.",
    "The 8259 PIC was designed in 1976; every PC still emulates two of them.",
    "Our heap's 0xC0000000 address is virtual: the frames behind it can be "
    "anywhere in physical memory.",
    "The first x86 instruction after power-on runs at 0xFFFFFFF0, 16 bytes below 4 GiB.",
    "HLT stops the CPU until the next interrupt: idle time for us, power saving for laptops.",
    "Code page 437 - the PC's character set - has box-drawing characters because "
    "1981 programs drew their user interfaces with text.",
    "On x86, a far jump is the only way to reload CS: there is no 'mov cs'.",
    "Multiboot lets GRUB load our kernel without a line of 16-bit boot code.",
    "Ring 0 is the kernel, ring 3 is user programs; rings 1 and 2 are almost never used.",
};

static void cmd_fact(const char *args)
{
    (void)args;
    unsigned n = sizeof facts / sizeof facts[0];
    kprintf("\033[93m\x04\033[0m %s\n", facts[krandom() % n]);
}

static const struct command cmds[] = {
    { "calc",    "calculator: calc 2+3*4, calc 0xff<<4",  cmd_calc    },
    { "date",    "today's date and time",                 cmd_date    },
    { "cal",     "a calendar: cal [month [year]]",        cmd_cal     },
    { "uname",   "the system name and version",           cmd_uname   },
    { "sysinfo", "a summary of this machine",             cmd_sysinfo },
    { "lspci",   "list the PCI devices",                  cmd_lspci   },
    { "beep",    "beep [hz] [ms] on the PC speaker",      cmd_beep    },
    { "play",    "play [boot | scale | alarm]",           cmd_play    },
    { "random",  "a random number: random [max]",         cmd_random  },
    { "fact",    "a random fact about PCs and OSes",      cmd_fact    },
};

const struct command_group tool_commands = {
    "tools", cmds, sizeof cmds / sizeof cmds[0]
};
