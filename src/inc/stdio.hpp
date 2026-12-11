#pragma once

#include <stdarg.h>

/**
 * @brief Formatted printing wrapper for vprintf
 * 
 * @param fmt The format string
 * @param ... The arguments being passed
 * @return int The amount of characters printed
 */
extern "C" int printf(const char *fmt, ...);

/**
 * @brief Formatted printing function
 * 
 * @param fmt The format
 * @param args All the arguments
 * @return int Amount of characters printed
 */
extern "C" int vprintf(const char *fmt, va_list args);

/**
 * @brief A simple putchar
 * 
 * @param c The character
 */
extern "C" void putchar_ft(char c);