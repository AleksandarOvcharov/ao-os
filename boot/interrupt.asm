; Interrupt handling for AO OS (64-bit long mode)
; Includes: CPU exception handlers (ISR 0-21), IRQ handlers, syscall, GDT
[BITS 64]
section .text

global idt_load
global gdt_load

; ─── CPU Exception Handlers (ISR 0-21) ───────────────────────────────────────
; Some exceptions push an error code, some don't.
; We push a dummy 0 for those that don't, so the stack frame is uniform.

; Macro for exceptions WITHOUT error code
%macro ISR_NOERR 1
global isr%1
isr%1:
    push qword 0           ; dummy error code
    push qword %1          ; interrupt number
    jmp isr_common_stub
%endmacro

; Macro for exceptions WITH error code (CPU pushes it automatically)
%macro ISR_ERR 1
global isr%1
isr%1:
    push qword %1          ; interrupt number (error code already on stack)
    jmp isr_common_stub
%endmacro

; ISR 0-21: CPU Exceptions
ISR_NOERR 0     ; Division by Zero
ISR_NOERR 1     ; Debug
ISR_NOERR 2     ; Non-Maskable Interrupt
ISR_NOERR 3     ; Breakpoint
ISR_NOERR 4     ; Overflow
ISR_NOERR 5     ; Bound Range Exceeded
ISR_NOERR 6     ; Invalid Opcode
ISR_NOERR 7     ; Device Not Available
ISR_ERR   8     ; Double Fault
ISR_NOERR 9     ; Coprocessor Segment Overrun (legacy)
ISR_ERR   10    ; Invalid TSS
ISR_ERR   11    ; Segment Not Present
ISR_ERR   12    ; Stack-Segment Fault
ISR_ERR   13    ; General Protection Fault
ISR_ERR   14    ; Page Fault
ISR_NOERR 15    ; Reserved
ISR_NOERR 16    ; x87 Floating-Point Exception
ISR_ERR   17    ; Alignment Check
ISR_NOERR 18    ; Machine Check
ISR_NOERR 19    ; SIMD Floating-Point Exception
ISR_NOERR 20    ; Virtualization Exception
ISR_ERR   21    ; Control Protection Exception

; ─── Common ISR stub ─────────────────────────────────────────────────────────
; Stack at entry: [SS, RSP, RFLAGS, CS, RIP, error_code, int_number]
; We save all general-purpose registers and pass a pointer to the C handler.

extern exception_handler

isr_common_stub:
    ; Save all general-purpose registers
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; Read CR2 (page fault address) - safe to read even for non-page-faults
    mov rax, cr2
    push rax

    ; Pass pointer to this register frame as argument to C handler
    mov rdi, rsp
    call exception_handler

    ; Pop CR2
    add rsp, 8

    ; Restore all general-purpose registers
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; Remove interrupt number and error code from stack
    add rsp, 16

    iretq

; ─── IRQ Handlers ────────────────────────────────────────────────────────────

; Timer interrupt handler (IRQ0 - mapped to INT 32)
; Saves full CPU context for process scheduling and context switching.
; schedule_tick() may return a different stack pointer (context switch).
extern schedule_tick
global irq0_handler
irq0_handler:
    ; Save all general-purpose registers (must match cpu_context_t layout)
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; Call scheduler with current stack pointer
    mov rdi, rsp
    call schedule_tick

    ; Switch to returned stack pointer FIRST (before EOI clobbers AL)
    mov rsp, rax

    ; Send EOI to master PIC
    ; (clobbers AL, but pop rax below restores it from the stack)
    mov al, 0x20
    out 0x20, al

    ; Restore registers (potentially from a different process)
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq

; Keyboard interrupt handler (IRQ1 - mapped to INT 33)
extern keyboard_irq_handler
global irq1_handler
irq1_handler:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11

    call keyboard_irq_handler

    ; Send EOI to master PIC
    mov al, 0x20
    out 0x20, al

    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq

; PCI/network IRQ handlers (IRQ10/IRQ11 mapped to INT 42/43)
extern net_irq_handler

%macro IRQ_SLAVE_HANDLER 2
global %1
%1:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11

    mov rdi, %2
    call net_irq_handler

    mov al, 0x20
    out 0xA0, al
    out 0x20, al

    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq
%endmacro

IRQ_SLAVE_HANDLER irq10_handler, 10
IRQ_SLAVE_HANDLER irq11_handler, 11

;
; Spurious IRQ handlers. The 8259 reports a spurious interrupt on its lowest-
; priority line (IRQ7 master, IRQ15 slave) when a device drops its request
; before the CPU acknowledges it - e.g. the NIC's ISR bit being cleared by the
; polling loop. A spurious IRQ must NOT get a normal EOI; a spurious IRQ15
; still needs an EOI to the master for the cascade line.
global irq7_handler
irq7_handler:
    push rax
    mov al, 0x0B            ; OCW3: read in-service register
    out 0x20, al
    in  al, 0x20
    test al, 0x80
    jz  .spurious7
    mov al, 0x20
    out 0x20, al
.spurious7:
    pop rax
    iretq

global irq15_handler
irq15_handler:
    push rax
    mov al, 0x0B
    out 0xA0, al
    in  al, 0xA0
    test al, 0x80
    jz  .spurious15
    mov al, 0x20
    out 0xA0, al
.spurious15:
    mov al, 0x20            ; cascade EOI to the master in both cases
    out 0x20, al
    pop rax
    iretq

; ─── Syscall handler (int 0x80) ─────────────────────────────────────────────
; rax = syscall number
; rbx = arg1, rcx = arg2, rdx = arg3
; return value in rax
global syscall_handler
extern syscall_dispatch
syscall_handler:
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11

    ; int 0x80 is an interrupt gate (idt.c sets 0x80 with flags 0xEE), so
    ; the CPU clears IF on entry and it stays clear for this whole handler
    ; unless we set it ourselves. Several syscalls (SYS_GETCHAR,
    ; SYS_READLINE) busy-wait in C for a key that can only ever arrive via
    ; the IRQ1 keyboard handler - with IF=0 that IRQ can never fire, so any
    ; syscall that blocks on input (or the timer-driven scheduler, for that
    ; matter) deadlocks the whole system, not just the calling process.
    ; The syscalls that touch scheduler-shared state (SYS_EXIT, SYS_WAITPID,
    ; SYS_SLEEP) already guard their own critical sections internally, so
    ; it's safe to just allow interrupts for the duration of the syscall.
    sti

    ; System V AMD64 ABI: rdi, rsi, rdx, rcx
    mov rdi, rax        ; 1st param: syscall number
    mov rsi, rbx        ; 2nd param: arg1
    mov r8,  rdx        ; save arg3
    mov rdx, rcx        ; 3rd param: arg2
    mov rcx, r8         ; 4th param: arg3

    call syscall_dispatch
    ; rax now holds return value

    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    ; rax is NOT restored — it carries the syscall return value
    iretq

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
