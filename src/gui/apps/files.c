/* src/gui/apps/files.c - a file manager for the RAM filesystem (Day 38).
 *
 * The window remembers the folder by its PATH, not by a pointer to the
 * node: the Terminal could delete that folder at any moment, and a stale
 * pointer would be a use-after-free. Every paint looks the path up again
 * (cheap: the tree is tiny) and falls back to "/" if it is gone. */
#include "apps.h"
#include "format.h"
#include "heap.h"
#include "keymap.h"
#include "mouse.h"
#include "ramfs.h"
#include "string.h"
#include "ui.h"
#include "wm.h"

#define TOOLBAR 44
#define STATUS  26
#define CELL_W  96
#define CELL_H  88

struct files {
    char path[FS_PATH_MAX];
    int  selected;              /* index among the children, -1 = none */
    int  scroll;                /* rows scrolled away                  */
};

static struct fs_node *dir_of(struct files *f)
{
    struct fs_node *d = fs_lookup(fs_root(), f->path);
    if (!d || d->type != FS_DIR) {
        strcpy(f->path, "/");
        f->selected = -1;
        d = fs_root();
    }
    return d;
}

static struct fs_node *child(struct fs_node *dir, int i)
{
    struct fs_node *n = dir->children;
    while (n && i-- > 0)
        n = n->next;
    return n;
}

static int columns(int width)
{
    int c = (width - 16) / CELL_W;
    return c < 1 ? 1 : c;
}

static void go(struct window *w, struct fs_node *d)
{
    struct files *f = w->data;
    fs_path(d, f->path, sizeof f->path);
    f->selected = -1;
    f->scroll = 0;
    char t[48];
    ksnprintf(t, sizeof t, "Files - %s", d == fs_root() ? "/" : d->name);
    wm_set_title(w, t);
}

static void open_item(struct window *w, struct fs_node *n)
{
    if (n->type == FS_DIR) {
        go(w, n);
    } else {
        char path[FS_PATH_MAX];
        fs_path(n, path, sizeof path);
        notepad_open(path);
    }
}

static void paint(struct window *w, struct canvas *c)
{
    struct files *f = w->data;
    struct fs_node *d = dir_of(f);

    /* toolbar: Up, the path, New folder */
    gfx_fill(c, 0, 0, c->w, TOOLBAR, ui.panel);
    gfx_hline(c, 0, TOOLBAR - 1, c->w, ui.dark ? RGB(20, 22, 30) : RGB(222, 226, 234));
    ui_button(c, 8, 8, 56, 28, "Up", ui_hover(w, 8, 8, 56, 28), 0);
    gfx_round_rect(c, 72, 8, c->w - 72 - 132, 28, 6, ui.dark ? RGB(24, 27, 37) : RGB(242, 244, 248));
    icon_draw(c, ICON_FOLDER, 80, 12, 20);
    ui_text_clipped(c, 106, 14, c->w - 72 - 132 - 40, f->path, ui.text);
    ui_button(c, c->w - 124, 8, 116, 28, "New folder", ui_hover(w, c->w - 124, 8, 116, 28), 1);

    /* items */
    int cols = columns(c->w), i = 0;
    gfx_set_clip(c, 0, TOOLBAR, c->w, c->h - TOOLBAR - STATUS);
    for (struct fs_node *n = d->children; n; n = n->next, i++) {
        int x = 8 + (i % cols) * CELL_W, y = TOOLBAR + 8 + (i / cols - f->scroll) * CELL_H;
        if (i == f->selected)
            gfx_round_rect(c, x, y, CELL_W - 6, CELL_H - 6, 8, ui.selection);
        else if (ui_hover(w, x, y, CELL_W - 6, CELL_H - 6))
            gfx_round_rect(c, x, y, CELL_W - 6, CELL_H - 6, 8, gfx_blend(ui.win_bg, ui.accent, 22));
        const char *dot = strrchr(n->name, '.');
        enum icon_id ic = n->type == FS_DIR ? ICON_FOLDER :
                          (dot && strcmp(dot, ".txt") == 0) ? ICON_NOTEPAD : ICON_FILE;
        icon_draw(c, ic, x + (CELL_W - 6 - 48) / 2, y + 6, 48);
        int tw = gfx_text_width(n->name);
        if (tw > CELL_W - 10)
            ui_text_clipped(c, x + 4, y + 60, CELL_W - 12, n->name, ui.text);
        else
            gfx_text(c, x + (CELL_W - 6 - tw) / 2, y + 60, n->name, ui.text);
    }
    if (i == 0)
        ui_text_center(c, 0, TOOLBAR + 60, c->w, "This folder is empty.", ui.text_dim);
    gfx_reset_clip(c);

    /* status bar */
    struct fs_usage u;
    memset(&u, 0, sizeof u);
    fs_usage(d, &u);
    char st[96];
    struct fs_node *sel = f->selected >= 0 ? child(d, f->selected) : NULL;
    if (sel && sel->type == FS_FILE)
        ksnprintf(st, sizeof st, "%s: %u bytes   (double-click opens it in Notepad, Del deletes)",
                  sel->name, (unsigned)sel->size);
    else if (sel)
        ksnprintf(st, sizeof st, "%s: folder   (double-click opens it, Del deletes if empty)",
                  sel->name);
    else
        ksnprintf(st, sizeof st, "%d items   %u bytes in this folder and below", i,
                  (unsigned)u.bytes);
    gfx_fill(c, 0, c->h - STATUS, c->w, STATUS, ui.panel);
    gfx_hline(c, 0, c->h - STATUS, c->w, ui.dark ? RGB(20, 22, 30) : RGB(222, 226, 234));
    ui_text_clipped(c, 10, c->h - STATUS + 5, c->w - 20, st, ui.text_dim);
}

