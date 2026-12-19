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

static bool MapRange(uint64_t virtualStart, uint64_t physicalStart, size_t pages, uint64_t flags) {
    if (pages == 0) return false;
    if ((virtualStart % PAGE_SIZE) != 0 || (physicalStart % PAGE_SIZE) != 0) return false;

    uint64_t span = static_cast<uint64_t>(pages) * PAGE_SIZE;
    if (span / PAGE_SIZE != pages) return false;
    if (virtualStart > UINT64_MAX - span || physicalStart > UINT64_MAX - span) return false;

    for (size_t i = 0; i < pages; i++) {
        uint64_t va = virtualStart + i * PAGE_SIZE;
        uint64_t pa = physicalStart + i * PAGE_SIZE;

        // Check if GetPage will succeed before clobbering anything; if it fails, unwind.
        Page* pte = VirtualMemoryManager::GetPage(va, true);
        if (pte == nullptr) {
            for (size_t j = 0; j < i; j++) {
                VirtualMemoryManager::UnmapMemory(virtualStart + j * PAGE_SIZE);
            }
            return false;
        }

        uint64_t paddr_aligned = pa & 0x000ffffffffff000;
        pte->value = paddr_aligned | flags;
        asm volatile("invlpg [%0]" : : "r"(va) : "memory");
    }

    return true;
}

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

    if (!MapRange(vaddr, alloc, 512, MAP_PRESENT | MAP_READ_WRITE | MAP_NO_EXECUTE)) {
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