; Where the other processors start (kernel/smp/start.c): real mode, at START_AT, to 64 bits in one step.
; The first part is copied there; ds and cs are its start, so its addresses are offsets from ap_start.
section .text
global ap_start
global ap_values
global ap_end

[BITS 16]
ap_start:
    cli
    mov  ax, cs
    mov  ds, ax
    o32 lgdt [ap_gdt - ap_start]
    mov  eax, [ap_values - ap_start + 8]
    mov  cr4, eax                       ; with PAE, as the first processor has it
    mov  eax, [ap_values - ap_start + 4]
    mov  cr3, eax
    mov  ecx, 0xC0000080                ; EFER: long mode, no-execute
    mov  eax, [ap_values - ap_start + 12]
    xor  edx, edx
    wrmsr
    mov  eax, [ap_values - ap_start]
    mov  cr0, eax                       ; protection and paging at once
    jmp  dword 0x08:ap_long

align 4
ap_values:                              ; ap_values_t
    dd 0, 0, 0, 0                       ; cr0, cr3, cr4, efer
ap_gdt:
    dw 0
    dd 0
ap_end:

[BITS 64]
extern ap_main
ap_long:
    mov  ax, 0x10
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax
    mov  rsp, [abs ap_stack]
    call ap_main                        ; does not return

section .data
global ap_stack
ap_stack: dq 0
