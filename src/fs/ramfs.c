/* src/fs/ramfs.c - the RAM filesystem (Day 31). See ramfs.h. */
#include "heap.h"
#include "ramfs.h"
#include "string.h"

static struct fs_node root;
static uint32_t (*clock_fn)(void);

static uint32_t now(void)
{
    return clock_fn ? clock_fn() : 0;
}

void fs_set_clock(uint32_t (*fn)(void))
{
    clock_fn = fn;
}

void fs_init(void)
{
    memset(&root, 0, sizeof root);
    root.name[0] = '/';
    root.type = FS_DIR;
    root.parent = &root;
    root.mtime = now();
}

struct fs_node *fs_root(void)
{
    return &root;
}

static struct fs_node *find_child(struct fs_node *dir, const char *name, size_t len)
{
    for (struct fs_node *c = dir->children; c; c = c->next)
        if (strncmp(c->name, name, len) == 0 && c->name[len] == '\0')
            return c;
    return NULL;
}

/* Walk a path one component at a time. If `last` is given, stop BEFORE
 * the final component: return its directory and point *last at the name
 * (used to create, remove and rename). */
static struct fs_node *walk(struct fs_node *cwd, const char *path,
                            const char **last, size_t *last_len, int *err)
{
    struct fs_node *n = (path[0] == '/') ? &root : (cwd ? cwd : &root);
    *err = FS_OK;
    for (;;) {
        while (*path == '/')
            path++;
        const char *name = path;
        while (*path && *path != '/')
            path++;
        size_t len = (size_t)(path - name);
        const char *rest = path;
        while (*rest == '/')
            rest++;
        if (last && *rest == '\0') {           /* this is the final name */
            *last = name;
            *last_len = len;
            return n;
        }
        if (len == 0)                          /* "" or trailing "/"     */
            return n;
        if (n->type != FS_DIR) {
            *err = FS_ENOTDIR;
            return NULL;
        }
        if (len == 1 && name[0] == '.')
            continue;
        if (len == 2 && name[0] == '.' && name[1] == '.') {
            n = n->parent;
            continue;
        }
        n = find_child(n, name, len);
        if (!n) {
            *err = FS_ENOENT;
            return NULL;
        }
    }
}

struct fs_node *fs_lookup(struct fs_node *cwd, const char *path)
{
    int err;
    return walk(cwd, path, NULL, NULL, &err);
}

static int valid_name(const char *name, size_t len)
{
    if (len == 0 || len >= FS_NAME_MAX)
        return 0;
    if ((len == 1 && name[0] == '.') || (len == 2 && name[0] == '.' && name[1] == '.'))
        return 0;
    for (size_t i = 0; i < len; i++)
        if (name[i] == '/' || name[i] == ' ' || (unsigned char)name[i] < ' ')
            return 0;
    return 1;
}

/* Keep children sorted: directories first, then by name. */
static void link_child(struct fs_node *dir, struct fs_node *child)
{
    struct fs_node **pp = &dir->children;
    while (*pp && (((*pp)->type == FS_DIR && child->type == FS_FILE) ||
                   ((*pp)->type == child->type && strcmp((*pp)->name, child->name) < 0)))
        pp = &(*pp)->next;
    child->next = *pp;
    *pp = child;
    child->parent = dir;
    dir->mtime = now();
}

static void unlink_child(struct fs_node *child)
{
    struct fs_node **pp = &child->parent->children;
    while (*pp != child)
        pp = &(*pp)->next;
    *pp = child->next;
    child->next = NULL;
    child->parent->mtime = now();
}

int fs_create(struct fs_node *cwd, const char *path, enum fs_type type,
              struct fs_node **out)
{
    const char *name;
    size_t len;
    int err;
    struct fs_node *dir = walk(cwd, path, &name, &len, &err);
    if (!dir)
        return err;
    if (dir->type != FS_DIR)
        return FS_ENOTDIR;
    if (!valid_name(name, len))
        return FS_EINVAL;
    if (find_child(dir, name, len))
        return FS_EEXIST;

    struct fs_node *n = kcalloc(1, sizeof *n);
    if (!n)
        return FS_ENOMEM;
    memcpy(n->name, name, len);
    n->type = type;
    n->mtime = now();
    link_child(dir, n);
    if (out)
        *out = n;
    return FS_OK;
}

static int reserve(struct fs_node *f, size_t need)
{
    if (need <= f->cap)
        return FS_OK;
    size_t cap = f->cap ? f->cap : 64;
    while (cap < need)
        cap *= 2;                            /* amortised O(1) appends */
    char *p = krealloc(f->data, cap);
    if (!p)
        return FS_ENOMEM;
    f->data = p;
    f->cap = cap;
    return FS_OK;
}

int fs_append(struct fs_node *f, const void *data, size_t len)
{
    if (f->type != FS_FILE)
        return FS_EISDIR;
    int err = reserve(f, f->size + len);
    if (err)
        return err;
    memcpy(f->data + f->size, data, len);
    f->size += len;
    f->mtime = now();
    return FS_OK;
}

