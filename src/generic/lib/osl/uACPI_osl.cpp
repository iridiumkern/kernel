#include <x86_64/interrupts.h>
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
}