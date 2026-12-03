/* src/include/pci.h - the PCI bus (Day 32).
 *
 * Every PCI device has 256 bytes of CONFIGURATION SPACE: who it is
 * (vendor/device id), what it is (class code), and where its registers
 * and memory are (the BARs, base address registers). The BIOS has
 * already assigned the BARs; we just read them.
 *
 * Configuration mechanism #1: write an address to port 0xCF8
 *     bit 31 enable | bus << 16 | device << 11 | function << 8 | offset
 * then read or write the 32-bit value at port 0xCFC. */
#ifndef PAULOS_PCI_H
#define PAULOS_PCI_H

#include <stdint.h>

struct pci_device {
    uint8_t  bus, dev, func;
    uint16_t vendor, device;
    uint8_t  class_code, subclass, prog_if, revision;
    uint8_t  header_type, irq_line;
    uint32_t bar[6];
};

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset);
void     pci_write32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t v);

int  pci_scan(struct pci_device *out, int max);   /* returns how many found */
int  pci_find(uint16_t vendor, uint16_t device, struct pci_device *out);  /* 0 = found */
const char *pci_class_name(uint8_t class_code, uint8_t subclass);
const char *pci_device_name(uint16_t vendor, uint16_t device);   /* or NULL */

#endif
