#include <panic.hpp>
#include <stdint.h>

#define STACK_CHK_GUARD 0x595e9fbd94fda766
uintptr_t __stack_chk_guard = STACK_CHK_GUARD;

__attribute__((noreturn))
extern "C" void __stack_chk_fail(void) {
    kpanic("SSP triggered!");
}
