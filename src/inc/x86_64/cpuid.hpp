#pragma once

#include <stdint.h>

static inline void cpuid(uint32_t leaf, uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx) {
    uint32_t a, b, c, d;

    __asm__ volatile (
        "cpuid"
        : "=a"(a),
          "=b"(b),
          "=c"(c),
          "=d"(d)
        : "a"(leaf),
          "c"(0)
        : "cc"
    );

    *eax = a;
    *ebx = b;
    *ecx = c;
    *edx = d;
}