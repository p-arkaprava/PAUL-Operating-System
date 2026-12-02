; =====================================================================
;  src/lib/setjmp.asm  -  ksetjmp / klongjmp: a "save point" for the CPU
;
;  int  ksetjmp(struct kjmp_buf *jb);         returns 0 when called,
;  void klongjmp(struct kjmp_buf *jb, int v); "returns again" from the
;                                             matching ksetjmp with v
;
;  ksetjmp photographs the registers the C calling convention says must
;  survive a call (EBX ESI EDI EBP), plus ESP, the return address and
;  EFLAGS. klongjmp puts them all back and jumps to that return address:
;  to the C code it looks as if ksetjmp just returned a second time.
;
;  Paul OS uses it to RECOVER from a CPU exception on purpose (self-tests
;  that check "does a divide by zero really reach vector 0?").
;  struct kjmp_buf layout (see setjmp.h): ebx esi edi ebp esp eip eflags
; =====================================================================
section .text
global ksetjmp
global klongjmp

ksetjmp:
    mov  eax, [esp + 4]           ; eax = jb
    mov  [eax + 0],  ebx
    mov  [eax + 4],  esi
    mov  [eax + 8],  edi
    mov  [eax + 12], ebp
    lea  ecx, [esp + 4]           ; ESP as the caller sees it after we RET
    mov  [eax + 16], ecx
    mov  ecx, [esp]               ; our return address
    mov  [eax + 20], ecx
    pushfd                        ; EFLAGS (we want IF back exactly as it was)
    pop  ecx
    mov  [eax + 24], ecx
    xor  eax, eax                 ; first return: 0
    ret

klongjmp:
    mov  edx, [esp + 4]           ; edx = jb
    mov  eax, [esp + 8]           ; eax = value to "return"
    test eax, eax                 ; like C's longjmp: 0 becomes 1, so the
    jnz  .nonzero                 ; caller can always tell the two apart
    inc  eax
.nonzero:
    mov  ebx, [edx + 0]
    mov  esi, [edx + 4]
    mov  edi, [edx + 8]
    mov  ebp, [edx + 12]
    mov  esp, [edx + 16]          ; abandon everything above: e.g. an
                                  ; interrupt frame we never IRET from
    push dword [edx + 24]
    popfd                         ; restore EFLAGS (IF included)
    jmp  [edx + 20]               ; "return" from ksetjmp a second time
