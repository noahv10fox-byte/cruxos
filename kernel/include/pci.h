#ifndef PCI_H
#define PCI_H

#include <stdint.h>

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint16_t pci_config_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint8_t  pci_config_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
void pci_config_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t value);
void pci_config_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint16_t value);

typedef struct {
    uint8_t bus;
    uint8_t slot;
    uint8_t func;
    uint16_t vendor;
    uint16_t device;
    uint8_t irq_line;
    uint32_t bar[6];
} pci_device_t;

int pci_find_device(uint16_t vendor, uint16_t device, pci_device_t *out);
void pci_enable_bus_master(const pci_device_t *dev);
uint32_t pci_bar_size(const pci_device_t *dev, int bar_index);

#endif
