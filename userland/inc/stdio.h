#ifndef STDIO_H
#define STDIO_H

#include <stddef.h>
#include <stdint.h>

#ifndef __va_list_defined
#define __va_list_defined
typedef __builtin_va_list va_list;
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, type)   __builtin_va_arg(ap, type)
#define va_end(ap)         __builtin_va_end(ap)
#define va_copy(dst, src)  __builtin_va_copy(dst, src)
#endif

#define EOF (-1)

void putchar(const char c);
void puts(const char *str);
char getchar(void);
int vprintf(const char *fmt, va_list args);
int printf(const char *fmt, ...);

#endif