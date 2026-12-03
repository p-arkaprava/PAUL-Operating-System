/* src/kernel/editor.c - `edit`, a full-screen text editor (Day 33).
 *
 * The text is ONE flat buffer of bytes with '\n' between lines, and the
 * cursor is an offset into it. Lines, columns and scrolling are worked
 * out from the buffer each time we draw. For files of a few KiB that is
 * instant, and it keeps the editor small; big editors use a GAP BUFFER or
 * a PIECE TABLE so typing doesn't move the rest of the file every time.
 *
 * The screen:   row 0       the kernel's status bar (unchanged)
 *               rows 1..23  text, with a line-number gutter
 *               row 24      the editor's own bar: name, position, keys
 *
 * It draws with vga_put_at() directly: a full-screen program owns the
 * screen, so it doesn't go through the scrolling console. (That is also
 * why the editor shows only in the QEMU window, not on serial.) */
#include <stddef.h>
#include <stdint.h>
#include "console.h"
#include "editor.h"
#include "format.h"
#include "heap.h"
#include "keymap.h"
#include "ramfs.h"
#include "readline.h"
#include "shell.h"
#include "string.h"
#include "vga.h"

#define CTRL(c)   ((c) & 0x1F)
#define TOP       1                      /* first text row               */
#define ROWS      (VGA_HEIGHT - 2)       /* 23 text rows                 */
#define GUTTER    5                      /* "1234 "                      */
#define COLS      (VGA_WIDTH - GUTTER)
#define MAX_SIZE  (64 * 1024)

#define A_TEXT    vga_attr(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK)
#define A_GUTTER  vga_attr(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK)
#define A_CURLINE vga_attr(VGA_COLOR_YELLOW, VGA_COLOR_BLACK)
#define A_COMMENT vga_attr(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK)
#define A_MORE    vga_attr(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLACK)
#define A_BAR     vga_attr(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_CYAN)
#define A_BARKEY  vga_attr(VGA_COLOR_WHITE, VGA_COLOR_BLUE)

struct editor {
    char   *text;
    size_t  len, cap;
    size_t  cur;                 /* cursor offset                         */
    size_t  top_line;            /* first line shown                      */
    size_t  left_col;            /* horizontal scroll                     */
    size_t  want_col;            /* column Up/Down try to keep            */
    int     modified;
    int     quit_armed;          /* Ctrl-Q once more to discard changes   */
    char    path[FS_PATH_MAX];
    char    message[64];
};

/* ---- the buffer ---------------------------------------------------------- */
static size_t line_start(const struct editor *e, size_t pos)
{
    while (pos > 0 && e->text[pos - 1] != '\n')
        pos--;
    return pos;
}

static size_t line_end(const struct editor *e, size_t pos)
{
    while (pos < e->len && e->text[pos] != '\n')
        pos++;
    return pos;
}

static size_t line_of(const struct editor *e, size_t pos)
{
    size_t n = 0;
    for (size_t i = 0; i < pos; i++)
        n += e->text[i] == '\n';
    return n;
}

static size_t offset_of_line(const struct editor *e, size_t line)
{
    size_t pos = 0;
    while (line > 0 && pos < e->len) {
        if (e->text[pos++] == '\n')
            line--;
    }
    return pos;
}

static int insert(struct editor *e, char c)
{
    if (e->len + 1 > e->cap) {
        if (e->cap >= MAX_SIZE)
            return 0;
        size_t cap = e->cap * 2;
        char *p = krealloc(e->text, cap);
        if (!p)
            return 0;
        e->text = p;
        e->cap = cap;
    }
    memmove(e->text + e->cur + 1, e->text + e->cur, e->len - e->cur);
    e->text[e->cur++] = c;
    e->len++;
    e->modified = 1;
    return 1;
}

static void delete_at(struct editor *e, size_t pos)
{
    if (pos >= e->len)
        return;
    memmove(e->text + pos, e->text + pos + 1, e->len - pos - 1);
    e->len--;
    e->modified = 1;
}

