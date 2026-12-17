#include "pci.h"
#include "serial.h"
#include <stdint.h>

static inline void outl(uint16_t port, uint32_t value) {
    __asm__ volatile ("outl %0, %1" : : "a"(value), "Nd"(port));
}
static inline uint32_t inl(uint16_t port) {
    uint32_t r;
    __asm__ volatile ("inl %1, %0" : "=a"(r) : "Nd"(port));
    return r;
}

static uint32_t pci_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    return (1u << 31) | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
           ((uint32_t)func << 8) | (offset & 0xFC);
}

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    outl(0xCF8, pci_addr(bus, slot, func, offset));
    return inl(0xCFC);
}

uint16_t pci_config_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t v = pci_config_read32(bus, slot, func, offset & 0xFC);
    return (uint16_t)((v >> ((offset & 2) * 8)) & 0xFFFF);
}

uint8_t pci_config_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t v = pci_config_read32(bus, slot, func, offset & 0xFC);
    return (uint8_t)((v >> ((offset & 3) * 8)) & 0xFF);
}

void pci_config_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t value) {
    outl(0xCF8, pci_addr(bus, slot, func, offset));
    outl(0xCFC, value);
}

void pci_config_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint16_t value) {
    uint32_t v = pci_config_read32(bus, slot, func, offset & 0xFC);
    uint32_t shift = (offset & 2) * 8;
    v &= ~(0xFFFFu << shift);
    v |= ((uint32_t)value << shift);
    pci_config_write32(bus, slot, func, offset & 0xFC, v);
}

int pci_find_device(uint16_t vendor, uint16_t device, pci_device_t *out) {
    for (uint16_t b = 0; b < 256; b++) {
        for (uint8_t s = 0; s < 32; s++) {
            for (uint8_t f = 0; f < 8; f++) {
                uint32_t id = pci_config_read32((uint8_t)b, s, f, 0);
                uint16_t v = (uint16_t)(id & 0xFFFF);
                uint16_t d = (uint16_t)((id >> 16) & 0xFFFF);
                if (v == 0xFFFF) continue;
                if (v == vendor && d == device) {
                    if (out) {
                        out->bus = (uint8_t)b;
                        out->slot = s;
                        out->func = f;
                        out->vendor = v;
                        out->device = d;
                        out->irq_line = pci_config_read8((uint8_t)b, s, f, 0x3C);
                        for (int i = 0; i < 6; i++) {
                            out->bar[i] = pci_config_read32((uint8_t)b, s, f, 0x10 + i * 4);
                        }
                    }
                    return 1;
                }
                if (f == 0) {
                    uint8_t hdr = pci_config_read8((uint8_t)b, s, f, 0x0E);
                    if (!(hdr & 0x80)) break;
                }
            }
        }
    }
    return 0;
}

void pci_enable_bus_master(const pci_device_t *dev) {
    if (!dev) return;
    uint16_t cmd = pci_config_read16(dev->bus, dev->slot, dev->func, 0x04);
    cmd |= (1 << 2);
    cmd |= (1 << 1);
    pci_config_write16(dev->bus, dev->slot, dev->func, 0x04, cmd);
}

uint32_t pci_bar_size(const pci_device_t *dev, int bar_index) {
    if (!dev || bar_index < 0 || bar_index > 5) return 0;
    uint8_t off = (uint8_t)(0x10 + bar_index * 4);
    uint32_t orig = pci_config_read32(dev->bus, dev->slot, dev->func, off);
    pci_config_write32(dev->bus, dev->slot, dev->func, off, 0xFFFFFFFF);
    uint32_t val = pci_config_read32(dev->bus, dev->slot, dev->func, off);
    pci_config_write32(dev->bus, dev->slot, dev->func, off, orig);
    if (val == 0 || val == 0xFFFFFFFF) return 0;
    val &= ~0xFu;
    return ~val + 1;
}
