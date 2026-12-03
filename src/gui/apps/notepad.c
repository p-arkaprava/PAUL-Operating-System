/* src/gui/apps/notepad.c - a text editor in a window (Day 38).
 *
 * The same idea as the full-screen `edit` (Day 33): one flat buffer, a
 * cursor offset. New here: the MOUSE puts the cursor where you click
 * (pixel -> line and column), the wheel scrolls, and there can be
 * several Notepads at once - each window keeps its state in w->data. */
#include "apps.h"
#include "format.h"
#include "heap.h"
#include "keymap.h"
#include "mouse.h"
#include "ramfs.h"
#include "shell.h"
#include "string.h"
#include "timer.h"
#include "ui.h"
#include "wm.h"

#define TOOLBAR 40
#define STATUS  24
#define GUTTER  44
#define LINE_H  18
#define MAX_SIZE (64 * 1024)

struct note {
    char   *text;
    size_t  len, cap, cur;
    int     top;                /* first visible line   */
    int     modified;
    uint64_t blink;             /* last half-second we redrew for */
    char    path[FS_PATH_MAX];
};

static int untitled;

/* ---- the buffer ------------------------------------------------------------- */
static size_t line_start(const struct note *n, size_t p)
{
    while (p > 0 && n->text[p - 1] != '\n')
        p--;
    return p;
}

static size_t line_end(const struct note *n, size_t p)
{
    while (p < n->len && n->text[p] != '\n')
        p++;
    return p;
}

static int line_of(const struct note *n, size_t p)
{
    int l = 0;
    for (size_t i = 0; i < p; i++)
        l += n->text[i] == '\n';
    return l;
}

static size_t offset_of(const struct note *n, int line, int col)
{
    size_t p = 0;
    while (line > 0 && p < n->len)
        if (n->text[p++] == '\n')
            line--;
    size_t end = line_end(n, p);
    return p + ((size_t)col < end - p ? (size_t)col : end - p);
}

static void insert(struct note *n, char ch)
{
    if (n->len + 1 >= n->cap) {
        if (n->cap >= MAX_SIZE)
            return;
        char *p = krealloc(n->text, n->cap * 2);
        if (!p)
            return;
        n->text = p;
        n->cap *= 2;
    }
    memmove(n->text + n->cur + 1, n->text + n->cur, n->len - n->cur);
    n->text[n->cur++] = ch;
    n->len++;
    n->modified = 1;
}

static void erase(struct note *n, size_t p)
{
    if (p >= n->len)
        return;
    memmove(n->text + p, n->text + p + 1, n->len - p - 1);
    n->len--;
    n->modified = 1;
}

/* ---- window ---------------------------------------------------------------- */
static void update_title(struct window *w)
{
    struct note *n = w->data;
    const char *name = strrchr(n->path, '/');
    char t[48];
    ksnprintf(t, sizeof t, "%s%s - Notepad", n->modified ? "* " : "", name ? name + 1 : n->path);
    wm_set_title(w, t);
}

static void save(struct window *w)
{
    struct note *n = w->data;
    struct fs_node *f = fs_lookup(fs_root(), n->path);
    int err = FS_OK;
    if (!f)
        err = fs_create(fs_root(), n->path, FS_FILE, &f);
    if (!err)
        err = fs_write(f, n->text, n->len);
    char msg[64];
    if (err) {
        ksnprintf(msg, sizeof msg, "Save failed: %s", fs_strerror(err));
    } else {
        n->modified = 0;
        ksnprintf(msg, sizeof msg, "Saved %s (%u bytes)", n->path, (unsigned)n->len);
    }
    wm_toast(msg);
    update_title(w);
}

static int visible_lines(const struct window *w)
{
    struct rect r;
    wm_content(w, &r);
    return (r.h - TOOLBAR - STATUS - 8) / LINE_H;
}

