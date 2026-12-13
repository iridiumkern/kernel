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
#include "sec/memory.hpp"
#include <acpi/sdp.hpp>
#include <stdlib.hpp>
#include <kernel.hpp>
#include <limine.hpp>
#include <stdio.h>

#include <sec/random.hpp>
#include <scheduler.hpp>
#include <panic.hpp>
#include <string.h>
#include <pmm.hpp>
#include <tar.hpp>
#include <elf.hpp>
#include <vfs.hpp>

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
static volatile struct limine_hhdm_request hhdm_request = {
	.id = LIMINE_HHDM_REQUEST_ID,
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
		__asm__ volatile ("hlt");
	}
}

struct flanterm_context *flantermctx = NULL;

// Sets up hardware
// This should be on all architectures.
extern void kinit(void);
extern void print_logo(void);
extern void sspsetup(void);
extern uintptr_t tar_init(uintptr_t address);
__attribute((noreturn)) extern "C" void jump_usermode(uint64_t ip, uint64_t sp);
extern bool setcurthrd(thread_t *thrd);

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

	print_logo();
	printf("Iridium %s\n", MAJORVER "." MINORVER "-" GIT_HASH " (" GIT_BRANCH ")");
	printf("Iridium is brought to you under the GPLv3!\n");
	#ifdef DEBUG
	printf("This build was compiled as a DEBUG build and therefore should not be used for any security purposes, key generation and other such things are likely able to be compromised!\n");
	#endif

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
			}
		}
	}
	
	// System init
	kinit();
	pmm_init();
	#ifdef __x86_64__
	vmm_init();
	#endif
	heap_init();
	
	if (!security::crypto::csprng_init()) {
		kpanic("CSPRNG_INIT FAILED!\n");
	}

	sspsetup();
	acpi::parse_acpi();

	vfs::vfs_init();

	if (shouldcrash) {
		#ifdef __x86_64__
		__asm("ud2");
		#else
		kpanic("Kernel told to crash!");
		#endif
	}
	
	// Load userland.tar
	if (module_request.response->module_count != 1) {
		// Kernel should only have one module, a tar file
		kpanic("Passed more than one file! Only file should be userland.tar!\n");
	}

	// Allow user memory access
	security::memory::accusermem();

	tar_init((uintptr_t)(module_request.response->modules[0]->address));
	struct tar_wrapper *usr = tar_getfile("init.elf");
	if (usr == NULL) {
		kpanic("Unable to get PID0 binary!");
	}
	uint8_t *data = (uint8_t*)usr->address;

	#ifdef __x86_64__
	uint64_t newcr3 = vmm_create_address_space();
	write_cr3(newcr3);

	uint64_t load = elf_load_file(data, (size_t)usr->h.size);

	if (load == 0) {
		kpanic("LOAD == 0 WHEN LOADING INIT.ELF!");
	}
	
	uint64_t physstck = pmm_alloc_pages(4);
	uint64_t virtstck = vmm_find_free_pages(4, true);
	vmm_map_pages(virtstck, physstck, 4, VMM_P | VMM_US | VMM_RW);
	memset((void*)virtstck, 0, (4096 * 4));

	// Create the new proc (in this case it should be PID0)
	process_t *proc = addproc();
	if (proc == NULL) {
		kpanic("SCHED OOM!\n");
	} else if (proc->pid != 0) {
		kpanic("First allocated process did not have PID0! PID was: %d\n", proc->pid);
	}
	proc->process_paging_struct = newcr3;
	proc->uid = 1;
	thread_t *thrd = addthrd(proc->pid);
	thrd->instruction_ptr = (uintptr_t)load;
	thrd->stack_ptr = (uintptr_t)(virtstck + (4096 * 4));
	thrd->state = THREAD_RUNNING;

	if (!setcurthrd(thrd)) {
		kpanic("Failed to set current thread!\n");
	}

	// Stop kernel from touching userland memory
	security::memory::lockusermem();

	jump_usermode(thrd->instruction_ptr, thrd->stack_ptr);
	#endif
	hcf();
}