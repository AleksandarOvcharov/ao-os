; ─── Syscall handler (int 0x80) ─────────────────────────────────────────────
; rax = syscall number
; rbx = arg1, rcx = arg2, rdx = arg3
; return value in rax
;
; The registers are pushed as a cpu_context_t (same order as irq0_handler), so
; C can read the arguments, set the result and redirect the return (signals).
global syscall_handler
extern syscall_entry
syscall_handler:
    cld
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

    mov rdi, rsp        ; cpu_context_t*
    call syscall_entry  ; returns with interrupts off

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
