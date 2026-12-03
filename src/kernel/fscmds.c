/* src/kernel/fscmds.c - shell commands for the RAM filesystem (Day 31).
 *
 *   ls cd pwd mkdir touch cat write append rm cp mv stat tree df grep wc head
 *
 * The shell keeps a CURRENT DIRECTORY (cwd): every relative path is
 * looked up from there. On Unix each process has its own cwd; we have one
 * shell, so one global is enough. */
#include <stdint.h>
#include "console.h"
#include "editor.h"
#include "heap.h"
#include "ramfs.h"
#include "shell.h"
#include "statusbar.h"
#include "string.h"

#define HOME "/home/paul"

static struct fs_node *cwd;

struct fs_node *shell_cwd(void)
{
    return cwd ? cwd : fs_root();
}

static void fail(const char *cmd, const char *what, int err)
{
    kprintf("%s: %s: \033[91m%s\033[0m\n", cmd, what, fs_strerror(err));
}

/* "~" stands for /home/paul, like in bash. */
void shell_prompt_path(char *buf, unsigned size)
{
    char path[FS_PATH_MAX];
    fs_path(shell_cwd(), path, sizeof path);
    size_t h = strlen(HOME);
    if (strncmp(path, HOME, h) == 0 && (path[h] == '\0' || path[h] == '/')) {
        buf[0] = '~';
        strncpy(buf + 1, path + h, size - 1);
    } else {
        strncpy(buf, path, size);
    }
    buf[size - 1] = '\0';
}

/* Tab completion: names in a directory ("docs/" for a dir). readline
 * first tells us which directory the word points into. */
static struct fs_node *complete_dir;

void shell_complete_dir(const char *dir, size_t len, void *ctx)
{
    char path[FS_PATH_MAX];
    (void)ctx;
    if (len >= sizeof path)
        len = sizeof path - 1;
    memcpy(path, dir, len);
    path[len] = '\0';
    complete_dir = len ? fs_lookup(shell_cwd(), path) : shell_cwd();
    if (complete_dir && complete_dir->type != FS_DIR)
        complete_dir = NULL;
}

const char *shell_file_names(unsigned i, void *ctx)
{
    static char name[FS_NAME_MAX + 1];
    (void)ctx;
    if (!complete_dir)
        return NULL;
    struct fs_node *c = complete_dir->children;
    while (c && i--)
        c = c->next;
    if (!c)
        return NULL;
    strncpy(name, c->name, sizeof name - 2);
    name[sizeof name - 2] = '\0';
    if (c->type == FS_DIR) {
        size_t n = strlen(name);
        name[n] = '/';
        name[n + 1] = '\0';
    }
    return name;
}

/* ---- helpers --------------------------------------------------------- */
static void print_time(uint32_t t)
{
    kprintf("%02u:%02u:%02u", (unsigned)(t / 3600 % 24), (unsigned)(t / 60 % 60),
            (unsigned)(t % 60));
}

static void print_name(const struct fs_node *n)
{
    if (n->type == FS_DIR)
        kprintf("\033[94m%s/\033[0m", n->name);
    else
        kprintf("%s", n->name);
}

static struct fs_node *need(const char *cmd, const char *path, enum fs_type type)
{
    struct fs_node *n = fs_lookup(shell_cwd(), path);
    if (!n) {
        fail(cmd, path, FS_ENOENT);
        return NULL;
    }
    if (type == FS_FILE && n->type != FS_FILE) {
        fail(cmd, path, FS_EISDIR);
        return NULL;
    }
    if (type == FS_DIR && n->type != FS_DIR) {
        fail(cmd, path, FS_ENOTDIR);
        return NULL;
    }
    return n;
}

