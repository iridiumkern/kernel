#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PCI_MATCH_ANY	0xFF

struct pci_device {
	uint8_t bus;
	uint8_t dev;
	uint8_t func;

	uint16_t vendor;
	uint16_t device;

	uint8_t deviceclass;
	uint8_t subdeviceclass;
	uint8_t prog_if;

	struct pci_device *next;
};

extern struct pci_device *pci_device_list;

void pci_scan(void);

uint8_t pci_read8(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
uint16_t pci_read16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
uint64_t pci_read64(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
void pci_write8(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint8_t  value);
void pci_write16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint16_t value);
void pci_write32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t value);
void pci_write64(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint64_t value);

bool pci_device_exists(uint8_t bus, uint8_t dev, uint8_t func);

bool pci_device_exists_id(uint16_t vendor, uint16_t device);

struct pci_device *pci_find_device(uint8_t deviceclass, uint8_t subdeviceclass, uint8_t prog_if);

#ifdef __cplusplus
}
#endif