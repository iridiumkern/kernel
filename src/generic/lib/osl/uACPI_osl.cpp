#include <panic.h>
#include <uacpi/types.h>
#include <uacpi/status.h>
#include <uacpi/kernel_api.h>
#include <x86_64/vmm.hpp>
#include <uacpi/tables.h>
#include <uacpi/acpi.h>
#include <x86_64/io.h>
#include <limine.hpp>
#include <stdlib.h>
#include <log.hpp>

__attribute__((used, section(".limine_requests")))
static volatile struct limine_rsdp_request rsdp_request = {
	.id = LIMINE_RSDP_REQUEST_ID,
	.revision = 0,
	.response = NULL
};

static inline uintptr_t align_down_addr(uintptr_t addr, uintptr_t align) {
    return addr & ~(align - 1U);
}

static inline uintptr_t align_up_addr(uintptr_t addr, uintptr_t align) {
    return (addr + align - 1U) & ~(align - 1U);
}

extern "C" void idt_set_descriptor(uint8_t vector, void* isr, uint8_t flags);

namespace {
    constexpr uint64_t HPET_REG_CAPS      = 0x00;
    constexpr uint64_t HPET_REG_CONFIG    = 0x10;
    constexpr uint64_t HPET_REG_COUNTER   = 0xF0;
    constexpr uint64_t HPET_CFG_ENABLE    = 1ULL << 0;

    volatile uint8_t *hpet_mmio = nullptr;
    uint64_t hpet_period_fs = 0;
    uint64_t hpet_origin = 0;

    inline uint64_t hpet_read64(uint64_t offset) {
        const volatile uint64_t *addr = reinterpret_cast<const volatile uint64_t *>(hpet_mmio + offset);
        return *addr;
    }

    inline void hpet_write64(uint64_t offset, uint64_t val) {
        volatile uint64_t *addr = reinterpret_cast<volatile uint64_t *>(hpet_mmio + offset);
        *addr = val;
    }
}

static bool hpet_clock_init(void) {
    uacpi_table tbl = {};
    if (uacpi_unlikely_error(uacpi_table_find_by_signature(ACPI_HPET_SIGNATURE, &tbl))) {
        return false;
    }

    acpi_hpet *hpet = reinterpret_cast<acpi_hpet *>(tbl.hdr);
    if (hpet->address.address_space_id != UACPI_ADDRESS_SPACE_SYSTEM_MEMORY ||
        hpet->address.address == 0) {
        uacpi_table_unref(&tbl);
        return false;
    }

    uint64_t phys = hpet->address.address;
    uacpi_table_unref(&tbl);

    uint64_t aligned_phys = align_down_addr(phys, 4096);
    uint64_t offset = phys - aligned_phys;
    uint64_t pages = align_up_addr(0x400 + offset, 4096) / 4096;

    uint64_t virt = VirtualMemoryManager::AllocRange(pages);
    if (virt == 0) {
        return false;
    }

    VirtualMemoryManager::MapRange(
        virt, aligned_phys, pages,
        MAP_PRESENT | MAP_READ_WRITE | MAP_NO_EXECUTE | MAP_CACHE_DISABLED
    );

    hpet_mmio = reinterpret_cast<volatile uint8_t *>(virt + offset);

    uint64_t caps = hpet_read64(HPET_REG_CAPS);
    hpet_period_fs = caps >> 32;
    if (hpet_period_fs == 0 || hpet_period_fs > 100000000ULL) {
        return false;
    }

    uint64_t cfg = hpet_read64(HPET_REG_CONFIG);
    if ((cfg & HPET_CFG_ENABLE) == 0) {
        hpet_write64(HPET_REG_CONFIG, cfg | HPET_CFG_ENABLE);
    }

    hpet_origin = hpet_read64(HPET_REG_COUNTER);
    return true;
}

