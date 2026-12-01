; =====================================================================
;  src/arch/i386/gdt_flush.asm
;  void gdt_flush(const struct gdt_ptr *ptr);
;
;  Loading a GDT is two steps:
;   1. LGDT tells the CPU where the table is (it does NOT reload anything)
;   2. every segment register must be reloaded so its hidden "descriptor
;      cache" is filled from the NEW table
;  Data registers can be loaded with MOV. CS cannot (MOV to CS is not an
;  instruction): it changes only through a far jump/call/return.
; =====================================================================
section .text
global gdt_flush

gdt_flush:
    mov  eax, [esp + 4]      ; eax = ptr (first cdecl argument)
    lgdt [eax]               ; GDTR <- {limit, base}

    mov  ax, 0x10            ; kernel data selector (index 2, GDT, ring 0)
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax              ; safe: same flat base, ESP stays valid

    jmp  0x08:.reload_cs     ; FAR jump: CS <- 0x08 (kernel code)
.reload_cs:
    ret
