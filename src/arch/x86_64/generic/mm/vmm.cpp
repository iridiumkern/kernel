// This code is taken from brightprogrammer/MisraOS

/**
 *@file VirtualMemoryManager.cpp
 *@author Siddharth Mishra (brightprogrammer)
 *@date 01/20/2022
 *@brief Handles virtual memory mapping and stuffs
 *@copyright BSD 3-Clause License

 Copyright (c) 2022, Siddharth Mishra
 All rights reserved.

 Redistribution and use in source and binary forms, with or without
 modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
 list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
 this list of conditions and the following disclaimer in the documentation
 and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
 contributors may be used to endorse or promote products derived from
 this software without specific prior written permission.

 THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include <x86_64/vmm.hpp>
#include <limine.hpp>
#include <kernel.hpp>
#include <panic.h>
#include <string.h>
#include <stdio.h>
#include <pmm.hpp>
#include <log.hpp>

#define PAGE_PHYSICAL_ADDRESS_MASK 0x000ffffffffff000
#define PAGE_FLAGS_MASK            (~PAGE_PHYSICAL_ADDRESS_MASK)
#define PAGE_SIZE                  4096

// turn on given flags
void Page::SetFlags(uint64_t flags){
    value |= flags;
}

// turn off given flags
void Page::UnsetFlags(uint64_t flags) {
    value &= ~flags;
}

// get state of given flags
bool Page::GetFlags(uint64_t flags){
    return (value & flags) != 0;
}

// get address of this mapped page
uint64_t Page::GetAddress(){
    // physical address is up to 52 bits (40-bit PFN)
    return (value & PAGE_PHYSICAL_ADDRESS_MASK) >> 12;
}

// set address of this page
void Page::SetAddress(uint64_t address){
    value &= ~PAGE_PHYSICAL_ADDRESS_MASK;
    value |= (address << 12) & PAGE_PHYSICAL_ADDRESS_MASK;
}

// root element of the page map tree
PageTable* pml4 = nullptr;

// store pml4 physicall address
uint64_t pml4PhysicalAddress = 0;

extern __attribute__((section(".limine_requests"))) volatile struct limine_memmap_request memmap;
extern __attribute__((section(".limine_requests"))) volatile struct limine_executable_address_request exec_addr_request;

static inline void enable_nxe(void) {
    uint32_t lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0xC0000080ULL));
    lo |= (1U << 11);
    asm volatile("wrmsr" : : "c"(0xC0000080ULL), "a"(lo), "d"(hi) : "memory");
}

static inline uint64_t get_maxphyaddr_mask(void) {
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0x80000000U));
    if (eax < 0x80000008U) {
        return PAGE_PHYSICAL_ADDRESS_MASK;
    }
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0x80000008U));
    uint32_t phys_bits = eax & 0xffU;
    if (phys_bits < 36 || phys_bits > 52) {
        phys_bits = 52;
    }
    return ((1ULL << phys_bits) - 1ULL) & ~0xfffULL;
}

extern "C" {
    extern uint8_t __text_start[];
    extern uint8_t __text_end[];
    extern uint8_t __rodata_start[];
    extern uint8_t __rodata_end[];
    extern uint8_t __data_start[];
    extern uint8_t __bss_end[];
}

#define ALIGN_DOWN(x, align) ((uint64_t)(x) & ~((uint64_t)(align) - 1))
#define ALIGN_UP(x, align)   ALIGN_DOWN((uint64_t)(x) + ((uint64_t)(align) - 1), (align))

namespace {
    constexpr size_t VA_ARENA_BYTES = 512ULL * 1024 * 1024; // configurable window
    constexpr size_t VA_ARENA_PAGES = VA_ARENA_BYTES / PAGE_SIZE;
    constexpr size_t VA_BITMAP_WORDS = VA_ARENA_PAGES / 64;

    uint64_t va_arena_base = 0;
    uint64_t va_bitmap[VA_BITMAP_WORDS] = {};
    size_t   va_scan_hint = 0;

    inline void bitmap_set(size_t page) {
        va_bitmap[page >> 6] |= (1ULL << (page & 63));
    }

    inline void bitmap_clear(size_t page) {
        va_bitmap[page >> 6] &= ~(1ULL << (page & 63));
    }

    inline bool bitmap_test(size_t page) {
        return (va_bitmap[page >> 6] & (1ULL << (page & 63))) != 0;
    }

    uint64_t find_free_kernel_pml4_base(PageTable* root) {
        for (uint64_t idx = 256; idx < 512; idx++) {
            if (!root->entries[idx].GetFlags(MAP_PRESENT)) {
                return (idx << 39) | 0xffff000000000000ULL;
            }
        }
        kpanic("[!] No free higher-half PML4 slot for VA arena\n");
        return 0;
    }

    // Finds `count` contiguous zero bits; returns start page or SIZE_MAX.
    size_t find_contiguous_free(size_t count) {
        if (count == 0 || count > VA_ARENA_PAGES) return SIZE_MAX;

        size_t run_start = 0;
        size_t run_len = 0;

        for (size_t pass = 0; pass < 2; pass++) {
            size_t start = (pass == 0) ? va_scan_hint : 0;
            size_t end   = (pass == 0) ? VA_ARENA_PAGES : va_scan_hint;

            if (pass == 1) run_len = 0; // don't stitch across wrap boundary

            for (size_t p = start; p < end; p++) {
                if (!bitmap_test(p)) {
                    if (run_len == 0) run_start = p;
                    run_len++;
                    if (run_len == count) {
                        va_scan_hint = (p + 1 < VA_ARENA_PAGES) ? (p + 1) : 0;
                        return run_start;
                    }
                } else {
                    run_len = 0;
                }
            }
        }

        return SIZE_MAX;
    }
}

namespace VirtualMemoryManager {
    void VirtualMemoryManager(void) {
        // create's page table root entry
        CreatePageMap();
        log::debug("Created Page Map!\n");

        if (!memmap.response || !exec_addr_request.response) {
            kpanic("[-] Limine memmap or exec_addr response is null\n");
            return;
        }

        uint64_t phys_base = exec_addr_request.response->physical_base;
        uint64_t virt_base = exec_addr_request.response->virtual_base;
        size_t memmapCount = memmap.response->entry_count;

        const uint64_t text_start   = ALIGN_DOWN(__text_start,   PAGE_SIZE);
        const uint64_t text_end     = ALIGN_UP(__text_end,       PAGE_SIZE);
        const uint64_t rodata_start = ALIGN_DOWN(__rodata_start, PAGE_SIZE);
        const uint64_t rodata_end   = ALIGN_UP(__rodata_end,     PAGE_SIZE);
        const uint64_t data_start   = ALIGN_DOWN(__data_start,   PAGE_SIZE);
        const uint64_t bss_end      = ALIGN_UP(__bss_end,        PAGE_SIZE);

        for (size_t i = 0; i < memmapCount; i++) {
            struct limine_memmap_entry *entry = memmap.response->entries[i];
            if (entry->type == LIMINE_MEMMAP_BAD_MEMORY) {
                continue;
            }

            uint64_t entry_start = ALIGN_DOWN(entry->base, PAGE_SIZE);
            uint64_t entry_end   = ALIGN_UP(entry->base + entry->length, PAGE_SIZE);

            if (entry->type != LIMINE_MEMMAP_EXECUTABLE_AND_MODULES) {
                for (uint64_t paddr = entry_start; paddr < entry_end; paddr += PAGE_SIZE) {
                    uint64_t vaddr = krnl.hhdm_offset + paddr;
                    MapMemory(vaddr, paddr, MAP_PRESENT | MAP_READ_WRITE | MAP_NO_EXECUTE);
                }
            } else {
                for (uint64_t paddr = entry_start; paddr < entry_end; paddr += PAGE_SIZE) {
                    uint64_t vaddr = virt_base + (paddr - phys_base);

                    uint64_t flags = MAP_PRESENT;
                    if (vaddr >= text_start && vaddr < text_end) {
                        // RX memory (code)
                    } else if (vaddr >= rodata_start && vaddr < rodata_end) {
                        flags |= MAP_NO_EXECUTE;
                    } else if (vaddr >= data_start && vaddr < bss_end) {
                        flags |= MAP_READ_WRITE | MAP_NO_EXECUTE;
                    } else {
                        flags |= MAP_READ_WRITE | MAP_NO_EXECUTE;
                    }

                    MapMemory(vaddr, paddr, flags);
                }
            }
        }

        log::debug("vmm: finished memmap page table population\n");
        // Enable the NX bit
        enable_nxe();

        va_arena_base = find_free_kernel_pml4_base(pml4);

        // load page table into cr3 register
        LoadPageTable();
    }

    // this will create the root node of the page map tree
    void CreatePageMap() {
        if (pml4 == nullptr) {
            pml4PhysicalAddress = pmm_alloc();
            pml4 = (PageTable *)(pml4PhysicalAddress + krnl.hhdm_offset);
            memset(pml4, 0, PAGE_SIZE);
        } else {
            kpanic("[!] Attempt to recreate prexisting root level page map!\n");
        }
    }

    void LoadPageTable() {
        asm volatile("mov cr3, %0" : : "r"(pml4PhysicalAddress) : "memory");
    }

    // get next level of paging
    PageTable* GetNextLevel(PageTable* pageTable, uint64_t entryIndex, bool allocate){
        Page* pte = &pageTable->entries[entryIndex];
        PageTable* pt = nullptr;

        // if page directory entry is not present and allocation is allowed, then allocate it
        if(!pte->GetFlags(MAP_PRESENT)){
            // if allocation isn't allowed then return nullptr
            if(!allocate){
                return nullptr;
            }

            // create page directory pointer
            uint64_t paddr = pmm_alloc();
            uint64_t vaddr = paddr + krnl.hhdm_offset;
            pt = (PageTable*)vaddr;
            memset(reinterpret_cast<void*>(pt), 0, PAGE_SIZE);

            // shift by 12 biits to align it to 0x1000 boundary
            uint64_t phys_mask = get_maxphyaddr_mask();
            pte->value = (paddr & phys_mask) | MAP_PRESENT | MAP_READ_WRITE;
        }else{
            uint64_t paddr = pte->GetAddress() << 12;
            uint64_t vaddr = paddr + krnl.hhdm_offset;
            pt = reinterpret_cast<PageTable*>(vaddr);
        }

        return pt;
    }

    // map given physical memory to virtual memory wiht given flags
    void MapMemory(uint64_t virtualAddress, uint64_t physicalAddress, uint64_t flags) {
        Page* pte = GetPage(virtualAddress, true);
        if (pte == nullptr) return;

        uint64_t phys_mask = get_maxphyaddr_mask();
        uint64_t paddr_aligned = physicalAddress & phys_mask;
        pte->value = paddr_aligned | (flags & PAGE_FLAGS_MASK);
        asm volatile("invlpg [%0]" : : "r"(virtualAddress) : "memory");
    }

    void UnmapMemory(uint64_t virtualAddress) {
        Page* pte = GetPage(virtualAddress, false);
        if (pte == nullptr) return;

        pte->value = 0;
        asm volatile("invlpg [%0]" : : "r"(virtualAddress) : "memory");
    }
    
    uint64_t AllocRange(size_t pages) {
        if (pages == 0 || va_arena_base == 0) return 0;

        size_t start = find_contiguous_free(pages);
        if (start == SIZE_MAX) return 0;

        for (size_t i = 0; i < pages; i++) {
            bitmap_set(start + i);
        }

        return va_arena_base + static_cast<uint64_t>(start) * PAGE_SIZE;
    }

    void FreeRange(uint64_t vaddr, size_t pages) {
        if (pages == 0 || va_arena_base == 0) return;
        if (vaddr < va_arena_base) return;

        uint64_t offset = vaddr - va_arena_base;
        if ((offset % PAGE_SIZE) != 0) return;

        size_t start = static_cast<size_t>(offset / PAGE_SIZE);
        uint64_t max_bytes = static_cast<uint64_t>(VA_ARENA_PAGES - start) * PAGE_SIZE;
        if (static_cast<uint64_t>(pages) * PAGE_SIZE > max_bytes) return;

        for (size_t i = 0; i < pages; i++) {
            UnmapMemory(vaddr + i * PAGE_SIZE);
            bitmap_clear(start + i);
        }

        if (start < va_scan_hint) {
            va_scan_hint = start;
        }
    }

    // get's you a single page corresponding to the given virtual address
    Page* GetPage(uint64_t vaddr, bool allocate) {
        uint64_t virtualAddr = vaddr;

        uint64_t ptIndex   = (vaddr >> 12) & 0x1ff;
        uint64_t pdIndex   = (vaddr >> 21) & 0x1ff;
        uint64_t pdptIndex = (vaddr >> 30) & 0x1ff;
        uint64_t pml4Index = (vaddr >> 39) & 0x1ff;

        PageTable* pdpt = GetNextLevel(pml4, pml4Index, allocate);
        if (pdpt == nullptr) {
            printf("[-] PDPT for vaddr(%lx) doesn't exist or failed to allocate\n", virtualAddr);
            return nullptr;
        }

        PageTable* pd = GetNextLevel(pdpt, pdptIndex, allocate);
        if (pd == nullptr) {
            printf("[-] PD for vaddr(%lx) doesn't exist or failed to allocate\n", virtualAddr);
            return nullptr;
        }

        PageTable* pt = GetNextLevel(pd, pdIndex, allocate);
        if (pt == nullptr) {
            printf("[-] PT for vaddr(%lx) doesn't exist or failed to allocate\n", virtualAddr);
            return nullptr;
        }

        return &pt->entries[ptIndex];
    }

    // Maps multiple pages
    bool MapRange(uint64_t virtualStart, uint64_t physicalStart, size_t pages, uint64_t flags) {
        if (pages == 0) return false;
        if ((virtualStart % PAGE_SIZE) != 0 || (physicalStart % PAGE_SIZE) != 0) return false;

        uint64_t span = static_cast<uint64_t>(pages) * PAGE_SIZE;
        if (span / PAGE_SIZE != pages) return false;
        if (virtualStart > UINT64_MAX - span || physicalStart > UINT64_MAX - span) return false;

        uint64_t phys_mask = get_maxphyaddr_mask();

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

            uint64_t paddr_aligned = pa & phys_mask;
            pte->value = paddr_aligned | (flags & PAGE_FLAGS_MASK);
            asm volatile("invlpg [%0]" : : "r"(va) : "memory");
        }

        return true;
    }

    bool UnmapRange(uint64_t virtualStart, size_t pages) {
        if (pages == 0) return false;

        uint64_t span = (uint64_t)pages * PAGE_SIZE;
        if (span / PAGE_SIZE != pages) return false;
        if (virtualStart > UINT64_MAX - span) return false;

        for (size_t i = 0; i < pages; i++) {
            uint64_t va = virtualStart + i * PAGE_SIZE;

            // Check if GetPage will succeed before clobbering anything; if it fails, continue.
            Page* pte = VirtualMemoryManager::GetPage(va, false);
            if (pte != NULL) {
                pte->value = 0;
                asm volatile("invlpg [%0]" : : "r"(va) : "memory");
            }
        }

        return true;
    }
}