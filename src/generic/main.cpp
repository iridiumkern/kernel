/**
 * @file main.c
 * @author apixeldev
 * @brief Architecture independent entry point for the kernel
 * @version 0.1
 * @date 2026-08-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#include "lib/flanterm/src/flanterm_backends/fb.h"
#include "uacpi/status.h"
#include <libdebug/hexdump.hpp>
#include <kernel.hpp>
#include <limine.hpp>
#include <csprng.h>
#include <stdio.h>

#include <panic.h>
#include <alloc.hpp>
#include <string.h>
#include <pmm.hpp>
#include <log.hpp>

#include <uacpi/uacpi.h>
#include <uacpi/sleep.h>
#include <HAL/pci.h>

#ifdef __x86_64__
#include <x86_64/vmm.hpp>
#endif

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] =
	LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] =
	LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
	.id = LIMINE_FRAMEBUFFER_REQUEST_ID,
	.revision = 0,
	.response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_executable_cmdline_request cmdline_request = {
	.id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID,
	.revision = 0,
	.response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_entropy_request entropy_request = {
	.id = LIMINE_ENTROPY_REQUEST_ID,
	.revision = 0,
	.response = NULL,
	.value_count = 8
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
	.id = LIMINE_HHDM_REQUEST_ID,
	.revision = 0,
	.response = NULL
};

__attribute__((used, section(".limine_requests")))
volatile struct limine_executable_address_request exec_addr_request = {
	.id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
	.revision = 0,
	.response = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request module_request = {
	.id = LIMINE_MODULE_REQUEST_ID,
	.revision = 0,
	.response = NULL,
	.internal_module_count = 0,
	.internal_modules = NULL
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_stack_size_request stack_size_request = {
	.id = LIMINE_STACK_SIZE_REQUEST_ID,
	.revision = 0,
	.response = NULL,
	.stack_size = 1048576 // 1 MiB
};

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

kernel_info_t krnl;

/**
 * @brief Halts the CPU
 * 
 */
static void hcf(void) {
	printf("hcf(): called\n");
	for (;;) {
	}
}

struct flanterm_context *flantermctx = NULL;

// Sets up hardware
// This should be on all architectures.
extern void kinit(void);
extern void kinit_postacpitbl(void);
extern __attribute__((no_stack_protector)) void ssp_init(void);

static uint32_t ansi_colours[8] = {
	0x00000000, // 0 black
	0x00660000, // 1 red
	0x00006600, // 2 green
	0x00663300, // 3 brown
	0x00000066, // 4 blue
	0x00660066, // 5 magenta
	0x00006666, // 6 cyan
	0x00666666, // 7 grey
};

extern "C" void kmain(void) {
	if (!LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision)) {
		hcf();
	}

	if (framebuffer_request.response == NULL ||
		framebuffer_request.response->framebuffer_count < 1) {
		hcf();
	}

	struct limine_framebuffer *framebuffer = framebuffer_request.response->framebuffers[0];

	flantermctx = flanterm_fb_init(NULL, NULL, (uint32_t *)framebuffer->address, framebuffer->width, framebuffer->height, framebuffer->pitch, framebuffer->red_mask_size, framebuffer->red_mask_shift, framebuffer->green_mask_size, framebuffer->green_mask_shift, framebuffer->blue_mask_size, framebuffer->blue_mask_shift, NULL, ansi_colours, NULL, NULL, NULL, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0, FLANTERM_FB_ROTATE_0, true);

	if (flantermctx == NULL) {
		hcf();
	}

	flanterm_clear(flantermctx, true);

	memset(&krnl, 0, sizeof(kernel_info_t));
	krnl.hhdm_offset = hhdm_request.response->offset;
	krnl.kernel_base = exec_addr_request.response->virtual_base;

	bool shouldcrash = false;

	// Checks provided kernel flags
	if (cmdline_request.response != NULL) {
		if (cmdline_request.response->cmdline != NULL) {
			const char* cmdline = cmdline_request.response->cmdline;
			if (strstr(cmdline, "--crash")) {
				shouldcrash = true;
			}
			if (strstr(cmdline, "--permissive")) {
				krnl.permissive_sec = true;
				log::warn("Iridium has been booted into permissive mode!\n");
			}
		}
	}

	// This is not TECHNICALLY perfect as a 1 in N collision chance is possible
	// I have to do this because limine does not expose a flag for if KASLR is enabled, same goes for HHDM randomization
	if (krnl.kernel_base == 0xffffffff80000000 && !krnl.permissive_sec) {
		kpanic("KASLR not enabled!");
	}

	if (krnl.hhdm_offset == 0xffff800000000000 && !krnl.permissive_sec) {
		kpanic("HHDM randomization not enabled!");
	}

	print_logo();
	printf("Iridium %s\n", MAJORVER "." MINORVER "-" GIT_HASH " (" GIT_BRANCH ")");
	printf("Iridium is brought to you under the GPLv3!\n");
	
	// System init
	kinit();

	// Setup CSPRNG & SSP
	uint64_t entropy[8] = {0};

	// Parse limine entropy
	if (entropy_request.response == NULL) {
		kpanic("Limine could not provide entropy");
	}
	if (entropy_request.response->value_count != 8) {
		kpanic("Limine could not provide enough entropy");
	}
	if (entropy_request.response->values == NULL) {
		kpanic("Entropy values are NULL");
	}

	memcpy(&entropy, entropy_request.response->values, sizeof(uint64_t) * 8);

	csprng_init((uint8_t*)&entropy, sizeof(entropy));
	ssp_init();

	pmm_init();
	VirtualMemoryManager::VirtualMemoryManager();
	heap_init();
	pci_scan();

	// Allocates a page of physical memory then maps it
	uint64_t tmpbufphys = pmm_alloc();
	uint64_t tmpbufvirt = VirtualMemoryManager::AllocRange(1);
	VirtualMemoryManager::MapMemory(tmpbufvirt, tmpbufphys, MAP_PRESENT | MAP_NO_EXECUTE | MAP_READ_WRITE);
	
	uacpi_status table_init = uacpi_setup_early_table_access((void*)tmpbufvirt, 4096);

	if (table_init != UACPI_STATUS_OK) {
		kpanic("Could not setup ACPI tables");
	}

	log::debug("uacpi_setup_early_table_access initialized\n");

	// Initialize ACPI specific things post ACPI table setup
	kinit_postacpitbl();

	uacpi_status st = uacpi_initialize(0);
	if (uacpi_unlikely_error(st)) {
		printf("Failed: %d\n", st);
		kpanic("uacpi_initialize failed");
	}

	// Unmap the temporary buffer as it is no longer in use
	VirtualMemoryManager::UnmapMemory(tmpbufvirt);
	VirtualMemoryManager::FreeRange(tmpbufvirt, 1);
	pmm_free(tmpbufphys);

	st = uacpi_namespace_load();
	if (uacpi_unlikely_error(st)) {
		printf("Failed: %d\n", st);
		kpanic("uacpi_namespace_load failed");
	}

	st = uacpi_namespace_initialize();
	if (uacpi_unlikely_error(st)) {
		printf("Failed: %d\n", st);
		kpanic("uacpi_namespace_initialize failed");
	}

	if (shouldcrash) {
		#ifdef __x86_64__
		__asm("ud2");
		#else
		kpanic("Kernel told to crash!");
		#endif
	}

	hcf();
}