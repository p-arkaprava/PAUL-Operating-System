/* src/include/calc.h - integer expression evaluator (Day 32).
 *
 * RECURSIVE DESCENT: one C function per precedence level, each calling
 * the next-tighter one. The grammar (loosest first, like C):
 *
 *   expr    = or
 *   or      = xor  { '|'  xor }
 *   xor     = and  { '^'  and }
 *   and     = shift { '&' shift }
 *   shift   = sum  { ('<<' | '>>') sum }
 *   sum     = product { ('+' | '-') product }
 *   product = unary { ('*' | '/' | '%') unary }
 *   unary   = ('-' | '+' | '~') unary | power
 *   power   = primary [ '**' unary ]          (right-associative)
 *   primary = number | '(' expr ')'
 *   number  = 123 | 0x7b | 0b1111011 | 'c'
 *
 * Because `product` is called from inside `sum`, 2+3*4 groups as 2+(3*4)
 * without any precedence table: the call stack IS the parse tree. */
#ifndef PAULOS_CALC_H
#define PAULOS_CALC_H

#include <stdint.h>

/* Returns 0 and sets *result, or -1 and sets *error (a message) and
 * *error_pos (the column where it went wrong). */
int calc_eval(const char *text, int64_t *result, const char **error, int *error_pos);

#endif