/* ---- commands ---------------------------------------------------------- */
static void cmd_ls(const char *args)
{
    char buf[FS_PATH_MAX], *rest = buf, *w;
    int longfmt = 0;
    const char *path = ".";
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    while (*(w = next_word(&rest))) {
        if (strcmp(w, "-l") == 0)
            longfmt = 1;
        else
            path = w;
    }
    struct fs_node *d = fs_lookup(shell_cwd(), path);
    if (!d) {
        fail("ls", path, FS_ENOENT);
        return;
    }
    if (d->type == FS_FILE) {                   /* ls on a file: just it */
        print_name(d);
        kprintf("  %u bytes\n", (unsigned)d->size);
        return;
    }
    if (longfmt) {
        for (struct fs_node *c = d->children; c; c = c->next) {
            kprintf("  %s %8u  ", c->type == FS_DIR ? "\033[94md\033[0m" : "-",
                    (unsigned)(c->type == FS_DIR ? 0 : c->size));
            print_time(c->mtime);
            kputs("  ");
            print_name(c);
            kputc('\n');
        }
        return;
    }
    unsigned col = 0;                           /* short: names in columns */
    for (struct fs_node *c = d->children; c; c = c->next) {
        unsigned len = (unsigned)strlen(c->name) + (c->type == FS_DIR);
        if (col + 18 > 78) {
            kputc('\n');
            col = 0;
        }
        print_name(c);
        for (unsigned i = len; i < 18; i++)
            kputc(' ');
        col += len > 18 ? len : 18;
    }
    if (col)
        kputc('\n');
}

static void cmd_cd(const char *args)
{
    const char *path = *args ? args : HOME;
    struct fs_node *d = need("cd", path, FS_DIR);
    if (d)
        cwd = complete_dir = d;
}

static void cmd_pwd(const char *args)
{
    (void)args;
    char path[FS_PATH_MAX];
    fs_path(shell_cwd(), path, sizeof path);
    kprintf("%s\n", path);
}

static void cmd_mkdir(const char *args)
{
    if (!*args) {
        kprintf("usage: mkdir <directory>\n");
        return;
    }
    int err = fs_create(shell_cwd(), args, FS_DIR, NULL);
    if (err)
        fail("mkdir", args, err);
}

static void cmd_touch(const char *args)
{
    if (!*args) {
        kprintf("usage: touch <file>\n");
        return;
    }
    struct fs_node *f = fs_lookup(shell_cwd(), args);
    if (f) {
        f->mtime = statusbar_seconds();          /* exists: update its time */
        return;
    }
    int err = fs_create(shell_cwd(), args, FS_FILE, NULL);
    if (err)
        fail("touch", args, err);
}

static void cmd_cat(const char *args)
{
    if (!*args) {
        kprintf("usage: cat <file>\n");
        return;
    }
    struct fs_node *f = need("cat", args, FS_FILE);
    if (!f)
        return;
    for (size_t i = 0; i < f->size; i++)
        kputc(f->data[i]);
    if (f->size && f->data[f->size - 1] != '\n')
        kputc('\n');
}

static void write_or_append(const char *cmd, const char *args, int append)
{
    char buf[FS_PATH_MAX], *rest = buf;
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    char *name = next_word(&rest);
    if (!*name) {
        kprintf("usage: %s <file> <text...>\n", cmd);
        return;
    }
    struct fs_node *f = fs_lookup(shell_cwd(), name);
    int err = FS_OK;
    if (!f)
        err = fs_create(shell_cwd(), name, FS_FILE, &f);
    if (!err)
        err = append ? fs_append(f, rest, strlen(rest)) : fs_write(f, rest, strlen(rest));
    if (!err)
        err = fs_append(f, "\n", 1);
    if (err)
        fail(cmd, name, err);
}

static void cmd_write(const char *args)  { write_or_append("write", args, 0); }
static void cmd_append(const char *args) { write_or_append("append", args, 1); }

static void cmd_rm(const char *args)
{
    if (!*args) {
        kprintf("usage: rm <file or empty directory>\n");
        return;
    }
    struct fs_node *n = fs_lookup(shell_cwd(), args);
    for (struct fs_node *p = shell_cwd(); n && p != fs_root(); p = p->parent)
        if (p == n) {                            /* don't saw off our branch */
            kprintf("rm: %s: it contains the current directory\n", args);
            return;
        }
    int err = fs_remove(shell_cwd(), args);
    if (err)
        fail("rm", args, err);
}

static void two_paths(const char *cmd, const char *args,
                      int (*op)(struct fs_node *, const char *, const char *))
{
    char buf[FS_PATH_MAX * 2], *rest = buf;
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    char *a = next_word(&rest), *b = next_word(&rest);
    if (!*a || !*b) {
        kprintf("usage: %s <from> <to>\n", cmd);
        return;
    }
    int err = op(shell_cwd(), a, b);
    if (err)
        fail(cmd, a, err);
}

static void cmd_cp(const char *args) { two_paths("cp", args, fs_copy); }
static void cmd_mv(const char *args) { two_paths("mv", args, fs_move); }

