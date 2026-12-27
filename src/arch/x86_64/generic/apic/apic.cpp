#include <uacpi/tables.h>
#include <stdbool.h>
#include <cpuid.h>

#define IA32_APIC_BASE_MSR 0x1B
#define IA32_APIC_BASE_MSR_BSP 0x100 // Processor is a BSP
#define IA32_APIC_BASE_MSR_ENABLE 0x800

bool check_apic() {
	uint32_t eax, edx;
	uint32_t tmp; // For the unused registers
	 __cpuid(1, eax, tmp, tmp, edx);
	return edx & bit_APIC;
}

bool apic_init(void) {
	if (!check_apic()) {
		// APIC not supported on this system seemingly.
		return false;
	}
	return true;
}