; ─── IRQ Handlers ────────────────────────────────────────────────────────────
; Every way into the kernel saves all registers as a cpu_context_t (process.h) and takes the
; kernel's lock (kernel/smp/lock.c). A handler that is given the stack pointer may return another
; one: the process that goes on. The lock is given back only on the way to a program.

extern kernel_enter
extern kernel_leave

%macro ENTER_KERNEL 0
    KERNEL_FLAGS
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
    call kernel_enter
%endmacro

%macro LEAVE_KERNEL 0
    test byte [rsp + 16 * 8], 3         ; cs
    jz   %%stay
    call kernel_leave
%%stay:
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
%endmacro

; name, C function that gets the stack pointer and returns the one to go on with
%macro SWITCHING_HANDLER 2
extern %2
global %1
%1:
    ENTER_KERNEL
    mov rdi, rsp
    call %2
    mov rsp, rax
    LEAVE_KERNEL
%endmacro

; Timer (IRQ0, INT 32): the end of interrupt goes to the PIC after the switch
extern schedule_tick
global irq0_handler
irq0_handler:
    ENTER_KERNEL
    mov rdi, rsp
    call schedule_tick
    mov rsp, rax
    mov al, 0x20
    out 0x20, al
    LEAVE_KERNEL

SWITCHING_HANDLER yield_handler, schedule_yield         ; int 0x81, kernel only: gives up the turn
SWITCHING_HANDLER cpu_tick_handler, schedule_cpu_tick   ; the clock of the other processors
SWITCHING_HANDLER nudge_handler, schedule_nudge         ; from another processor

; From another processor, which has the kernel and waits: only the registers C may change, no lock
extern tlb_flush_interrupt
global flush_handler
flush_handler:
    KERNEL_FLAGS
    push rax
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    call tlb_flush_interrupt
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rax
    iretq

; Keyboard (IRQ1, INT 33)
extern keyboard_irq_handler
global irq1_handler
irq1_handler:
    ENTER_KERNEL
    call keyboard_irq_handler
    mov al, 0x20
    out 0x20, al
    LEAVE_KERNEL

; Behind the second PIC: name, C function, its argument
%macro IRQ_SLAVE_HANDLER 3
extern %2
global %1
%1:
    ENTER_KERNEL
    mov rdi, %3
    call %2
    mov al, 0x20
    out 0xA0, al
    out 0x20, al
    LEAVE_KERNEL
%endmacro

IRQ_SLAVE_HANDLER irq10_handler, net_irq_handler, 10        ; PCI/network, INT 42 and 43
IRQ_SLAVE_HANDLER irq11_handler, net_irq_handler, 11
IRQ_SLAVE_HANDLER irq12_handler, mouse_irq_handler, 0       ; mouse, INT 44

; A false alarm of the processor's own controller wants no answer.
global apic_spurious_handler
apic_spurious_handler:
    iretq

;
; Spurious IRQ handlers. The 8259 reports a spurious interrupt on its lowest-
; priority line (IRQ7 master, IRQ15 slave) when a device drops its request
; before the CPU acknowledges it - e.g. the NIC's ISR bit being cleared by the
; polling loop. A spurious IRQ must NOT get a normal EOI; a spurious IRQ15
; still needs an EOI to the master for the cascade line.
global irq7_handler
irq7_handler:
    KERNEL_FLAGS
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
    KERNEL_FLAGS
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
