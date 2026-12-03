/* src/kernel/readline.c - read one line of text, with editing.
 *
 * Day 20 had Backspace, Ctrl-U/L/C. Day 30 makes it a real line editor:
 *
 *   Left/Right  Home/End  Ctrl-A/Ctrl-E   move inside the line
 *   Delete  Backspace                     delete under / left of cursor
 *   Ctrl-K  Ctrl-U  Ctrl-W                kill to end / whole line / word
 *   Up/Down                               walk through the history
 *   Tab                                   complete a command or file name
 *   PgUp/PgDn                             scroll back through old output
 *   Ctrl-L  Ctrl-C  Enter                 clear / abandon / finish
 *
 * The logic lives in lib/lineedit.c; this file only maps keys to it and
 * REDRAWS. Redrawing uses ANSI escapes (ESC[nD = cursor left n,
 * ESC[J = erase to the end of the screen), which both the VGA driver and
 * a Linux terminal understand, so editing works the same on both.
 *
 * Arrow keys reach us two ways:
 *   PS/2 keyboard  -> one byte, the keycode (KEY_UP = 0xC8, ...)
 *   serial terminal-> ESC [ A   (three bytes: a VT100 escape sequence)
 * A small state machine turns the second form into the first. */
#include <stddef.h>
#include "console.h"
#include "input.h"
#include "keymap.h"
#include "readline.h"
#include "string.h"
#include "vga.h"

#define CTRL(c) ((c) & 0x1F)
#define ESC     0x1B

/* ---- input: bytes -> keys ------------------------------------------------ */
static int read_key(void)
{
    int c = input_getc();
    if (c != ESC)
        return c;
    int c2 = input_getc();
    if (c2 != '[' && c2 != 'O')
        return c2;                    /* a lone Esc key: drop it */
    int c3 = input_getc();
    switch (c3) {
    case 'A': return KEY_UP;
    case 'B': return KEY_DOWN;
    case 'C': return KEY_RIGHT;
    case 'D': return KEY_LEFT;
    case 'H': return KEY_HOME;
    case 'F': return KEY_END;
    }
    if (c3 >= '0' && c3 <= '9') {     /* ESC [ n ~ */
        int n = c3 - '0', c4;
        while ((c4 = input_getc()) >= '0' && c4 <= '9')
            n = n * 10 + (c4 - '0');
        switch (n) {
        case 1: case 7: return KEY_HOME;
        case 4: case 8: return KEY_END;
        case 3:         return KEY_DELETE;
        case 5:         return KEY_PGUP;
        case 6:         return KEY_PGDN;
        }
    }
    return 0;                         /* something we don't know: ignore */
}

/* ---- output: keep the screen in step with the buffer -------------------- */
struct rl {
    struct lineedit le;
    const char     *prompt;
    size_t          shown_pos;        /* where the screen cursor is, in the line */
};

static void cursor_left(size_t n)
{
    if (n)
        kprintf("\033[%uD", (unsigned)n);
}

/* Redraw from the start of the line: text, erase leftovers, cursor back. */
static void refresh(struct rl *r)
{
    cursor_left(r->shown_pos);
    kputs(r->le.buf);
    kputs("\033[J");
    cursor_left(r->le.len - r->le.pos);
    r->shown_pos = r->le.pos;
}

static void reprint(struct rl *r)    /* prompt + line, after other output */
{
    kputs(r->prompt);
    r->shown_pos = r->le.len;
    kputs(r->le.buf);
    cursor_left(r->le.len - r->le.pos);
    r->shown_pos = r->le.pos;
}