static void cmd_stat(const char *args)
{
    struct fs_node *n = need("stat", *args ? args : ".", 0);
    if (!n)
        return;
    char path[FS_PATH_MAX];
    fs_path(n, path, sizeof path);
    kprintf("  path      %s\n  type      %s\n", path,
            n->type == FS_DIR ? "directory" : "file");
    if (n->type == FS_FILE)
        kprintf("  size      %u bytes (%u allocated)\n", (unsigned)n->size,
                (unsigned)n->cap);
    kprintf("  modified  ");
    print_time(n->mtime);
    kprintf("\n  node at   %p (kernel heap)\n", (void *)n);
}

static void tree(const struct fs_node *d, char *prefix, unsigned depth)
{
    for (const struct fs_node *c = d->children; c; c = c->next) {
        int last = c->next == NULL;
        kprintf("\033[90m%s%s\033[0m", prefix, last ? "\xC0\xC4\xC4 " : "\xC3\xC4\xC4 ");
        print_name(c);
        if (c->type == FS_FILE)
            kprintf(" \033[90m(%u)\033[0m", (unsigned)c->size);
        kputc('\n');
        if (c->type == FS_DIR && depth < 8) {
            size_t len = strlen(prefix);
            strncpy(prefix + len, last ? "    " : "\xB3   ", 5);
            tree(c, prefix, depth + 1);
            prefix[len] = '\0';
        }
    }
}

static void cmd_tree(const char *args)
{
    struct fs_node *d = need("tree", *args ? args : ".", FS_DIR);
    if (!d)
        return;
    char prefix[64] = "";
    char path[FS_PATH_MAX];
    fs_path(d, path, sizeof path);
    kprintf("\033[94m%s\033[0m\n", path);
    tree(d, prefix, 0);
}

static void cmd_df(const char *args)
{
    (void)args;
    struct fs_usage u;
    fs_usage(fs_root(), &u);
    kprintf("ramfs: %u files, %u directories, %u bytes of data, "
            "%u bytes of kernel heap\n", u.files, u.dirs + 1, (unsigned)u.bytes,
            (unsigned)u.allocated);
}

/* grep <word> <file>: every line containing word, the match highlighted. */
static void cmd_grep(const char *args)
{
    char buf[FS_PATH_MAX * 2], *rest = buf;
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    char *word = next_word(&rest), *name = next_word(&rest);
    if (!*word || !*name) {
        kprintf("usage: grep <word> <file>\n");
        return;
    }
    struct fs_node *f = need("grep", name, FS_FILE);
    if (!f)
        return;
    size_t wl = strlen(word), start = 0;
    unsigned lineno = 1, hits = 0;
    for (size_t i = 0; i <= f->size; i++) {
        if (i < f->size && f->data[i] != '\n')
            continue;
        int found = 0;                           /* line = data[start..i) */
        for (size_t j = start; j + wl <= i && !found; j++)
            found = memcmp(f->data + j, word, wl) == 0;
        if (found) {
            hits++;
            kprintf("\033[90m%4u:\033[0m ", lineno);
            for (size_t j = start; j < i; j++) {
                if (j + wl <= i && memcmp(f->data + j, word, wl) == 0) {
                    kputs("\033[93m");
                    for (size_t k = 0; k < wl; k++)
                        kputc(f->data[j + k]);
                    kputs("\033[0m");
                    j += wl - 1;
                } else {
                    kputc(f->data[j]);
                }
            }
            kputc('\n');
        }
        start = i + 1;
        lineno++;
    }
    if (!hits)
        kprintf("(no lines contain '%s')\n", word);
}

static void cmd_wc(const char *args)
{
    struct fs_node *f = need("wc", args, FS_FILE);
    if (!f)
        return;
    unsigned lines = 0, words = 0;
    int in_word = 0;
    for (size_t i = 0; i < f->size; i++) {
        char c = f->data[i];
        if (c == '\n')
            lines++;
        int space = c == ' ' || c == '\n' || c == '\t';
        if (!space && !in_word)
            words++;
        in_word = !space;
    }
    kprintf("%6u lines %6u words %6u bytes  %s\n", lines, words,
            (unsigned)f->size, args);
}

