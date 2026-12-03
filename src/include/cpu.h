/* src/include/cpu.h - reading CPU registers and CPUID from C. */
#ifndef PAULOS_CPU_H
#define PAULOS_CPU_H

#include <stdint.h>

static inline uint16_t read_cs(void)
{
    uint16_t v;
    __asm__ volatile ("mov %%cs, %0" : "=r"(v));
    return v;
}

static inline uint16_t read_ds(void)
{
    uint16_t v;
    __asm__ volatile ("mov %%ds, %0" : "=r"(v));
    return v;
}

static inline uint16_t read_ss(void)
{
    uint16_t v;
    __asm__ volatile ("mov %%ss, %0" : "=r"(v));
    return v;
}

static inline uint32_t read_cr0(void)
{
    uint32_t v;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(v));
    return v;
}

/* CR2 holds the address that caused the last PAGE FAULT (vector 14). */
static inline uint32_t read_cr2(void)
{
    uint32_t v;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(v));
    return v;
}

static inline uint32_t read_eflags(void)
{
    uint32_t v;
    __asm__ volatile ("pushfl\n\tpopl %0" : "=r"(v));
    return v;
}

static inline uint32_t read_esp(void)
{
    uint32_t v;
    __asm__ volatile ("mov %%esp, %0" : "=r"(v));
    return v;
}

static inline void cpuid(uint32_t leaf, uint32_t *a, uint32_t *b,
                         uint32_t *c, uint32_t *d)
{
    __asm__ volatile ("cpuid"
                      : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
                      : "a"(leaf), "c"(0));
}

/* Time-Stamp Counter: a 64-bit count of CPU clock cycles since reset.
 * RDTSC returns it split in EDX:EAX ("=A" means that register pair). */
static inline uint64_t rdtsc(void)
{
    uint64_t v;
    __asm__ volatile ("rdtsc" : "=A"(v));
    return v;
}

int  cpuid_supported(void);
int  cpu_has_tsc(void);
void cpu_print_info(void);
void cpu_vendor(char vendor[13]);     /* "GenuineIntel", "AuthenticAMD"   */
void cpu_brand(char brand[49]);       /* "QEMU Virtual CPU version 2.5+"  */
void     cpu_set_mhz(unsigned mhz);   /* measured at boot (TSC vs PIT)    */
unsigned cpu_mhz(void);

#endif
