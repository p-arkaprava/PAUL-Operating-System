/* src/drivers/pci.c - enumerate the PCI bus (Day 32). See pci.h. */
#include "io.h"
#include "pci.h"

#define PCI_ADDRESS 0xCF8
#define PCI_DATA    0xCFC

static uint32_t address(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset)
{
    return 0x80000000u | (uint32_t)bus << 16 | (uint32_t)(dev & 31) << 11 |
           (uint32_t)(func & 7) << 8 | (offset & 0xFC);
}

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset)
{
    outl(PCI_ADDRESS, address(bus, dev, func, offset));
    return inl(PCI_DATA);
}

void pci_write32(uint8_t bus, uint8_t dev, uint8_t func, uint8_t offset, uint32_t v)
{
    outl(PCI_ADDRESS, address(bus, dev, func, offset));
    outl(PCI_DATA, v);
}

static void read_device(uint8_t bus, uint8_t dev, uint8_t func, struct pci_device *d)
{
    uint32_t id = pci_read32(bus, dev, func, 0x00);
    uint32_t cls = pci_read32(bus, dev, func, 0x08);
    uint32_t hdr = pci_read32(bus, dev, func, 0x0C);
    d->bus = bus;
    d->dev = dev;
    d->func = func;
    d->vendor = (uint16_t)(id & 0xFFFF);
    d->device = (uint16_t)(id >> 16);
    d->revision = (uint8_t)cls;
    d->prog_if = (uint8_t)(cls >> 8);
    d->subclass = (uint8_t)(cls >> 16);
    d->class_code = (uint8_t)(cls >> 24);
    d->header_type = (uint8_t)(hdr >> 16);
    d->irq_line = (uint8_t)pci_read32(bus, dev, func, 0x3C);
    for (int i = 0; i < 6; i++)          /* only type-0 headers have 6 BARs */
        d->bar[i] = (d->header_type & 0x7F) == 0
                    ? pci_read32(bus, dev, func, (uint8_t)(0x10 + 4 * i)) : 0;
}

/* Brute force: every bus, every slot. A vendor id of 0xFFFF means "no
 * device here" (the bus floats high). Function 0's header type bit 7 says
 * whether functions 1-7 exist too (a multi-function chip, like the PIIX3
 * southbridge: ISA bridge + IDE + USB + power management in one). */
int pci_scan(struct pci_device *out, int max)
{
    int n = 0;
    for (unsigned bus = 0; bus < 256; bus++)
        for (unsigned dev = 0; dev < 32; dev++) {
            if ((pci_read32((uint8_t)bus, (uint8_t)dev, 0, 0) & 0xFFFF) == 0xFFFF)
                continue;
            uint8_t hdr = (uint8_t)(pci_read32((uint8_t)bus, (uint8_t)dev, 0, 0x0C) >> 16);
            unsigned funcs = (hdr & 0x80) ? 8 : 1;
            for (unsigned f = 0; f < funcs; f++) {
                if ((pci_read32((uint8_t)bus, (uint8_t)dev, (uint8_t)f, 0) & 0xFFFF) == 0xFFFF)
                    continue;
                if (n < max)
                    read_device((uint8_t)bus, (uint8_t)dev, (uint8_t)f, &out[n]);
                n++;
            }
        }
    return n;
}

int pci_find(uint16_t vendor, uint16_t device, struct pci_device *out)
{
    struct pci_device all[32];
    int n = pci_scan(all, 32);
    for (int i = 0; i < n && i < 32; i++)
        if (all[i].vendor == vendor && all[i].device == device) {
            *out = all[i];
            return 0;
        }
    return -1;
}

const char *pci_class_name(uint8_t c, uint8_t s)
{
    switch (c) {
    case 0x01: return s == 0x01 ? "IDE controller" : s == 0x06 ? "SATA controller"
                    : "storage controller";
    case 0x02: return s == 0x00 ? "Ethernet controller" : "network controller";
    case 0x03: return s == 0x00 ? "VGA display controller" : "display controller";
    case 0x04: return "multimedia device";
    case 0x05: return "memory controller";
    case 0x06: return s == 0x00 ? "host bridge" : s == 0x01 ? "ISA bridge"
                    : s == 0x04 ? "PCI-to-PCI bridge" : s == 0x80 ? "bridge (other)"
                    : "bridge";
    case 0x07: return "communication controller";
    case 0x08: return "system peripheral";
    case 0x0C: return s == 0x03 ? "USB controller" : s == 0x05 ? "SMBus controller"
                    : "serial bus controller";
    }
    return "unknown class";
}

const char *pci_device_name(uint16_t v, uint16_t d)
{
    static const struct { uint16_t v, d; const char *name; } known[] = {
        { 0x8086, 0x1237, "Intel 440FX chipset (QEMU's default PC)" },
        { 0x8086, 0x7000, "Intel PIIX3 southbridge (ISA)" },
        { 0x8086, 0x7010, "Intel PIIX3 IDE" },
        { 0x8086, 0x7020, "Intel PIIX3 USB (UHCI)" },
        { 0x8086, 0x7113, "Intel PIIX4 power management (ACPI)" },
        { 0x8086, 0x100E, "Intel 82540EM gigabit Ethernet (e1000)" },
        { 0x8086, 0x29C0, "Intel Q35 chipset" },
        { 0x8086, 0x2918, "Intel ICH9 LPC bridge" },
        { 0x8086, 0x2922, "Intel ICH9 AHCI (SATA)" },
        { 0x1234, 0x1111, "QEMU/Bochs standard VGA (BGA graphics)" },
        { 0x1B36, 0x0100, "QXL paravirtual graphics" },
        { 0x10EC, 0x8139, "Realtek RTL8139 Ethernet" },
        { 0x1AF4, 0x1000, "virtio network" },
        { 0x1AF4, 0x1001, "virtio block device" },
    };
    for (unsigned i = 0; i < sizeof known / sizeof known[0]; i++)
        if (known[i].v == v && known[i].d == d)
            return known[i].name;
    return 0;
}
