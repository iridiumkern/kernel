#pragma once

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Holds context for the kernel to use, basically the kernels state
 * 
 */
typedef struct kernel_info_t {
	// Higher Half Direct Map 
	uint64_t hhdm_offset;
	// Kernel virtual abse
	uint64_t kernel_base;
	// Is the system running ACPI 2.0+
	bool acpi2;
	// Permissive Security mode
	// Ex: SMAP & SMEP are still enabled but instead violations are logged
	// Enabled by --permissive
	bool permissive_sec;
}kernel_info_t;

// Kernel state
extern kernel_info_t krnl;

// Prints ASCII art of the text "IRIDIUM"
void print_logo(void);