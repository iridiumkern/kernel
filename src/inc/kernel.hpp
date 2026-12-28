#pragma once

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Holds information about the kernel's ACPI state
 * 
 */
typedef struct acpi_info_t {
	// Is the kernel running ACPI 2.0 or above
	bool acpi2;
}acpi_info_t;

/**
 * @brief Holds context for the kernel to use, basically the kernels state
 * 
 */
typedef struct kernel_info_t {
	// Information about the kernel's ACPI state
	acpi_info_t acpi;

	// Higher Half Direct Map 
	uint64_t hhdm_offset;
	// Kernel virtual abse
	uint64_t kernel_base;
	// Permissive Security mode
	// Ex: You can boot without HHDM randomization and KASLR
	// Enabled by --permissive
	bool permissive_sec;
}kernel_info_t;

// Kernel state
extern kernel_info_t krnl;

// Prints ASCII art of the text "IRIDIUM"
void print_logo(void);