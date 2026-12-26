; Interrupt handling for AO OS (64-bit long mode)
; Includes: CPU exception handlers (ISR 0-21), IRQ handlers, syscall, GDT
[BITS 64]
section .text

global idt_load
global gdt_load

; First on every way in: a program chooses its own flags. DF would turn copies around, AC would open its memory
; to the kernel (SMAP). iretq gives them back.
extern cpu_smap
%macro KERNEL_FLAGS 0
    cld
    cmp byte [rel cpu_smap], 0
    je  %%done                          ; the processor may not know clac
    clac
%%done:
%endmacro

%include "interrupt/exceptions.asm"
%include "interrupt/irq.asm"
%include "interrupt/device.asm"
%include "interrupt/syscall.asm"

; ─── IDT / GDT load functions ───────────────────────────────────────────────

idt_load:
    lidt [rdi]
    ret

; Load a new GDT and reload segment registers
; rdi = pointer to GDT descriptor (limit + base)
gdt_load:
    lgdt [rdi]
    ; Reload CS via a far return
    push 0x08               ; kernel code segment selector
    lea rax, [rel .reload_cs]
    push rax
    retfq
.reload_cs:
    ; Reload data segment registers
    mov ax, 0x10            ; kernel data segment selector
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    ret

; ─── ISR stub table (for C code to reference) ───────────────────────────────

section .data
global isr_stub_table
isr_stub_table:
    dq isr0
    dq isr1
    dq isr2
    dq isr3
    dq isr4
    dq isr5
    dq isr6
    dq isr7
    dq isr8
    dq isr9
    dq isr10
    dq isr11
    dq isr12
    dq isr13
    dq isr14
    dq isr15
    dq isr16
    dq isr17
    dq isr18
    dq isr19
    dq isr20
    dq isr21
