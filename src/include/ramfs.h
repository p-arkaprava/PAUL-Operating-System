/* src/include/ramfs.h - a filesystem that lives in RAM (Day 31).
 *
 * A TREE of nodes. A directory's children are a singly linked list, kept
 * in alphabetical order; a file's bytes are one kmalloc'd buffer that
 * grows like a C++ vector (capacity doubles). Everything is gone at the
 * next boot: there is no disk driver yet. But the interface - paths,
 * directories, create/read/write/remove - is the one a disk filesystem
 * will offer too, so commands written against it keep working later.
 *
 * Paths: "/docs/keys.txt" is ABSOLUTE (from the root), "keys.txt" or
 * "../tmp" are RELATIVE to a current directory. "." is the directory
 * itself, ".." its parent (the root is its own parent). */
#ifndef PAULOS_RAMFS_H
#define PAULOS_RAMFS_H

#include <stddef.h>
#include <stdint.h>

#define FS_NAME_MAX 32               /* including the '\0' */
#define FS_PATH_MAX 128

enum fs_type { FS_FILE = 1, FS_DIR = 2 };

enum fs_error {
    FS_OK        =  0,
    FS_ENOENT    = -1,               /* no such file or directory        */
    FS_EEXIST    = -2,               /* already exists                   */
    FS_ENOTDIR   = -3,               /* a path component is not a dir    */
    FS_EISDIR    = -4,               /* is a directory (where a file was wanted) */
    FS_ENOTEMPTY = -5,               /* directory not empty              */
    FS_EINVAL    = -6,               /* bad name: empty, too long, "/", "." */
    FS_ENOMEM    = -7,               /* kmalloc failed                   */
    FS_EBUSY     = -8,               /* can't remove/move the root, or a dir into itself */
};

struct fs_node {
    char            name[FS_NAME_MAX];
    enum fs_type    type;
    struct fs_node *parent;
    struct fs_node *children;        /* directories: first child          */
    struct fs_node *next;            /* next sibling                      */
    char           *data;            /* files: contents (not '\0'-ended)  */
    size_t          size, cap;
    uint32_t        mtime;           /* seconds, from the clock callback  */
};

void            fs_init(void);                    /* empty root             */
void            fs_set_clock(uint32_t (*now)(void));
struct fs_node *fs_root(void);

struct fs_node *fs_lookup(struct fs_node *cwd, const char *path);
int  fs_create(struct fs_node *cwd, const char *path, enum fs_type type,
               struct fs_node **out);
int  fs_write(struct fs_node *file, const void *data, size_t len);  /* replace */
int  fs_append(struct fs_node *file, const void *data, size_t len);
int  fs_remove(struct fs_node *cwd, const char *path);  /* file or empty dir */
int  fs_move(struct fs_node *cwd, const char *from, const char *to);
int  fs_copy(struct fs_node *cwd, const char *from, const char *to);
void fs_path(const struct fs_node *node, char *buf, size_t size);
const char *fs_strerror(int err);

/* Convenience: create (or truncate) a file at path with this text. */
int  fs_write_file(struct fs_node *cwd, const char *path, const char *text);

struct fs_usage { unsigned files, dirs; size_t bytes, allocated; };
void fs_usage(struct fs_node *dir, struct fs_usage *u);   /* whole subtree */

#endif
