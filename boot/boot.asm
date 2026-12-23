; AO OS Kernel Entry Point
; Entered from the custom bootloader in 64-bit long mode.
; RSP is already set by stage2; we just call kernel_main.

[BITS 64]

section .bss
align 4096
global stack_guard
stack_guard:
    resb 4096           ; not there (process_init): a stack that grows too far stops
global stack_bottom
stack_bottom:
    resb 16384
global stack_top
stack_top:

section .text
global _start
_start:
    ; The flat binary does not contain BSS and RAM keeps its contents across a
    ; reboot, so zero it here (before the stack, which lives in BSS, is used).
    extern _bss_start
    extern _bss_end
    cld
    mov rdi, _bss_start
    mov rcx, _bss_end
    sub rcx, rdi
    xor eax, eax
    rep stosb

    mov rsp, stack_top

    extern kernel_main
    call kernel_main

    cli
.hang:
    hlt
    jmp .hang
