/* src/include/editor.h - the full-screen text editor (Day 33). */
#ifndef PAULOS_EDITOR_H
#define PAULOS_EDITOR_H

/* Edit a ramfs file (created on the first save if it doesn't exist).
 * Returns when the user quits; -1 if it could not start. */
int edit_file(const char *path);

#endif
