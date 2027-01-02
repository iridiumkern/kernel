#include <x86_64/vmm.hpp>
#include <stdint.h>
#include <panic.h>

static uint64_t ioapic_virt = 0;

extern void ioapic_init(uint64_t ioapic_phys) {
    ioapic_virt = VirtualMemoryManager::AllocRange(1);
    if (ioapic_virt == 0) {
        kpanic("IOAPIC failed to map!");
    }
    VirtualMemoryManager::MapMemory(ioapic_virt, ioapic_phys, MAP_PRESENT | MAP_READ_WRITE | MAP_NO_EXECUTE | MAP_CACHE_DISABLED | MAP_WRITE_THROUGH);


}