static void keep_cursor_visible(struct window *w)
{
    struct note *n = w->data;
    int line = line_of(n, n->cur), rows = visible_lines(w);
    if (line < n->top)
        n->top = line;
    if (line >= n->top + rows)
        n->top = line - rows + 1;
}

static void paint(struct window *w, struct canvas *c)
{
    struct note *n = w->data;
    /* toolbar */
    gfx_fill(c, 0, 0, c->w, TOOLBAR, ui.panel);
    gfx_hline(c, 0, TOOLBAR - 1, c->w, ui.dark ? RGB(20, 22, 30) : RGB(222, 226, 234));
    ui_button(c, 8, 6, 74, 28, "Save", ui_hover(w, 8, 6, 74, 28), 1);
    ui_button(c, 88, 6, 74, 28, "New", ui_hover(w, 88, 6, 74, 28), 0);
    icon_draw(c, ICON_FILE, 174, 10, 20);
    ui_text_clipped(c, 200, 12, c->w - 210, n->path, ui.text_dim);

    /* text area */
    int y0 = TOOLBAR + 4, rows = visible_lines(w), cols = (c->w - GUTTER - 12) / 8;
    uint32_t paper = ui.dark ? RGB(24, 27, 37) : 0xFFFFFF;
    gfx_fill(c, 0, TOOLBAR, c->w, c->h - TOOLBAR - STATUS, paper);
    gfx_fill(c, 0, TOOLBAR, GUTTER - 6, c->h - TOOLBAR - STATUS,
             ui.dark ? RGB(30, 34, 46) : RGB(246, 247, 250));
    int cur_line = line_of(n, n->cur);
    size_t p = offset_of(n, n->top, 0);
    for (int r = 0; r < rows && p <= n->len; r++) {
        int line = n->top + r, y = y0 + r * LINE_H;
        size_t end = line_end(n, p);
        char num[8];
        ksnprintf(num, sizeof num, "%3d", line + 1);
        if (line == cur_line)
            gfx_fill(c, GUTTER - 6, y - 1, c->w, LINE_H, gfx_blend(paper, ui.accent, 18));
        gfx_text(c, 6, y, num, line == cur_line ? ui.accent : ui.text_dim);
        for (int col = 0; col < cols && p + (size_t)col < end; col++)
            gfx_char(c, GUTTER + col * 8, y, (unsigned char)n->text[p + col], ui.text);
        if (line == cur_line && wm_focused() == w && timer_uptime_ms() / 500 % 2 == 0) {
            int col = (int)(n->cur - p);
            if (col <= cols)
                gfx_fill(c, GUTTER + col * 8, y - 1, 2, LINE_H, ui.accent);
        }
        if (end >= n->len)
            break;
        p = end + 1;
    }

    /* status bar */
    char st[80];
    gfx_fill(c, 0, c->h - STATUS, c->w, STATUS, ui.panel);
    gfx_hline(c, 0, c->h - STATUS, c->w, ui.dark ? RGB(20, 22, 30) : RGB(222, 226, 234));
    ksnprintf(st, sizeof st, "Ln %d, Col %u   %u bytes   %s", cur_line + 1,
              (unsigned)(n->cur - line_start(n, n->cur) + 1), (unsigned)n->len,
              n->modified ? "modified" : "saved");
    gfx_text(c, 10, c->h - STATUS + 4, st, ui.text_dim);
    gfx_text(c, c->w - 160, c->h - STATUS + 4, "Ctrl+S to save", ui.text_dim);
}

static void mouse(struct window *w, const struct wm_mouse *m)
{
    struct note *n = w->data;
    if (m->wheel) {
        n->top += m->wheel * 3;
        if (n->top < 0)
            n->top = 0;
        int last = line_of(n, n->len);
        if (n->top > last)
            n->top = last;
    }
    if (m->released & MOUSE_LEFT) {
        if (ui_hit(m, 8, 6, 74, 28))
            save(w);
        else if (ui_hit(m, 88, 6, 74, 28))
            notepad_open(NULL);
    }
    struct rect r;
    wm_content(w, &r);
    if ((m->buttons & MOUSE_LEFT) && m->y >= TOOLBAR && m->y < r.h - STATUS) {
        int line = n->top + (m->y - TOOLBAR - 4) / LINE_H;
        int col = (m->x - GUTTER + 4) / 8;
        if (line < 0) line = 0;
        if (col < 0) col = 0;
        n->cur = offset_of(n, line, col);
    }
}

