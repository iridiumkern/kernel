#include <HAL/pci.h>
#include <x86_64/io.h>
#include <stdlib.h>

#define PCI_ADDR	0xCF8
#define PCI_DATA	0xCFC
#define PCI_NO_DEV	0xFFFF
#define PCI_MAX_DEVICES	256

struct pci_device *pci_device_list = NULL;

static inline uint32_t pci_addr(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
	return (1U << 31) | ((uint32_t)bus  << 16) | ((uint32_t)dev  << 11) | ((uint32_t)func << 8) | (offset & 0xFC);
}

static void pci_register_device(uint8_t bus, uint8_t dev, uint8_t func) {
	struct pci_device *d = malloc(sizeof(struct pci_device));
	if (!d)
		return;

	d->bus		= bus;
	d->dev		= dev;
	d->func		= func;

	d->vendor	= pci_read16(bus, dev, func, 0x00);
	d->device	= pci_read16(bus, dev, func, 0x02);

	d->deviceclass	= pci_read8(bus, dev, func, 0x0B);
	d->subdeviceclass	= pci_read8(bus, dev, func, 0x0A);
	d->prog_if	= pci_read8(bus, dev, func, 0x09);

	d->next		= pci_device_list;
	pci_device_list = d;
}

struct pci_device *pci_find_device(uint8_t deviceclass, uint8_t subdeviceclass, uint8_t prog_if) {
	struct pci_device *d = pci_device_list;

	while (d) {
		if (deviceclass!= PCI_MATCH_ANY && d->deviceclass!= deviceclass) {
			d = d->next;
			continue;
		}

		if (subdeviceclass!= PCI_MATCH_ANY && d->subdeviceclass!= subdeviceclass) {
			d = d->next;
			continue;
		}

		if (prog_if != PCI_MATCH_ANY && d->prog_if != prog_if) {
			d = d->next;
			continue;
		}

		return d;
	}

	return NULL;
}

uint8_t pci_read8(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
	outl(PCI_ADDR, pci_addr(bus, dev, func, offset));
	uint32_t v = inl(PCI_DATA);
	return (v >> ((offset & 3) * 8)) & 0xFF;
}

uint16_t pci_read16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
	outl(PCI_ADDR, pci_addr(bus, dev, func, offset));
	uint32_t v = inl(PCI_DATA);
	return (v >> ((offset & 2) * 8)) & 0xFFFF;
}

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
	outl(PCI_ADDR, pci_addr(bus, dev, func, offset));
	return inl(PCI_DATA);
}

uint64_t pci_read64(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset) {
	uint64_t lo = pci_read32(bus, dev, func, offset);
	uint64_t hi = pci_read32(bus, dev, func, offset + 4);
	return lo | (hi << 32);
}

void pci_write8(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint8_t value) {
	outl(PCI_ADDR, pci_addr(bus, dev, func, offset));
	uint32_t v = inl(PCI_DATA);
	uint32_t s = (offset & 3) * 8;

	v &= ~(0xFF << s);
	v |= ((uint32_t)value << s);

	outl(PCI_DATA, v);
}

void pci_write16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint16_t value) {
	outl(PCI_ADDR, pci_addr(bus, dev, func, offset));
	uint32_t v = inl(PCI_DATA);
	uint32_t s = (offset & 2) * 8;

	v &= ~(0xFFFF << s);
	v |= ((uint32_t)value << s);

	outl(PCI_DATA, v);
}

void pci_write32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t value) {
	outl(PCI_ADDR, pci_addr(bus, dev, func, offset));
	outl(PCI_DATA, value);
}

void pci_write64(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint64_t value) {
	pci_write32(bus, dev, func, offset,	 (uint32_t)value);
	pci_write32(bus, dev, func, offset + 4, (uint32_t)(value >> 32));
}

bool pci_device_exists_id(uint16_t vendor, uint16_t device) {
	struct pci_device *d = pci_device_list;

	while (d) {
		if (d->vendor == vendor && d->device == device) {
			return true;
		}

		d = d->next;
	}

	return false;
}

bool pci_device_exists(uint8_t bus, uint8_t dev, uint8_t func) {
	struct pci_device *d = pci_device_list;

	while (d) {
		if (d->bus == bus && d->dev == dev && d->func == func) {
			return true;
		}

		d = d->next;
	}

	return false;
}

void pci_scan(void) {
	for (uint16_t bus = 0; bus < 256; bus++) {
		for (uint8_t dev = 0; dev < 32; dev++) {
			for (uint8_t func = 0; func < 8; func++) {
				uint16_t vendor = pci_read16(bus, dev, func, 0x00);
				if (vendor == PCI_NO_DEV)
					continue;

				pci_register_device(bus, dev, func);
			}
		}
	}
}