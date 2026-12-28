#include <x86_64/io.h>
#include <kernel.hpp>
#include <stdbool.h>
#include <stdint.h>
#include <panic.h>

extern "C" int gdt_init(uint64_t kernel_stack_top);
extern "C" void idt_init(void);
extern "C" void init_serial();
extern bool apic_init(void);

// Temporary kernel stack for the kernel
static uint8_t kernel_stack[16384];

#define PIC1_DATA	(0x21)
#define PIC2_DATA	(0xA1)

static void PIC_disable(void) {
	outb(PIC1_DATA, 0xff);
	outb(PIC2_DATA, 0xff);
}

void kinit(void) {
	// Sets up COM1
	init_serial();
	// Setup the GDT, TSS, and segments
	gdt_init((uint64_t)(kernel_stack + sizeof(kernel_stack)));

	// Disable the PIC (just in case), interrupts will be handled by ACPI once its setup
	PIC_disable();

	// Sets up the IDT, just the core stuff for exception handling
	idt_init();
}

// Ran after full ACPI table setup
void kinit_postacpitbl() {
	if (!apic_init()) {
		kpanic("Unable to setup APIC.");
	}
}