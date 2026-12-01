/* src/arch/i386/gdt.c - build and load Paul OS's own GDT.
 *
 * Why do we need one? GRUB left the CPU in protected mode with SOME GDT,
 * but the Multiboot spec says its location is undefined: it may sit in
 * memory we later overwrite. The first time we reload a segment register
 * (or take an interrupt) the CPU would read garbage. So every kernel
 * installs its own GDT early.
 *
 * Paul OS uses the FLAT model: every segment has base 0 and covers all
 * 4 GiB. Segmentation becomes a no-op for addressing; what remains useful
 * is the PRIVILEGE level (DPL) of each segment. Paging (Week 4) will do
 * the real memory protection.
 */
#include "gdt.h"
#include "console.h"

/* ---- access byte ----------------------------------------------------- */
#define ACC_PRESENT   0x80   /* P:   segment is valid                     */
#define ACC_RING0     0x00   /* DPL: 00 = kernel                          */
#define ACC_RING3     0x60   /* DPL: 11 = user                            */
#define ACC_CODEDATA  0x10   /* S:   1 = code/data, 0 = system (TSS...)   */
#define ACC_EXEC      0x08   /* E:   1 = code segment                     */
#define ACC_RW        0x02   /* code: readable / data: writable           */
                             /* bit 0 = Accessed: left 0, the CPU sets it */

/* ---- flags nibble ---------------------------------------------------- */
#define FLG_4K        0x8    /* G:   limit counts 4 KiB pages, not bytes  */
#define FLG_32BIT     0x4    /* D/B: 32-bit code / 32-bit stack           */

#define KCODE (ACC_PRESENT | ACC_RING0 | ACC_CODEDATA | ACC_EXEC | ACC_RW) /* 0x9A */
#define KDATA (ACC_PRESENT | ACC_RING0 | ACC_CODEDATA | ACC_RW)            /* 0x92 */
#define UCODE (ACC_PRESENT | ACC_RING3 | ACC_CODEDATA | ACC_EXEC | ACC_RW) /* 0xFA */
#define UDATA (ACC_PRESENT | ACC_RING3 | ACC_CODEDATA | ACC_RW)            /* 0xF2 */

static struct gdt_entry gdt[GDT_ENTRIES];
static struct gdt_ptr   gdtr;

/* In gdt_flush.asm: LGDT, then reload every segment register. */
extern void gdt_flush(const struct gdt_ptr *ptr);

static void gdt_set(int i, uint32_t base, uint32_t limit,
                    uint8_t access, uint8_t flags)
{
    gdt[i].limit_low   = (uint16_t)(limit & 0xFFFF);
    gdt[i].base_low    = (uint16_t)(base & 0xFFFF);
    gdt[i].base_mid    = (uint8_t)((base >> 16) & 0xFF);
    gdt[i].access      = access;
    gdt[i].flags_limit = (uint8_t)(((limit >> 16) & 0x0F) | (flags << 4));
    gdt[i].base_high   = (uint8_t)((base >> 24) & 0xFF);
}

void gdt_init(void)
{
    /* limit 0xFFFFF with G=1 means (0xFFFFF + 1) * 4 KiB = 4 GiB */
    gdt_set(0, 0, 0,       0,     0);                  /* null descriptor  */
    gdt_set(1, 0, 0xFFFFF, KCODE, FLG_4K | FLG_32BIT); /* 0x08 kernel code */
    gdt_set(2, 0, 0xFFFFF, KDATA, FLG_4K | FLG_32BIT); /* 0x10 kernel data */
    gdt_set(3, 0, 0xFFFFF, UCODE, FLG_4K | FLG_32BIT); /* 0x18 user code   */
    gdt_set(4, 0, 0xFFFFF, UDATA, FLG_4K | FLG_32BIT); /* 0x20 user data   */

    gdtr.limit = sizeof(gdt) - 1;
    gdtr.base  = (uint32_t)(uintptr_t)&gdt[0];

    gdt_flush(&gdtr);
}

/* Decode the live table back into human-readable form. */
void gdt_dump(void)
{
    struct gdt_ptr cur;
    sgdt(&cur);
    kprintf("GDTR: base=0x%08x limit=%u (%u entries)\n",
            (unsigned)cur.base, cur.limit, (cur.limit + 1u) / 8u);
    kprintf(" idx sel   base        limit       access    flags DPL type\n");

    const struct gdt_entry *t = (const struct gdt_entry *)(uintptr_t)cur.base;
    for (unsigned i = 0; i < (cur.limit + 1u) / 8u; i++) {
        const struct gdt_entry *e = &t[i];
        uint32_t base  = e->base_low | (uint32_t)e->base_mid << 16 |
                         (uint32_t)e->base_high << 24;
        uint32_t limit = e->limit_low | (uint32_t)(e->flags_limit & 0x0F) << 16;
        uint8_t  flags = e->flags_limit >> 4;
        if (flags & FLG_4K)
            limit = (limit << 12) | 0xFFF;    /* in bytes */
        const char *type = !(e->access & ACC_PRESENT) ? "null/unused"
                         : (e->access & ACC_EXEC)     ? "code"
                                                      : "data";
        kprintf(" %u   0x%02x  0x%08x  0x%08x  %08b  %04b  %u   %s\n",
                i, i * 8, (unsigned)base, (unsigned)limit, e->access, flags,
                (e->access >> 5) & 3, type);
    }
}
