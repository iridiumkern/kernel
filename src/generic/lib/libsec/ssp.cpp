#include <csprng.h>
#include <stdint.h>
#include <panic.h>

// This value gets replaced by ssp_init
extern "C" uintptr_t __stack_chk_guard = 0x595e9fbd94fda766;

__attribute__((no_stack_protector)) void ssp_init(void) {
	uintptr_t tmpbuf;
	if (csprng_random((uint8_t*)&tmpbuf, sizeof(uintptr_t))) {
		__stack_chk_guard = tmpbuf;
		secure_zero(&tmpbuf, sizeof(uintptr_t));
		return;
	} else {
		kpanic("Could not init SSP!");
	}
}

__attribute__((noreturn)) extern "C" void __stack_chk_fail(void) {
	kpanic("SSP triggered!");
}