/* ---- Tab ------------------------------------------------------------------ */
static void do_complete(struct rl *r, const struct rl_config *cfg)
{
    size_t ws = r->le.pos;
    while (ws > 0 && r->le.buf[ws - 1] != ' ')
        ws--;
    int first = 1;
    for (size_t i = 0; i < ws; i++)
        if (r->le.buf[i] != ' ')
            first = 0;
    complete_source src = first ? cfg->first_word : cfg->other_words;
    if (!src)
        return;
    if (!first && cfg->set_dir) {        /* "docs/ke": complete "ke" in docs/ */
        size_t slash = r->le.pos;
        while (slash > ws && r->le.buf[slash - 1] != '/')
            slash--;
        cfg->set_dir(r->le.buf + ws, slash - ws, cfg->ctx);
        ws = slash;
    }

    size_t plen = r->le.pos - ws;
    struct completion c;
    complete(r->le.buf + ws, plen, src, cfg->ctx, &c);
    if (c.matches == 0)
        return;
    if (c.common > plen || c.matches == 1) {
        for (size_t i = plen; i < c.common; i++)
            le_insert(&r->le, c.first[i]);
        if (c.matches == 1 && c.first[c.common - 1] != '/')
            le_insert(&r->le, ' ');      /* a directory: keep typing the path */
        refresh(r);
        return;
    }
    /* several matches and nothing more in common: list them */
    kputc('\n');
    const char *cand;
    unsigned shown = 0;
    for (unsigned i = 0; (cand = src(i, cfg->ctx)) != NULL; i++) {
        if (strncmp(cand, r->le.buf + ws, plen) != 0)
            continue;
        kprintf("\033[96m%-15s\033[0m%s", cand, ++shown % 5 ? " " : "\n");
    }
    if (shown % 5)
        kputc('\n');
    reprint(r);
}

/* ---- the loop -------------------------------------------------------------- */
int kreadline_ex(const char *prompt, char *buf, size_t size,
                 const struct rl_config *cfg)
{
    static const struct rl_config none;
    struct rl r;
    char scratch[HIST_LEN];          /* the new line, while browsing history */
    int hist_idx = -1;               /* -1 = editing the new line            */

    if (!cfg)
        cfg = &none;
    le_init(&r.le, buf, size);
    r.prompt = prompt;
    r.shown_pos = 0;
    kputs(prompt);

    for (;;) {
        int c = read_key();

        switch (c) {
        case '\n': case '\r':
            le_end(&r.le);
            refresh(&r);
            kputc('\n');
            if (cfg->hist)
                hist_add(cfg->hist, buf);
            return (int)r.le.len;
        case CTRL('C'):
            le_end(&r.le);
            refresh(&r);
            kputs("^C\n");
            le_kill_line(&r.le);
            return -1;
        case '\b': case 0x7F:        /* 0x7F: Backspace from a terminal */
            if (le_backspace(&r.le))
                refresh(&r);
            break;
        case KEY_DELETE: case CTRL('D'):
            if (le_delete(&r.le))
                refresh(&r);
            break;
        case KEY_LEFT:  case CTRL('B'): le_move(&r.le, -1); refresh(&r); break;
        case KEY_RIGHT: case CTRL('F'): le_move(&r.le, 1);  refresh(&r); break;
        case KEY_HOME:  case CTRL('A'): le_home(&r.le);     refresh(&r); break;
        case KEY_END:   case CTRL('E'): le_end(&r.le);      refresh(&r); break;
        case CTRL('K'): le_kill_to_end(&r.le); refresh(&r); break;
        case CTRL('U'): le_kill_line(&r.le);   refresh(&r); break;
        case CTRL('W'): le_kill_word(&r.le);   refresh(&r); break;
        case CTRL('L'):
            kputs("\033[2J");
            reprint(&r);
            break;
        case KEY_PGUP: vga_scrollback(VGA_HEIGHT / 2);  break;
        case KEY_PGDN: vga_scrollback(-(VGA_HEIGHT / 2)); break;
        case '\t':
            do_complete(&r, cfg);
            break;
        case KEY_UP:
            if (cfg->hist && hist_back(cfg->hist, (unsigned)(hist_idx + 1))) {
                if (hist_idx == -1) {
                    strncpy(scratch, buf, sizeof scratch - 1);
                    scratch[sizeof scratch - 1] = '\0';
                }
                le_set(&r.le, hist_back(cfg->hist, (unsigned)++hist_idx));
                refresh(&r);
            }
            break;
        case KEY_DOWN:
            if (cfg->hist && hist_idx >= 0) {
                hist_idx--;
                le_set(&r.le, hist_idx < 0 ? scratch
                                           : hist_back(cfg->hist, (unsigned)hist_idx));
                refresh(&r);
            }
            break;
        default:
            if (c < ' ' || c > '~')  /* other control bytes / keys: ignore */
                break;
            if (!le_insert(&r.le, (char)c))
                break;
            if (r.le.pos == r.le.len) {   /* typing at the end: just echo */
                kputc((char)c);
                r.shown_pos++;
            } else {
                refresh(&r);
            }
            break;
        }
    }
}

int kreadline(const char *prompt, char *buf, size_t size)
{
    return kreadline_ex(prompt, buf, size, NULL);
}
