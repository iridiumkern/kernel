#include "x86_64/vmm.hpp"
#include <uacpi/status.h>
#include <uacpi/tables.h>
#include <uacpi/acpi.h>
#include <x86_64/msr.h>
#include <stdbool.h>
#include <cpuid.h>
#include <stdio.h>

extern void lapic_init(uint8_t* lapic);

#define IA32_APIC_BASE_MSR         0x1BU
#define IA32_APIC_BASE_MSR_BSP     (1ULL << 8)
#define IA32_APIC_BASE_MSR_EXTD    (1ULL << 10)
#define IA32_APIC_BASE_MSR_ENABLE  (1ULL << 11)
#define IA32_APIC_BASE_ADDR_MASK   0x000FFFFFFFFFF000ULL

bool check_apic() {
	uint32_t eax, edx;
	uint32_t tmp; // For the unused registers
	__cpuid(1, eax, tmp, tmp, edx);
	return edx & bit_APIC;
}

void cpu_set_apic_base(uintptr_t apic) {
	uint64_t msr = rdmsr(IA32_APIC_BASE_MSR);
	msr &= ~IA32_APIC_BASE_ADDR_MASK;
	msr |= ((uint64_t)apic & IA32_APIC_BASE_ADDR_MASK) | IA32_APIC_BASE_MSR_ENABLE;
	wrmsr(IA32_APIC_BASE_MSR, msr);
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
	
	struct acpi_madt *madt_tbl = (struct acpi_madt *)madt.ptr;
	uintptr_t lapic_base = madt_tbl->local_interrupt_controller_address;

	// Parses the MADT
	const uint8_t *cur = (const uint8_t *)madt_tbl->entries;
	const uint8_t *end = (const uint8_t *)madt_tbl + madt_tbl->hdr.length;
	while (cur + sizeof(struct acpi_entry_hdr) <= end) {
		const struct acpi_entry_hdr *hdr = (const struct acpi_entry_hdr *)cur;
		if (hdr->length < sizeof(struct acpi_entry_hdr) || cur + hdr->length > end) {
			break;
		}

		switch (hdr->type) {
			// C++ makes me use the braces here
			// Do NOT use braces whenever you can avoid them

			// Handles setting up the LAPIC
			// Well more accurate to say that it WILL
			// I have not set it up yet because the LAPIC is a (somewhat) PITA to setup
			case ACPI_MADT_ENTRY_TYPE_LAPIC: {
				acpi_madt_lapic *lapic = (acpi_madt_lapic*)cur;
				printf("Found LAPIC #%x\n", lapic->id);
				break;
			}
			// Overrides the value of lapic_base
			// Usually found on 64bit systems
			// Though I have not seen it on my devices when testing this on real hardware
			case ACPI_MADT_ENTRY_TYPE_LAPIC_ADDRESS_OVERRIDE: {
				acpi_madt_lapic_address_override *lapic_addr = (acpi_madt_lapic_address_override*)cur;
				lapic_base = lapic_addr->address;
			}
			case ACPI_MADT_ENTRY_TYPE_LAPIC_NMI: {
				acpi_madt_lapic_nmi *nmi = (acpi_madt_lapic_nmi*)cur;
				printf("[DEBUG] Found NMI for UID %x\n", nmi->uid);
			}
			default:
				break;
		}

		cur += hdr->length;
	}

	printf("[DEBUG] LAPIC phys located at: %llx\n", lapic_base);
	
	// Map in the lapic base
	uint64_t lapic_virt = VirtualMemoryManager::AllocRange(1);
	VirtualMemoryManager::MapMemory(lapic_virt, lapic_base, MAP_PRESENT | MAP_READ_WRITE | MAP_CACHE_DISABLED | MAP_WRITE_THROUGH);
	
	// Sets up the lapic
	lapic_init((uint8_t*)lapic_virt);

	cpu_set_apic_base(lapic_base);
	uacpi_table_unref(&madt);
	return true;
}