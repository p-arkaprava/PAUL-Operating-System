/* src/arch/i386/cpuid.c - ask the CPU who it is and what it can do. */
#include <stdint.h>
#include "console.h"
#include "cpu.h"
#include "string.h"

/* CPUID exists if software can flip bit 21 (ID) of EFLAGS.
 * Every CPU since the late 486 can; checking is still good practice. */
int cpuid_supported(void)
{
    uint32_t changed;
    __asm__ volatile (
        "pushfl\n\t"                  /* save original EFLAGS            */
        "pushfl\n\t"                  /* copy to modify                  */
        "xorl $0x00200000, (%%esp)\n\t" /* flip ID (bit 21)             */
        "popfl\n\t"                   /* try to load it                  */
        "pushfl\n\t"                  /* read back what the CPU kept     */
        "popl %0\n\t"
        "xorl (%%esp), %0\n\t"        /* which bits differ from original */
        "popfl\n\t"                   /* restore original EFLAGS         */
        : "=r"(changed)
        :
        : "cc");
    return (changed & 0x00200000) != 0;
}

static unsigned measured_mhz;

void     cpu_set_mhz(unsigned mhz) { measured_mhz = mhz; }
unsigned cpu_mhz(void)             { return measured_mhz; }

int cpu_has_tsc(void)
{
    uint32_t a, b, c, d;
    if (!cpuid_supported())
        return 0;
    cpuid(1, &a, &b, &c, &d);
    return (d >> 4) & 1;                 /* leaf 1, EDX bit 4 = TSC */
}

/* Leaf 0: highest standard leaf in EAX, vendor string in EBX,EDX,ECX
 * (yes, in that odd order). */
void cpu_vendor(char vendor[13])
{
    uint32_t a, b, c, d;
    strncpy(vendor, "unknown", 13);
    if (!cpuid_supported())
        return;
    cpuid(0, &a, &b, &c, &d);
    memcpy(vendor + 0, &b, 4);
    memcpy(vendor + 4, &d, 4);
    memcpy(vendor + 8, &c, 4);
    vendor[12] = '\0';
}

/* Extended leaves 0x80000002..4: the 48-byte brand string, leading
 * spaces removed (Intel pads it on the left). */
void cpu_brand(char brand[49])
{
    uint32_t a, b, c, d;
    strncpy(brand, "(unknown)", 49);
    if (!cpuid_supported())
        return;
    cpuid(0x80000000, &a, &b, &c, &d);
    if (a < 0x80000004)
        return;
    uint32_t *w = (uint32_t *)brand;
    for (uint32_t leaf = 0; leaf < 3; leaf++)
        cpuid(0x80000002 + leaf, &w[leaf * 4 + 0], &w[leaf * 4 + 1],
              &w[leaf * 4 + 2], &w[leaf * 4 + 3]);
    brand[48] = '\0';
    size_t skip = 0;
    while (brand[skip] == ' ')
        skip++;
    memmove(brand, brand + skip, 49 - skip);
}

void cpu_print_info(void)
{
    if (!cpuid_supported()) {
        klog(LOG_WARN, "CPUID not supported (very old CPU)");
        return;
    }

    uint32_t a, b, c, d;

    char vendor[13], brand[49];
    cpu_vendor(vendor);
    cpu_brand(brand);
    cpuid(0, &a, &b, &c, &d);
    uint32_t max_leaf = a;

    klog(LOG_INFO, "CPU: %s, \"%s\" (max leaf %u)", vendor, brand, (unsigned)max_leaf);

    if (max_leaf < 1)
        return;

    /* Leaf 1: family/model/stepping in EAX, feature bits in EDX and ECX. */
    cpuid(1, &a, &b, &c, &d);
    unsigned stepping = a & 0xF, model = (a >> 4) & 0xF, family = (a >> 8) & 0xF;
    if (family == 0xF)
        family += (a >> 20) & 0xFF;
    if (family == 0x6 || family >= 0xF)
        model |= ((a >> 16) & 0xF) << 4;

    static const struct { int bit; const char *name; } edx_features[] = {
        { 0, "fpu" }, { 3, "pse" }, { 4, "tsc" }, { 5, "msr" }, { 6, "pae" },
        { 8, "cx8" }, { 9, "apic" }, { 11, "sep" }, { 13, "pge" },
        { 15, "cmov" }, { 16, "pat" }, { 23, "mmx" }, { 24, "fxsr" },
        { 25, "sse" }, { 26, "sse2" },
    };
    kprintf("        family %u model %u stepping %u, features:",
            family, model, stepping);
    for (unsigned i = 0; i < sizeof(edx_features) / sizeof(edx_features[0]); i++)
        if (d & (1u << edx_features[i].bit))
            kprintf(" %s", edx_features[i].name);
    if (c & (1u << 0))
        kprintf(" sse3");
    if (c & (1u << 31))
        kprintf(" hypervisor");   /* set by QEMU/KVM/VirtualBox... */
    kputc('\n');
}
