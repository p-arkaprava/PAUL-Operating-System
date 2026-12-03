/* tests/host/test_ramfs.c - the RAM filesystem on Linux (Day 31).
 * kmalloc & co. are provided here on top of glibc's malloc. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "heap.h"
#include "ramfs.h"

static int allocs;
void *kmalloc(size_t n)           { allocs++; return malloc(n); }
void *kcalloc(size_t n, size_t s) { allocs++; return calloc(n, s); }
void *krealloc(void *p, size_t n) { if (!p) allocs++; return realloc(p, n); }
void  kfree(void *p)              { if (p) allocs--; free(p); }

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static uint32_t fake_time = 1000;
static uint32_t clock_now(void) { return fake_time; }

static const char *names(struct fs_node *dir)       /* "a b c" */
{
    static char buf[256];
    buf[0] = '\0';
    for (struct fs_node *c = dir->children; c; c = c->next) {
        if (buf[0]) strcat(buf, " ");
        strcat(buf, c->name);
    }
    return buf;
}

int main(void)
{
    char path[FS_PATH_MAX];
    struct fs_node *f, *d;

    fs_set_clock(clock_now);
    fs_init();
    struct fs_node *root = fs_root();
    CHECK(root->type == FS_DIR && root->parent == root);
    CHECK(fs_lookup(NULL, "/") == root && fs_lookup(root, "") == root);
    CHECK(fs_lookup(root, "..") == root && fs_lookup(root, "/./..//.") == root);

    /* create */
    CHECK(fs_create(root, "docs", FS_DIR, &d) == FS_OK && d->parent == root);
    CHECK(fs_create(root, "docs", FS_DIR, NULL) == FS_EEXIST);
    CHECK(fs_create(root, "/docs/notes.txt", FS_FILE, &f) == FS_OK);
    CHECK(fs_lookup(root, "docs/notes.txt") == f);
    CHECK(fs_lookup(d, "notes.txt") == f && fs_lookup(d, "./notes.txt") == f);
    CHECK(fs_lookup(d, "../docs/notes.txt") == f);
    CHECK(fs_lookup(root, "docs/") == d);                /* trailing slash */
    CHECK(fs_create(root, "nodir/x", FS_FILE, NULL) == FS_ENOENT);
    CHECK(fs_create(root, "docs/notes.txt/x", FS_FILE, NULL) == FS_ENOTDIR);
    CHECK(fs_lookup(root, "docs/notes.txt/x") == NULL);
    CHECK(fs_create(root, "..", FS_DIR, NULL) == FS_EINVAL);
    CHECK(fs_create(root, "a b", FS_FILE, NULL) == FS_EINVAL);
    CHECK(fs_create(root, "0123456789012345678901234567890123", FS_FILE, NULL) == FS_EINVAL);

    /* sorted: directories first, then names */
    fs_create(root, "zeta", FS_FILE, NULL);
    fs_create(root, "alpha", FS_FILE, NULL);
    fs_create(root, "tmp", FS_DIR, NULL);
    CHECK(strcmp(names(root), "docs tmp alpha zeta") == 0);

    /* write, append, growth */
    CHECK(fs_write(f, "hello", 5) == FS_OK && f->size == 5);
    CHECK(memcmp(f->data, "hello", 5) == 0);
    fake_time = 2000;
    CHECK(fs_append(f, ", world", 7) == FS_OK && f->size == 12);
    CHECK(memcmp(f->data, "hello, world", 12) == 0 && f->mtime == 2000);
    for (int i = 0; i < 1000; i++)
        fs_append(f, "0123456789", 10);
    CHECK(f->size == 10012 && f->cap >= f->size && f->cap < 2 * f->size + 64);
    CHECK(fs_write(f, "short", 5) == FS_OK && f->size == 5);
    CHECK(fs_write(d, "x", 1) == FS_EISDIR);
    CHECK(fs_write_file(root, "/tmp/new.txt", "abc") == FS_OK);
    CHECK(fs_lookup(root, "/tmp/new.txt")->size == 3);
    CHECK(fs_write_file(root, "/tmp/new.txt", "abcdef") == FS_OK);   /* truncates */
    CHECK(fs_lookup(root, "/tmp/new.txt")->size == 6);

    /* paths */
    fs_path(f, path, sizeof path);
    CHECK(strcmp(path, "/docs/notes.txt") == 0);
    fs_path(root, path, sizeof path);
    CHECK(strcmp(path, "/") == 0);
    fs_path(d, path, sizeof path);
    CHECK(strcmp(path, "/docs") == 0);

    /* copy */
    CHECK(fs_copy(root, "docs/notes.txt", "copy.txt") == FS_OK);
    struct fs_node *cp = fs_lookup(root, "copy.txt");
    CHECK(cp && cp != f && cp->size == 5 && memcmp(cp->data, "short", 5) == 0);
    CHECK(fs_copy(root, "copy.txt", "tmp") == FS_OK);                 /* into a dir */
    CHECK(fs_lookup(root, "tmp/copy.txt") != NULL);
    CHECK(fs_copy(root, "docs", "x") == FS_EISDIR);
    CHECK(fs_copy(root, "missing", "x") == FS_ENOENT);

    /* move / rename */
    CHECK(fs_move(root, "copy.txt", "renamed.txt") == FS_OK);
    CHECK(fs_lookup(root, "copy.txt") == NULL && fs_lookup(root, "renamed.txt") == cp);
    CHECK(fs_move(root, "renamed.txt", "docs") == FS_OK);             /* into a dir */
    CHECK(cp->parent == d && fs_lookup(root, "docs/renamed.txt") == cp);
    CHECK(fs_move(root, "docs", "docs/sub") == FS_EBUSY);             /* into itself */
    CHECK(fs_move(root, "/", "x") == FS_EBUSY);
    CHECK(fs_move(root, "alpha", "zeta") == FS_EEXIST);
    CHECK(fs_move(root, "tmp", "docs/tmp2") == FS_OK);
    CHECK(fs_lookup(root, "docs/tmp2/new.txt") != NULL);
    CHECK(strcmp(names(d), "tmp2 notes.txt renamed.txt") == 0);

    /* usage */
    struct fs_usage u;
    fs_usage(root, &u);
    CHECK(u.dirs == 2 && u.files == 6);   /* notes renamed new copy alpha zeta */
    CHECK(u.bytes == 5 + 5 + 6 + 5);

    /* remove */
    CHECK(fs_remove(root, "docs") == FS_ENOTEMPTY);
    CHECK(fs_remove(root, "/") == FS_EBUSY);
    CHECK(fs_remove(root, "nothing") == FS_ENOENT);
    CHECK(fs_remove(root, "docs/tmp2/new.txt") == FS_OK);
    CHECK(fs_remove(root, "docs/tmp2/copy.txt") == FS_OK);
    CHECK(fs_remove(root, "docs/tmp2") == FS_OK);
    CHECK(fs_remove(root, "docs/notes.txt") == FS_OK);
    CHECK(fs_remove(root, "docs/renamed.txt") == FS_OK);
    CHECK(fs_remove(root, "docs") == FS_OK);
    CHECK(fs_remove(root, "alpha") == FS_OK && fs_remove(root, "zeta") == FS_OK);
    CHECK(root->children == NULL);
    CHECK(allocs == 0);                                   /* nothing leaked */

    CHECK(strcmp(fs_strerror(FS_ENOENT), "no such file or directory") == 0);

    printf("ramfs: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