int fs_write(struct fs_node *f, const void *data, size_t len)
{
    if (f->type != FS_FILE)
        return FS_EISDIR;
    f->size = 0;
    return fs_append(f, data, len);
}

int fs_write_file(struct fs_node *cwd, const char *path, const char *text)
{
    struct fs_node *f = fs_lookup(cwd, path);
    if (!f) {
        int err = fs_create(cwd, path, FS_FILE, &f);
        if (err)
            return err;
    }
    return fs_write(f, text, strlen(text));
}

static void free_node(struct fs_node *n)
{
    kfree(n->data);
    kfree(n);
}

int fs_remove(struct fs_node *cwd, const char *path)
{
    struct fs_node *n = fs_lookup(cwd, path);
    if (!n)
        return FS_ENOENT;
    if (n == &root)
        return FS_EBUSY;
    if (n->type == FS_DIR && n->children)
        return FS_ENOTEMPTY;
    unlink_child(n);
    free_node(n);
    return FS_OK;
}

static int is_inside(const struct fs_node *n, const struct fs_node *dir)
{
    for (; n != &root; n = n->parent)
        if (n == dir)
            return 1;
    return dir == &root;
}

/* mv a b: if b is an existing directory, move a INTO it; otherwise b is
 * the new name (and its directory must exist). */
int fs_move(struct fs_node *cwd, const char *from, const char *to)
{
    struct fs_node *src = fs_lookup(cwd, from);
    if (!src)
        return FS_ENOENT;
    if (src == &root)
        return FS_EBUSY;

    struct fs_node *dst = fs_lookup(cwd, to);
    struct fs_node *dir;
    const char *name;
    size_t len;
    if (dst && dst->type == FS_DIR) {
        dir = dst;
        name = src->name;
        len = strlen(name);
    } else {
        int err;
        if (dst)
            return FS_EEXIST;
        dir = walk(cwd, to, &name, &len, &err);
        if (!dir)
            return err;
        if (dir->type != FS_DIR)
            return FS_ENOTDIR;
        if (!valid_name(name, len))
            return FS_EINVAL;
    }
    if (src->type == FS_DIR && is_inside(dir, src))
        return FS_EBUSY;                       /* a dir into itself */
    if (find_child(dir, name, len) && find_child(dir, name, len) != src)
        return FS_EEXIST;

    unlink_child(src);
    memmove(src->name, name, len);
    src->name[len] = '\0';
    link_child(dir, src);
    return FS_OK;
}

/* cp a b: files only (like cp without -r). b may be a directory. */
int fs_copy(struct fs_node *cwd, const char *from, const char *to)
{
    struct fs_node *src = fs_lookup(cwd, from);
    if (!src)
        return FS_ENOENT;
    if (src->type != FS_FILE)
        return FS_EISDIR;

    struct fs_node *dst = fs_lookup(cwd, to);
    if (dst && dst->type == FS_DIR) {
        struct fs_node *in = find_child(dst, src->name, strlen(src->name));
        if (in) {
            dst = in;
        } else {
            int err = fs_create(dst, src->name, FS_FILE, &dst);
            if (err)
                return err;
        }
    } else if (!dst) {
        int err = fs_create(cwd, to, FS_FILE, &dst);
        if (err)
            return err;
    }
    if (dst == src)
        return FS_OK;
    if (dst->type != FS_FILE)
        return FS_EISDIR;
    return fs_write(dst, src->data, src->size);
}

void fs_path(const struct fs_node *n, char *buf, size_t size)
{
    if (size == 0)
        return;
    if (n == &root) {
        strncpy(buf, "/", size);
        buf[size - 1] = '\0';
        return;
    }
    /* build right to left at the end of buf, then slide to the front */
    size_t pos = size - 1;
    buf[pos] = '\0';
    for (; n != &root; n = n->parent) {
        size_t len = strlen(n->name);
        if (len + 1 > pos)
            break;                             /* too deep: truncated */
        pos -= len;
        memcpy(buf + pos, n->name, len);
        buf[--pos] = '/';
    }
    memmove(buf, buf + pos, size - pos);
}

static void usage_walk(const struct fs_node *dir, struct fs_usage *u)
{
    for (const struct fs_node *c = dir->children; c; c = c->next) {
        u->allocated += sizeof *c + c->cap;
        if (c->type == FS_DIR) {
            u->dirs++;
            usage_walk(c, u);              /* recursion: depth = tree depth */
        } else {
            u->files++;
            u->bytes += c->size;
        }
    }
}

void fs_usage(struct fs_node *dir, struct fs_usage *u)
{
    memset(u, 0, sizeof *u);
    usage_walk(dir, u);
}

const char *fs_strerror(int err)
{
    switch (err) {
    case FS_OK:        return "ok";
    case FS_ENOENT:    return "no such file or directory";
    case FS_EEXIST:    return "already exists";
    case FS_ENOTDIR:   return "not a directory";
    case FS_EISDIR:    return "is a directory";
    case FS_ENOTEMPTY: return "directory not empty";
    case FS_EINVAL:    return "invalid name";
    case FS_ENOMEM:    return "out of memory";
    case FS_EBUSY:     return "can't do that to the root (or into itself)";
    }
    return "unknown error";
}