static void key(struct window *w, int k)
{
    struct note *n = w->data;
    int was = n->modified;
    switch (k) {
    case 19: save(w); return;                         /* Ctrl-S */
    case KEY_LEFT:  if (n->cur) n->cur--; break;
    case KEY_RIGHT: if (n->cur < n->len) n->cur++; break;
    case KEY_HOME:  n->cur = line_start(n, n->cur); break;
    case KEY_END:   n->cur = line_end(n, n->cur); break;
    case KEY_UP: case KEY_DOWN: case KEY_PGUP: case KEY_PGDN: {
        int step = k == KEY_UP ? -1 : k == KEY_DOWN ? 1 :
                   (k == KEY_PGUP ? -1 : 1) * visible_lines(w);
        int line = line_of(n, n->cur) + step;
        int col = (int)(n->cur - line_start(n, n->cur));
        n->cur = offset_of(n, line < 0 ? 0 : line, col);
        break;
    }
    case '\b': case 0x7F:
        if (n->cur) erase(n, --n->cur);
        break;
    case KEY_DELETE: erase(n, n->cur); break;
    case '\n': case '\r': insert(n, '\n'); break;
    case '\t': for (int i = 0; i < 4; i++) insert(n, ' '); break;
    default:
        if (k >= ' ' && k <= '~')
            insert(n, (char)k);
    }
    keep_cursor_visible(w);
    if (was != n->modified)
        update_title(w);
}

static int tick(struct window *w, uint64_t now)
{
    struct note *n = w->data;
    if (now / 500 != n->blink) {              /* blink the cursor */
        n->blink = now / 500;
        return wm_focused() == w;
    }
    return 0;
}

static void on_close(struct window *w)
{
    struct note *n = w->data;
    if (n->modified)
        save(w);                              /* never lose work */
    kfree(n->text);
    kfree(n);
}

void notepad_open(const char *path)
{
    struct note *n = kcalloc(1, sizeof *n);
    if (!n)
        return;
    if (path && path[0] == '/') {
        strncpy(n->path, path, sizeof n->path - 1);
    } else if (path) {                        /* relative: to the shell's directory */
        char dir[FS_PATH_MAX];
        fs_path(shell_cwd(), dir, sizeof dir);
        ksnprintf(n->path, sizeof n->path, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", path);
    } else {
        ksnprintf(n->path, sizeof n->path, "/home/paul/note%d.txt", ++untitled);
        while (fs_lookup(fs_root(), n->path))
            ksnprintf(n->path, sizeof n->path, "/home/paul/note%d.txt", ++untitled);
    }
    struct fs_node *f = fs_lookup(fs_root(), n->path);
    n->cap = 1024;
    while (f && n->cap <= f->size)
        n->cap *= 2;
    n->text = kmalloc(n->cap);
    if (!n->text) {
        kfree(n);
        return;
    }
    if (f && f->type == FS_FILE) {
        memcpy(n->text, f->data, f->size);
        n->len = f->size;
    }
    struct window *w = wm_open("notepad", "Notepad", ICON_NOTEPAD, 600, 420);
    if (!w) {
        kfree(n->text);
        kfree(n);
        return;
    }
    w->flags |= WIN_RESIZABLE;
    w->min_w = 320;
    w->min_h = 200;
    w->cursor = CURSOR_TEXT;
    w->data = n;
    w->paint = paint;
    w->mouse = mouse;
    w->key = key;
    w->tick = tick;
    w->close = on_close;
    update_title(w);
}
