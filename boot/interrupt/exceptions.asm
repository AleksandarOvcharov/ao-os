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
extern kernel_enter

isr_common_stub:
    KERNEL_FLAGS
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

    call kernel_enter

    ; Pass pointer to this register frame as argument to C handler
    mov rdi, rsp
    call exception_handler      ; returns only when a program's page has got its memory

    add  rsp, 8                 ; cr2
    test byte [rsp + 18 * 8], 3 ; cs: it may have been the kernel that touched the page
    jz   .stay
    call kernel_leave
.stay:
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
    add  rsp, 16                ; interrupt number and error code
    iretq