extern "C" {
    uacpi_status uacpi_kernel_get_rsdp(uacpi_phys_addr *out_rsdp_address) {
        if (!out_rsdp_address || !rsdp_request.response || !rsdp_request.response->address) {
            return UACPI_STATUS_NOT_FOUND;
        }

        uint64_t vaddr = reinterpret_cast<uint64_t>(rsdp_request.response->address);
        Page *page = VirtualMemoryManager::GetPage(vaddr, false);
        if (page == nullptr || !page->GetFlags(MAP_PRESENT)) {
            return UACPI_STATUS_NOT_FOUND;
        }

        uint64_t phys_page = page->GetAddress() << 12;
        *out_rsdp_address = static_cast<uacpi_phys_addr>(phys_page | (vaddr & 0xFFFULL));
        return UACPI_STATUS_OK;
    }

    // Memory
    void *uacpi_kernel_map(uacpi_phys_addr addr, uacpi_size len) {
        uint64_t aligned_phys = align_down_addr((uintptr_t)addr, 4096);
        uint64_t offset = (uintptr_t)addr - aligned_phys;
        uint64_t aligned_len = align_up_addr((uintptr_t)len + offset, 4096);
        uint64_t pages = aligned_len / 4096;

        uint64_t virtaddr = VirtualMemoryManager::AllocRange(pages);
        if (virtaddr == 0) {
            return UACPI_MAP_FAILED;
        }

        VirtualMemoryManager::MapRange(
            virtaddr, aligned_phys, pages,
            MAP_PRESENT | MAP_READ_WRITE | MAP_NO_EXECUTE | MAP_CACHE_DISABLED
        );

        return (void *)(virtaddr + offset);
    }

    void uacpi_kernel_unmap(void *addr, uacpi_size len) {
        uintptr_t vaddr = (uintptr_t)addr;
        uintptr_t aligned_virt = align_down_addr(vaddr, 4096);
        uintptr_t offset = vaddr - aligned_virt;
        uint64_t pages = align_up_addr((uintptr_t)len + offset, 4096) / 4096;

        VirtualMemoryManager::UnmapRange(aligned_virt, pages);
    }

    void *uacpi_kernel_alloc(uacpi_size size) {
        return malloc(size);
    }

    void uacpi_kernel_free(void *mem) {
        free(mem);
    }

    // Logging
    void uacpi_kernel_log(uacpi_log_level level, const uacpi_char* str) {
        switch (level) {
            case UACPI_LOG_DEBUG:
            case UACPI_LOG_TRACE:
            log::debug(str);
            break;
            
            case UACPI_LOG_ERROR:
            log::error(str);
            break;
            
            case UACPI_LOG_WARN:
            log::warn(str);
            break;
            
            case UACPI_LOG_INFO:
            log::info(str);
            break;
        }
    }
    
    // PCI
    uacpi_status uacpi_kernel_pci_device_open(uacpi_pci_address address, uacpi_handle *out_handle) {
        (void)address;
        (void)out_handle;
        return UACPI_STATUS_UNIMPLEMENTED;
    }

    void uacpi_kernel_pci_device_close(uacpi_handle handle) {
        (void)handle;
        return;
    }

    uacpi_status uacpi_kernel_pci_read8(uacpi_handle device, uacpi_size offset, uacpi_u8 *value) {
        (void)device;
        (void)offset;
        (void)value;
        return UACPI_STATUS_UNIMPLEMENTED;
    }
    
    uacpi_status uacpi_kernel_pci_read16(uacpi_handle device, uacpi_size offset, uacpi_u16 *value) {
        (void)device;
        (void)offset;
        (void)value;
        return UACPI_STATUS_UNIMPLEMENTED;
    }
    
    uacpi_status uacpi_kernel_pci_read32(uacpi_handle device, uacpi_size offset, uacpi_u32 *value) {
        (void)device;
        (void)offset;
        (void)value;
        return UACPI_STATUS_UNIMPLEMENTED;
    }
    
    uacpi_status uacpi_kernel_pci_write8(uacpi_handle device, uacpi_size offset, uacpi_u8 value) {
        (void)device;
        (void)offset;
        (void)value;
        return UACPI_STATUS_UNIMPLEMENTED;
    }
    
    uacpi_status uacpi_kernel_pci_write16(uacpi_handle device, uacpi_size offset, uacpi_u16 value) {
        (void)device;
        (void)offset;
        (void)value;
        return UACPI_STATUS_UNIMPLEMENTED;
    }
    
    uacpi_status uacpi_kernel_pci_write32(uacpi_handle device, uacpi_size offset, uacpi_u32 value) {
        (void)device;
        (void)offset;
        (void)value;
        return UACPI_STATUS_UNIMPLEMENTED;
    }

    // IO ports

    uacpi_status uacpi_kernel_io_read8(uacpi_handle handle, uacpi_size offset, uacpi_u8 *out_value) {
        *out_value = inb((uint16_t)(uint64_t)handle + offset);
        return UACPI_STATUS_OK;
    }
    uacpi_status uacpi_kernel_io_read16(uacpi_handle handle, uacpi_size offset, uacpi_u16 *out_value) {
        *out_value = inw((uint16_t)(uint64_t)handle + offset);
        return UACPI_STATUS_OK;
    }
    uacpi_status uacpi_kernel_io_read32(uacpi_handle handle, uacpi_size offset, uacpi_u32 *out_value) {
        *out_value = inl((uint16_t)(uint64_t)handle + offset);
        return UACPI_STATUS_OK;
    }

    uacpi_status uacpi_kernel_io_write8(uacpi_handle handle, uacpi_size offset, uacpi_u8 in_value) {
        outb((uint16_t)(uint64_t)handle + offset, in_value);
        return UACPI_STATUS_OK;
    }
    
    uacpi_status uacpi_kernel_io_write16(uacpi_handle handle, uacpi_size offset, uacpi_u16 in_value) {
        outw((uint16_t)(uint64_t)handle + offset, in_value);
        return UACPI_STATUS_OK;
    }
    
    uacpi_status uacpi_kernel_io_write32(uacpi_handle handle, uacpi_size offset, uacpi_u32 in_value) {
        outl((uint16_t)(uint64_t)handle + offset, in_value);
        return UACPI_STATUS_OK;
    }

    uacpi_status uacpi_kernel_io_map(uacpi_io_addr base, uacpi_size len, uacpi_handle *out_handle) {
        *out_handle = (uacpi_handle*)base;
        (void)len;
        return UACPI_STATUS_OK;
    }
    
    void uacpi_kernel_io_unmap(uacpi_handle handle) {
        (void)handle;
        return;
    }

    // Time stuff
    // Based all on the nanosecond system
    // Yes it does in fact use the early system tables
    // However afaik this function is not called during table init
    uacpi_u64 uacpi_kernel_get_nanoseconds_since_boot(void) {
        if (!hpet_mmio || hpet_period_fs == 0) {
            hpet_clock_init();
            return 0;
        }

        uint64_t now = hpet_read64(HPET_REG_COUNTER);
        uint64_t ticks = (now >= hpet_origin) ? (now - hpet_origin) : 0;

        const uint64_t denom = 1000000ULL;
        uint64_t q = ticks / denom;
        uint64_t r = ticks % denom;

        // (q * period_fs) + ((r * period_fs) / 1e6)
        return q * hpet_period_fs + (r * hpet_period_fs) / denom;
    }

    void uacpi_kernel_stall(uacpi_u8 usec) {
        uint64_t start = uacpi_kernel_get_nanoseconds_since_boot();
        uint64_t wait_ns = (uint64_t)usec * 1000ULL;

        while ((uacpi_kernel_get_nanoseconds_since_boot() - start) < wait_ns) {
        }
    }

    void uacpi_kernel_sleep(uacpi_u64 msec) {
        uint64_t start = uacpi_kernel_get_nanoseconds_since_boot();
        uint64_t wait_ns = msec * 1000000ULL;

        while ((uacpi_kernel_get_nanoseconds_since_boot() - start) < wait_ns) {
        }
    }

    // Locks
    // Locks: Spinlocks
    struct uacpi_spinlock {
        volatile uint32_t locked;
    };

    uacpi_handle uacpi_kernel_create_spinlock(void) {
        struct uacpi_spinlock *lock = (struct uacpi_spinlock *)uacpi_kernel_alloc(sizeof(*lock));
        if (!lock) {
            return nullptr;
        }
        lock->locked = 0;
        return lock;
    }

    void uacpi_kernel_free_spinlock(uacpi_handle handle) {
        uacpi_kernel_free(handle);
    }

    uacpi_cpu_flags uacpi_kernel_lock_spinlock(uacpi_handle handle) {
        uacpi_cpu_flags flags = 0;
        #ifdef __x86_64__
        __asm__ volatile("pushfq; pop %0; cli" : "=r"(flags) : : "memory");
        #endif
        struct uacpi_spinlock *lock = (struct uacpi_spinlock *)handle;
        if (!lock) {
            return flags;
        }
        while (__atomic_test_and_set(&lock->locked, __ATOMIC_ACQUIRE)) {
        #ifdef __x86_64__
            __asm__ volatile("pause");
        #endif
        }
        return flags;
    }

    void uacpi_kernel_unlock_spinlock(uacpi_handle handle, uacpi_cpu_flags flags) {
        struct uacpi_spinlock *lock = (struct uacpi_spinlock *)handle;
        if (lock) {
            __atomic_clear(&lock->locked, __ATOMIC_RELEASE);
        }
        #ifdef __x86_64__
        if (flags & (1ULL << 9)) {
            __asm__ volatile("sti" : : : "memory");
        }
        #else
        (void)flags;
        #endif
    }

    // Locks: Semaphores
    // These are kinda stubbed out as just spinlocks for now
    // But hey it works
    uacpi_handle uacpi_kernel_create_semaphore(uacpi_u32 initial_units) {
        (void)initial_units;
        return uacpi_kernel_create_spinlock();
    }

    void uacpi_kernel_free_semaphore(uacpi_handle handle) {
        uacpi_kernel_free_spinlock(handle);
    }

    static uacpi_cpu_flags sem_irq_flags = 0;

    uacpi_status uacpi_kernel_wait_for_semaphore(uacpi_handle handle, uacpi_u16 timeout_ms) {
        (void)timeout_ms;
        sem_irq_flags = uacpi_kernel_lock_spinlock(handle);
        return UACPI_STATUS_OK;
    }

    void uacpi_kernel_signal_semaphore(uacpi_handle handle) {
        uacpi_kernel_unlock_spinlock(handle, sem_irq_flags);
    }

    // Interrupts
    uacpi_interrupt_state uacpi_kernel_disable_interrupts(void) {
        #ifdef __x86_64__
        __asm("cli");
        #else
        kpanic("Attempting to disable interrupts when they are not implemented on this architecture.");
        #endif
        return 0;
    }

    void uacpi_kernel_restore_interrupts(uacpi_interrupt_state state) {
        (void)state;
        #ifdef __x86_64__
        __asm("sti");
        #else
        kpanic("Attempting to enable interrupts when they are not implemented on this architecture.");
        #endif
    }

    uacpi_status uacpi_kernel_handle_firmware_request(uacpi_firmware_request*) {
        kpanic("Unimplemented");
        return UACPI_STATUS_DENIED; // Denied because HOW THE FUCK DID YOU REACH THIS?
    }

    uacpi_status uacpi_kernel_install_interrupt_handler(uacpi_u32 irq, uacpi_interrupt_handler handler, uacpi_handle ctx,uacpi_handle *out_irq_handle) {
        (void)irq;
        (void)out_irq_handle;
        (void)ctx;
        idt_set_descriptor(irq, (void*)handler, 0x8E);
        return UACPI_STATUS_OK;
    }

    uacpi_status uacpi_kernel_uninstall_interrupt_handler(uacpi_interrupt_handler, uacpi_handle irq_handle) {
        (void)irq_handle;
        return UACPI_STATUS_UNIMPLEMENTED;
    }

    // Iridium does not implement work items as we simply just do the work instantly.
    // This is all stubbed out and is (technically) spec compliant.
    uacpi_thread_id uacpi_kernel_get_thread_id(void) {
        return (void*)1;
    }

    uacpi_handle uacpi_kernel_create_work_item(void) {
        return (uacpi_handle)1;
    }
    void uacpi_kernel_free_work_item(uacpi_handle) {
        return;
    }
    void uacpi_kernel_schedule_work(uacpi_work_type, uacpi_handle work_item, uacpi_work_handler handler, uacpi_handle ctx) {
        (void)ctx;
        (void)handler;
        (void)work_item;
        return;
    }
    uacpi_status uacpi_kernel_wait_for_work_completion(void) {
        return UACPI_STATUS_OK;
    }
}