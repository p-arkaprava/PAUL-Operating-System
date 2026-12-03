/* src/include/string.h - Paul OS's tiny libk string functions.
 *
 * There is no C library inside a kernel, so we write our own. The names
 * match the standard ones on purpose: GCC is allowed to emit calls to
 * memcpy, memmove, memset and memcmp by itself (for struct copies, large
 * zero-initialisations, or loops it recognises), even with -ffreestanding.
 * If these symbols did not exist the link would fail.
 */
#ifndef PAULOS_STRING_H
#define PAULOS_STRING_H

#include <stddef.h>

void  *memset(void *dst, int value, size_t n);
void  *memcpy(void *restrict dst, const void *restrict src, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
int    memcmp(const void *a, const void *b, size_t n);

size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strncpy(char *restrict dst, const char *restrict src, size_t n);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);           /* the LAST c (Week 6)     */
char  *strcpy(char *restrict dst, const char *restrict src);
size_t strcspn(const char *s, const char *reject); /* length before any of reject */

#endif
