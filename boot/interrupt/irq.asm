; ─── IRQ Handlers ────────────────────────────────────────────────────────────

; Timer interrupt handler (IRQ0 - mapped to INT 32)
; Saves full CPU context for process scheduling and context switching.
; schedule_tick() may return a different stack pointer (context switch).
extern schedule_tick
global irq0_handler
irq0_handler:
    cld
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

; Mouse interrupt handler (IRQ12 - mapped to INT 44)
extern mouse_irq_handler
global irq12_handler
irq12_handler:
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

    call mouse_irq_handler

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

; PCI/network IRQ handlers (IRQ10/IRQ11 mapped to INT 42/43)
extern net_irq_handler

%macro IRQ_SLAVE_HANDLER 2
global %1
%1:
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
    cld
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
    cld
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

; A process gives up the rest of its turn (int 0x81, kernel only). Same stack layout
; as irq0_handler, but no timer tick and no EOI.
extern schedule_yield
global yield_handler
yield_handler:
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

    mov rdi, rsp
    call schedule_yield
    mov rsp, rax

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
