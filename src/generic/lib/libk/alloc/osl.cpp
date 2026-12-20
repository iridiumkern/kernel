#include "tlsf.h"
#include <pmm.hpp>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <panic.h>
#include <x86_64/vmm.hpp>
#include <libdebug/hexdump.hpp>

#define PAGE_SIZE 4096
static tlsf_t allocpool = NULL;

bool heap_init(void) {
    // Allocates memory and sets up the heap
    uint64_t alloc = pmm_alloc_pages(512);
    if (alloc == 0) {
        kpanic("Kernel out of Physical Memory!\n");
    }
    uint64_t vaddr = VirtualMemoryManager::AllocRange(512);
    if (vaddr == 0) {
        kpanic("Kernel out of Virtual Memory!\n");
    }

    if (!VirtualMemoryManager::MapRange(vaddr, alloc, 512, MAP_PRESENT | MAP_READ_WRITE | MAP_NO_EXECUTE)) {
        kpanic("Could not map alloc->vaddr with PRES RW NX");
    }

    // 512 pages, each page being 4096 bytes large.
    // Approx 2MB large
    allocpool = tlsf_create_with_pool((void*)vaddr, 512 * 4096);
    if (allocpool == NULL) {
        kpanic("Failed to setup kernel allocation pool.");
    }
    return true;
}

extern "C" void* malloc(size_t size) {
    return tlsf_malloc(allocpool, size);
}

extern "C" void* realloc(void* ptr, size_t size) {
    return tlsf_realloc(allocpool, ptr, size);
}

extern "C" void free(void* ptr) {
    tlsf_free(allocpool, ptr);
}