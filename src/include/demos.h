/* src/include/demos.h - crash-on-purpose demos selected on the command line. */
#ifndef PAULOS_DEMOS_H
#define PAULOS_DEMOS_H

void demos_run(const char *cmdline);  /* run every demo named in cmdline */
void demos_list(void);                /* print the available demo words  */
int  demos_run_one(const char *word); /* -1 if there is no such demo     */

#endif
