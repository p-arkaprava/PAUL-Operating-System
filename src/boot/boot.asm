; =====================================================================
;  src/boot/boot.asm  -  Paul OS entry point
;  GRUB loads us in 32-bit protected mode (Multiboot 1).
;
;  This is the Week 1 file, only moved to src/boot/ on Day 8.
;  Day 12 changes it (EBP = 0, exported stack symbols).
; =====================================================================

; ---- Multiboot (version 1) header constants -------------------------
MBALIGN   equ 1 << 0              ; bit 0: load modules on 4 KiB boundaries
MEMINFO   equ 1 << 1              ; bit 1: please give us a memory map
MBFLAGS   equ MBALIGN | MEMINFO   ; = 0x00000003
MAGIC     equ 0x1BADB002          ; the number GRUB searches for
CHECKSUM  equ -(MAGIC + MBFLAGS)  ; MAGIC + FLAGS + CHECKSUM must be 0

section .multiboot
align 4
    dd MAGIC
    dd MBFLAGS
    dd CHECKSUM

; ---- Stack: 16 KiB of uninitialised memory --------------------------
section .bss
align 16
stack_bottom:
    resb 16384
stack_top:

; ---- Code -----------------------------------------------------------
section .text
global _start
extern kernel_main

_start:
    mov  esp, stack_top           ; 1. our own stack

    ; 2. kernel_main(magic, mbi) - cdecl, args pushed right-to-left.
    ;    8 bytes padding + 2 pushes keep ESP 16-byte aligned at the call.
    sub  esp, 8
    push ebx                      ; arg 2: physical address of Multiboot info
    push eax                      ; arg 1: magic 0x2BADB002
    call kernel_main

    ; 3. kernel_main should never return. If it does, stop the CPU.
    cli
.hang:
    hlt
    jmp  .hang
