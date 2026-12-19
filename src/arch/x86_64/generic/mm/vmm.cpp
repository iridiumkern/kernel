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
#include <panic.hpp>
#include <string.h>
#include <stdio.h>
#include <pmm.hpp>
#include <log.hpp>

#define PAGE_PHYSICAL_ADDRESS_MASK 0x000ffffffffff000
#define PAGE_SIZE 4096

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
    return (value & flags) > 0 ? true : false;
}

// get address of this mapped page
uint64_t Page::GetAddress(){
    // physical address is 40 bits only
    return (value & PAGE_PHYSICAL_ADDRESS_MASK) >> 12;
}

// set address of this page
void Page::SetAddress(uint64_t address){
    value &= 0xfff0000000000fff;
    value |= (address << 12) & PAGE_PHYSICAL_ADDRESS_MASK;
}

// root element of the page map tree
PageTable* pml4 = nullptr;

// store pml4 physicall address
uint64_t pml4PhysicalAddress = 0;

extern __attribute__((section(".limine_requests"))) volatile struct limine_memmap_request memmap;
extern __attribute__((section(".limine_requests"))) volatile struct limine_executable_address_request exec_addr_request;

static inline void enable_nxe(void) {
    uint64_t efer;
    asm volatile("rdmsr" : "=a"(efer) : "c"(0xC0000080ULL) : "rdx");
    uint64_t hi;
    asm volatile("rdmsr" : "=d"(hi) : "c"(0xC0000080ULL) : "eax");
    uint64_t val = (hi << 32) | (efer & 0xFFFFFFFFULL) | (1ULL << 11);
    asm volatile("wrmsr" : : "c"(0xC0000080ULL), "a"((uint32_t)val), "d"((uint32_t)(val >> 32)) : "memory");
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

namespace VirtualMemoryManager {
    void VirtualMemoryManager(void) {
        // create's page table root entry
        CreatePageMap();
        log::debug("Created Page Map!");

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

            if (entry->type != LIMINE_MEMMAP_EXECUTABLE_AND_MODULES) {
                for (size_t p = 0; p < entry->length; p += PAGE_SIZE) {
                    uint64_t paddr = entry->base + p;
                    uint64_t vaddr = krnl.hhdm_offset + paddr;
                    MapMemory(vaddr, paddr, MAP_PRESENT | MAP_READ_WRITE);
                }
            } else {
                for (size_t p = 0; p < entry->length; p += PAGE_SIZE) {
                    uint64_t paddr = entry->base + p;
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
        
        log::debug("vmm: finished memmap page table population");
        printf("[DEBUG] Kernel base Addr: %llx\n", exec_addr_request.response->virtual_base);
        // Enable the NX bit
        enable_nxe();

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
            pte->SetAddress(paddr >> 12);
            pte->SetFlags(MAP_PRESENT | MAP_READ_WRITE);
        }else{
            uint64_t paddr = pte->GetAddress() << 12;
            uint64_t vaddr = paddr + krnl.hhdm_offset;
            pt = reinterpret_cast<PageTable*>(vaddr);
        }

        return pt;
    }

    // map given physical memory to virtual memory wiht given flags
    void MapMemory(uint64_t virtualAddress, uint64_t physicalAddress, uint64_t flags){
        // get page table entry
        Page* pte = GetPage(virtualAddress, true);
        if(pte == nullptr) return;

        // map physical address 4kb aligned
        pte->SetAddress(physicalAddress >> 12);
        pte->SetFlags(flags);
        asm volatile("invlpg [%0]" : : "r"(virtualAddress) : "memory");
    }

    // get's you a single page corresponding to the given virtual address:w
    Page* GetPage(uint64_t vaddr, bool allocate){
        // cache this value
        uint64_t virtualAddr = vaddr;

        // get page index
        vaddr >>= 12;
        uint64_t pageIndex = vaddr & 0x1ff; // 0x1ff = 511 or 512 - 1

        // find table index
        vaddr >>= 9;
        uint64_t pml1Index = vaddr & 0x1ff;

        // find page directory index
        vaddr >>= 9;
        uint64_t pml2Index = vaddr & 0x1ff;

        // find page directory pointer index
        vaddr >>= 9;
        uint64_t pml3Index = vaddr & 0x1ff;

        // get page directory pointer from PML4
        PageTable* pml3 = GetNextLevel(pml4, pml3Index, allocate);
        if(pml3 == nullptr){
            printf("[-] PML3 for vaddr(%lx) doesn't exists or failed to allocate\n", virtualAddr);
            return nullptr;
        }

        // get page directory from page directory pointer
        PageTable* pml2 = GetNextLevel(pml3, pml2Index, allocate);
        if(pml2 == nullptr){
            printf("[-] PML2 for vaddr(%lx) doesn't exists or failed to allocate\n", virtualAddr);
            return nullptr;
        }


        // get page table from page directory
        PageTable* pml1 = GetNextLevel(pml2, pml1Index, allocate);
        if(pml1 == nullptr){
            printf("[-] PML1 for vaddr(%lx) doesn't exists or failed to allocate\n", virtualAddr);
            return nullptr;
        }


        // get page from page table
        Page *pte = &pml1->entries[pageIndex];
        if(pte == nullptr){
            printf("[-] Page Table Entry for vaddr(%lx) doesn't exists or failed to allocate\n", virtualAddr);
            return nullptr;
        }

        //while(true) asm("hlt");

        return pte;
    }
}