/* ---- drawing --------------------------------------------------------------- */
static void put_text(size_t col, size_t row, const char *s, uint8_t attr)
{
    while (*s && col < VGA_WIDTH)
        vga_put_at(col++, row, *s++, attr);
}

static void draw(struct editor *e)
{
    size_t cur_line = line_of(e, e->cur);
    size_t cur_col = e->cur - line_start(e, e->cur);

    /* keep the cursor on screen */
    if (cur_line < e->top_line)
        e->top_line = cur_line;
    if (cur_line >= e->top_line + ROWS)
        e->top_line = cur_line - ROWS + 1;
    if (cur_col < e->left_col)
        e->left_col = cur_col;
    if (cur_col >= e->left_col + COLS - 1)
        e->left_col = cur_col - COLS + 2;

    size_t total_lines = line_of(e, e->len) + 1;
    size_t pos = offset_of_line(e, e->top_line);
    for (size_t r = 0; r < ROWS; r++) {
        size_t line = e->top_line + r, row = TOP + r;
        vga_fill(0, row, VGA_WIDTH, 1, ' ', A_TEXT);
        if (line >= total_lines) {
            vga_put_at(GUTTER - 2, row, '~', A_GUTTER);    /* past the end */
            continue;
        }
        char num[8];
        ksnprintf(num, sizeof num, "%4u", (unsigned)(line + 1));
        put_text(0, row, num, line == cur_line ? A_CURLINE : A_GUTTER);

        size_t end = line_end(e, pos);
        size_t first = pos;
        while (first < end && e->text[first] == ' ')
            first++;
        int comment = first < end && (e->text[first] == '#' ||
                      (first + 1 < end && e->text[first] == '/' && e->text[first + 1] == '/'));
        for (size_t c = e->left_col; c < e->left_col + COLS && pos + c < end; c++)
            vga_put_at(GUTTER + c - e->left_col, row, e->text[pos + c],
                       comment ? A_COMMENT : A_TEXT);
        if (end - pos > e->left_col + COLS)
            vga_put_at(VGA_WIDTH - 1, row, '\xAF', A_MORE);  /* line goes on */
        if (e->left_col && end - pos > 0)
            vga_put_at(GUTTER, row, '\xAE', A_MORE);
        pos = end + 1;
    }

    /* bottom bar */
    char bar[96];
    size_t row = VGA_HEIGHT - 1;
    vga_fill(0, row, VGA_WIDTH, 1, ' ', A_BAR);
    ksnprintf(bar, sizeof bar, " %s%s  Ln %u, Col %u  %u bytes", e->path,
              e->modified ? " *" : "", (unsigned)(cur_line + 1),
              (unsigned)(cur_col + 1), (unsigned)e->len);
    put_text(0, row, bar, A_BAR);
    if (e->message[0]) {
        put_text(46, row, e->message, vga_attr(VGA_COLOR_WHITE, VGA_COLOR_RED));
    } else {
        put_text(52, row, " ^S", A_BARKEY);
        put_text(55, row, " save ", A_BAR);
        put_text(61, row, " ^Q", A_BARKEY);
        put_text(64, row, " quit ", A_BAR);
        put_text(70, row, " ^K", A_BARKEY);
        put_text(73, row, " cut ", A_BAR);
    }
    vga_set_cursor(GUTTER + cur_col - e->left_col, TOP + cur_line - e->top_line);
}

/* ---- keys ------------------------------------------------------------------- */
static void move_vertical(struct editor *e, long lines)
{
    size_t line = line_of(e, e->cur);
    long target = (long)line + lines;
    if (target < 0)
        target = 0;
    size_t start = offset_of_line(e, (size_t)target);
    if (start > e->len)
        start = e->len;
    size_t end = line_end(e, start);
    e->cur = start + (e->want_col < end - start ? e->want_col : end - start);
}

static int save(struct editor *e)
{
    struct fs_node *f = fs_lookup(shell_cwd(), e->path);
    int err = FS_OK;
    if (!f)
        err = fs_create(shell_cwd(), e->path, FS_FILE, &f);
    if (!err)
        err = fs_write(f, e->text, e->len);
    if (err) {
        ksnprintf(e->message, sizeof e->message, " save failed: %s ", fs_strerror(err));
        return -1;
    }
    e->modified = 0;
    ksnprintf(e->message, sizeof e->message, " saved %u bytes ", (unsigned)e->len);
    return 0;
}

