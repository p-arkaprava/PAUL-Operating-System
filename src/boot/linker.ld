/* src/boot/linker.ld - WHERE each part of Paul OS goes in memory.
 *
 * Week 2 adds two symbols, kernel_start and kernel_end. They take no
 * space: they are just names for addresses. C code can read them with
 *     extern char kernel_start[], kernel_end[];
 * and Week 4's frame allocator will use them to avoid handing out the
 * memory the kernel itself lives in.
 */
ENTRY(_start)

SECTIONS
{
    . = 1M;                       /* load at 1 MiB (physical) */
    kernel_start = .;

    .text BLOCK(4K) : ALIGN(4K)
    {
        *(.multiboot)             /* MUST be first: GRUB scans the first 8 KiB */
        *(.text .text.*)
    }

    .rodata BLOCK(4K) : ALIGN(4K)
    {
        *(.rodata .rodata.*)
        *(.eh_frame)              /* unwind tables GCC emits; keep them inside the image */
    }

    .data BLOCK(4K) : ALIGN(4K)
    {
        *(.data .data.*)
    }

    .bss BLOCK(4K) : ALIGN(4K)
    {
        *(COMMON)
        *(.bss .bss.*)
    }

    . = ALIGN(4K);                /* round up to a whole 4 KiB page, so the  */
    kernel_end = .;               /* first free page starts exactly here     */
}