static void cmd_head(const char *args)
{
    char buf[FS_PATH_MAX], *rest = buf;
    strncpy(buf, args, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    char *name = next_word(&rest);
    uint32_t n = 10;
    if (*rest)
        parse_number(rest, &n);
    struct fs_node *f = need("head", name, FS_FILE);
    if (!f)
        return;
    for (size_t i = 0; i < f->size && n; i++) {
        kputc(f->data[i]);
        if (f->data[i] == '\n')
            n--;
    }
}

static void cmd_edit(const char *args)
{
    if (!*args) {
        kprintf("usage: edit <file>   (^S save, ^Q quit, ^K cut line)\n");
        return;
    }
    edit_file(args);
}

static const struct command cmds[] = {
    { "ls",     "list a directory: ls [-l] [path]",       cmd_ls     },
    { "cd",     "change directory (no argument: ~)",      cmd_cd     },
    { "pwd",    "print the current directory",            cmd_pwd    },
    { "mkdir",  "make a directory",                       cmd_mkdir  },
    { "touch",  "create an empty file / update its time", cmd_touch  },
    { "cat",    "print a file",                           cmd_cat    },
    { "write",  "write <file> <text>: replace contents",  cmd_write  },
    { "append", "append <file> <text>: add a line",       cmd_append },
    { "rm",     "remove a file or an empty directory",    cmd_rm     },
    { "cp",     "copy a file: cp <from> <to>",            cmd_cp     },
    { "mv",     "move or rename: mv <from> <to>",         cmd_mv     },
    { "stat",   "details of a file or directory",         cmd_stat   },
    { "tree",   "the directory tree",                     cmd_tree   },
    { "df",     "filesystem usage",                       cmd_df     },
    { "grep",   "grep <word> <file>: matching lines",     cmd_grep   },
    { "wc",     "count lines, words, bytes",              cmd_wc     },
    { "head",   "head <file> [n]: first n lines",         cmd_head   },
    { "edit",   "full-screen editor: edit <file>",        cmd_edit   },
};

const struct command_group fs_commands = {
    "files", cmds, sizeof cmds / sizeof cmds[0]
};

/* ---- the files Paul OS boots with ---------------------------------------- */
static const char readme[] =
    "Welcome to Paul OS!\n"
    "\n"
    "Everything you see is running on a kernel written from scratch:\n"
    "no Linux, no libc, just C and a little assembly. These files live in\n"
    "RAM (the 'ramfs'), so anything you change is gone after a reboot.\n"
    "\n"
    "Try:\n"
    "  ls -l          tree           cat docs/keys.txt\n"
    "  help > h.txt   wc h.txt       grep heap h.txt\n"
    "  theme ocean    colors         history\n";

static const char keys[] =
    "Line editor keys (Day 30)\n"
    "-------------------------\n"
    "Left / Right, Home / End   move the cursor (also Ctrl-B/F, Ctrl-A/E)\n"
    "Backspace / Delete         delete left / under the cursor\n"
    "Ctrl-K / Ctrl-U / Ctrl-W   delete to end / whole line / last word\n"
    "Up / Down                  previous / next command\n"
    "Tab                        complete a command or file name\n"
    "PgUp / PgDn                scroll back through old output\n"
    "Ctrl-L / Ctrl-C            clear the screen / abandon the line\n"
    "!! / !n                    run the last / n-th command again\n";

static const char weeks[] =
    "The Paul OS journey\n"
    "Week 1  toolchain, Multiboot, first pixels of text\n"
    "Week 2  VGA driver, printf, serial port, panic, GDT\n"
    "Week 3  IDT, exceptions, PIC, timer, keyboard, monitor\n"
    "Week 4  frame allocator, paging, virtual memory, kernel heap\n"
    "Week 5  colours and themes, line editor, files, tools\n";

static const char todo[] =
    "- learn how paging works  [done]\n"
    "- write a heap allocator  [done]\n"
    "- make it colourful       [done]\n"
    "- a desktop with a mouse\n"
    "- processes and a scheduler\n";

void shell_fs_init(void)
{
    struct fs_node *r = fs_root();
    fs_set_clock(statusbar_seconds);
    fs_init();
    fs_create(r, "docs", FS_DIR, NULL);
    fs_create(r, "home", FS_DIR, NULL);
    fs_create(r, "home/paul", FS_DIR, NULL);
    fs_create(r, "tmp", FS_DIR, NULL);
    fs_write_file(r, "readme.txt", readme);
    fs_write_file(r, "docs/keys.txt", keys);
    fs_write_file(r, "docs/weeks.txt", weeks);
    fs_write_file(r, "home/paul/todo.txt", todo);
    cwd = fs_lookup(r, HOME);
    complete_dir = cwd;
}
