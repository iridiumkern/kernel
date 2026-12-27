#include <uacpi/status.h>
#include <uacpi/tables.h>
#include <uacpi/acpi.h>
#include <x86_64/msr.h>
#include <stdbool.h>
#include <cpuid.h>
#include <stdio.h>

#define IA32_APIC_BASE_MSR 0x1B
#define IA32_APIC_BASE_MSR_BSP 0x100 // Processor is a BSP
#define IA32_APIC_BASE_MSR_ENABLE 0x800

bool check_apic() {
	uint32_t eax, edx;
	uint32_t tmp; // For the unused registers
	__cpuid(1, eax, tmp, tmp, edx);
	return edx & bit_APIC;
}

void cpu_set_apic_base(uintptr_t apic) {
	uint32_t eax = ((uint32_t)apic & 0xFFFFF000) | IA32_APIC_BASE_MSR_ENABLE;
	uint32_t edx = (uint32_t)(apic >> 32) & 0x0F;

	wrmsr(IA32_APIC_BASE_MSR, ((uint64_t)edx << 32) | eax);
}

bool apic_init(void) {
	if (!check_apic()) {
		// APIC not supported on this system seemingly.
		return false;
	}

	// Find the MADT
	uacpi_table madt;
	uacpi_status madt_ret = uacpi_table_find_by_signature("APIC", &madt);
	if (madt_ret != UACPI_STATUS_OK) {
		// MADT does not exist
		printf("[DEBUG] UACPI returned: %d\n", madt_ret);
		return false;
	}
	
	acpi_madt *madt_tbl = (acpi_madt*)madt.ptr;
	// Set the APIC base.
	cpu_set_apic_base(madt_tbl->local_interrupt_controller_address);
	return true;
}