/* Returns 0 to keep editing, 1 to quit. */
static int handle(struct editor *e, int k)
{
    int vertical = 0;
    e->message[0] = '\0';
    if (k != CTRL('Q') && k != CTRL('X'))
        e->quit_armed = 0;

    switch (k) {
    case CTRL('S'): case CTRL('O'):
        save(e);
        break;
    case CTRL('Q'): case CTRL('X'):
        if (!e->modified || e->quit_armed)
            return 1;
        e->quit_armed = 1;
        ksnprintf(e->message, sizeof e->message, " unsaved! ^Q again to discard ");
        break;
    case KEY_LEFT:  if (e->cur > 0) e->cur--;      break;
    case KEY_RIGHT: if (e->cur < e->len) e->cur++; break;
    case KEY_HOME: case CTRL('A'): e->cur = line_start(e, e->cur); break;
    case KEY_END:  case CTRL('E'): e->cur = line_end(e, e->cur);   break;
    case KEY_UP:    move_vertical(e, -1);   vertical = 1; break;
    case KEY_DOWN:  move_vertical(e, 1);    vertical = 1; break;
    case KEY_PGUP:  move_vertical(e, -ROWS); vertical = 1; break;
    case KEY_PGDN:  move_vertical(e, ROWS);  vertical = 1; break;
    case '\b': case 0x7F:
        if (e->cur > 0) {
            e->cur--;
            delete_at(e, e->cur);
        }
        break;
    case KEY_DELETE:
        delete_at(e, e->cur);
        break;
    case CTRL('K'): {                         /* cut the whole line */
        size_t s = line_start(e, e->cur), end = line_end(e, e->cur);
        if (end < e->len)
            end++;                            /* and its newline */
        memmove(e->text + s, e->text + end, e->len - end);
        e->len -= end - s;
        e->cur = s;
        e->modified = 1;
        break;
    }
    case '\r': case '\n': {                   /* new line, keep the indent */
        size_t s = line_start(e, e->cur), indent = 0;
        while (s + indent < e->cur && e->text[s + indent] == ' ')
            indent++;
        insert(e, '\n');
        while (indent--)
            insert(e, ' ');
        break;
    }
    case '\t':
        for (int i = 0; i < 4; i++)
            insert(e, ' ');
        break;
    default:
        if (k >= ' ' && k <= '~' && !insert(e, (char)k))
            ksnprintf(e->message, sizeof e->message, " file too big (64 KiB max) ");
        break;
    }
    if (!vertical)
        e->want_col = e->cur - line_start(e, e->cur);
    return 0;
}

int edit_file(const char *path)
{
    static uint16_t saved[VGA_WIDTH * VGA_HEIGHT];
    struct editor e;
    memset(&e, 0, sizeof e);
    strncpy(e.path, path, sizeof e.path - 1);

    struct fs_node *f = fs_lookup(shell_cwd(), path);
    if (f && f->type != FS_FILE) {
        kprintf("edit: %s: %s\n", path, fs_strerror(FS_EISDIR));
        return -1;
    }
    e.cap = 1024;
    while (f && e.cap < f->size + 1)
        e.cap *= 2;
    e.text = kmalloc(e.cap);
    if (!e.text) {
        kprintf("edit: out of memory\n");
        return -1;
    }
    if (f) {
        memcpy(e.text, f->data, f->size);
        e.len = f->size;
    } else {
        ksnprintf(e.message, sizeof e.message, " new file ");
    }

    size_t col, row;
    vga_get_cursor(&col, &row);              /* the shell's cursor, to give back */
    vga_save_screen(saved);
    for (;;) {
        draw(&e);
        if (handle(&e, read_key()))
            break;
    }
    vga_restore_screen(saved);
    vga_set_cursor(col, row);
    kfree(e.text);
    return 0;
}
