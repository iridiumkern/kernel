#ifndef SCHED_H
#define SCHED_H

#include <stdint.h>

static inline void yield(void) {
    #ifdef __x86_64__
    __asm__ volatile("int $0x71");
    #endif
}

static inline int spin_trylock(volatile uint32_t *lock) {
    #ifdef __x86_64__
    uint32_t old = 1;
    __asm__ volatile(
        "xchgl %0, %1"
        : "+r"(old), "+m"(*lock)
        :
        : "memory"
    );
    return old == 0;
    #endif
}

static inline void spin_lock(volatile uint32_t *lock) {
    while (!spin_trylock(lock)) {
        yield();
    }
}

static inline void spin_unlock(volatile uint32_t *lock) {
    #ifdef __x86_64__
    __asm__ volatile("" : : : "memory");
    #endif
    *lock = 0;
}

#endif