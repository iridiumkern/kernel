#include <x86_64/lapic.h>
#include <stdint.h>

static uint64_t tick_ms = 0;

extern void write_serial(char c);

void timer_tick(void) {
    tick_ms++;
    write_serial('T');
    lapic_eoi();
}

uint64_t get_ticks(void) {
    return tick_ms;
}