static int item_at(struct window *w, int x, int y)
{
    struct files *f = w->data;
    struct rect r;
    wm_content(w, &r);
    if (y < TOOLBAR + 8 || y >= r.h - STATUS || x < 8)
        return -1;
    int cols = columns(r.w), col = (x - 8) / CELL_W;
    if (col >= cols)
        return -1;
    int i = ((y - TOOLBAR - 8) / CELL_H + f->scroll) * cols + col;
    struct fs_node *n = child(dir_of(f), i);
    return n ? i : -1;
}

static void new_folder(struct window *w)
{
    struct files *f = w->data;
    struct fs_node *d = dir_of(f), *made;
    char name[FS_NAME_MAX];
    for (int k = 1; k < 100; k++) {
        if (k == 1)
            strcpy(name, "new_folder");
        else
            ksnprintf(name, sizeof name, "new_folder%d", k);
        if (fs_create(d, name, FS_DIR, &made) == FS_OK) {
            wm_toast("Folder created");
            return;
        }
    }
}

static void mouse(struct window *w, const struct wm_mouse *m)
{
    struct files *f = w->data;
    struct rect r;
    wm_content(w, &r);
    if (m->wheel) {
        f->scroll += m->wheel;
        if (f->scroll < 0)
            f->scroll = 0;
    }
    if (m->pressed & MOUSE_LEFT) {
        int i = item_at(w, m->x, m->y);
        if (m->y >= TOOLBAR)
            f->selected = i;
        if (i >= 0 && m->double_click)
            open_item(w, child(dir_of(f), i));
    }
    if (m->released & MOUSE_LEFT) {
        if (ui_hit(m, 8, 8, 56, 28) && dir_of(f)->parent)
            go(w, dir_of(f)->parent);
        else if (ui_hit(m, r.w - 124, 8, 116, 28))
            new_folder(w);
    }
}

static void key(struct window *w, int k)
{
    struct files *f = w->data;
    struct fs_node *d = dir_of(f), *sel = f->selected >= 0 ? child(d, f->selected) : NULL;
    if (k == '\b' && d->parent)
        go(w, d->parent);
    else if ((k == '\n' || k == '\r') && sel)
        open_item(w, sel);
    else if (k == KEY_DELETE && sel) {
        char path[FS_PATH_MAX], msg[64];
        fs_path(sel, path, sizeof path);
        int err = fs_remove(fs_root(), path);
        ksnprintf(msg, sizeof msg, err ? "Can't delete: %s" : "Deleted", fs_strerror(err));
        wm_toast(msg);
        f->selected = -1;
    } else if (k == KEY_RIGHT || k == KEY_LEFT) {
        int n = 0;
        for (struct fs_node *c = d->children; c; c = c->next)
            n++;
        f->selected += k == KEY_RIGHT ? 1 : -1;
        if (f->selected < 0) f->selected = 0;
        if (f->selected >= n) f->selected = n - 1;
    }
}

static void on_close(struct window *w)
{
    kfree(w->data);
}

void files_open(void)
{
    struct files *f = kcalloc(1, sizeof *f);
    if (!f)
        return;
    struct window *w = wm_open("files", "Files", ICON_FOLDER, 560, 400);
    if (!w) {
        kfree(f);
        return;
    }
    w->flags |= WIN_RESIZABLE;
    w->min_w = 360;
    w->min_h = 220;
    w->data = f;
    w->paint = paint;
    w->mouse = mouse;
    w->key = key;
    w->close = on_close;
    struct fs_node *home = fs_lookup(fs_root(), "/home/paul");
    go(w, home ? home : fs_root());
}
