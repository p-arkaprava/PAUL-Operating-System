/* src/include/shell.h - what command modules share with the monitor.
 *
 * Commands are grouped (system, memory, files, tools...). Each group
 * lives in its own file and hands the monitor a table; `help` prints the
 * groups with a heading each, and Tab completion searches all of them. */
#ifndef PAULOS_SHELL_H
#define PAULOS_SHELL_H

#include <stddef.h>
#include <stdint.h>
#include "ramfs.h"

struct command {
    const char *name;
    const char *help;
    void      (*fn)(const char *args);
};

struct command_group {
    const char           *title;
    const struct command *cmds;
    unsigned              count;
};

/* Groups defined outside monitor.c */
extern const struct command_group fs_commands;       /* fscmds.c (Day 31) */
extern const struct command_group tool_commands;     /* tools.c  (Day 32) */
extern const struct command_group gfx_commands;      /* gfxcmds.c (Week 6) */
void gfx_boot_desktop(void);                         /* Day 40           */

/* fscmds.c: the shell's current directory, and the starting files. */
void            shell_fs_init(void);
struct fs_node *shell_cwd(void);
void            shell_prompt_path(char *buf, unsigned size);   /* "~/docs" */
const char     *shell_file_names(unsigned i, void *ctx);       /* for Tab   */
void            shell_complete_dir(const char *dir, size_t len, void *ctx);

/* "1234", "0x1f00" -> number. Returns 0 if the text is not a number. */
int parse_number(const char *s, uint32_t *out);

/* Split off the first word: returns it (terminated), *rest = what follows. */
char *next_word(char **rest);

#endif
