; ─── Interrupts of devices ───────────────────────────────────────────────────
; One way in for each vector that a driver may get (VECTOR_DEVICE in smp.h, kernel/drivers/pci/msi.c)

extern schedule_device

%assign n 0
%rep 9                          ; DEVICE_VECTORS, and IRQ 14
device_handler_ %+ n:
    ENTER_KERNEL
    mov rdi, rsp
    mov rsi, n
    call schedule_device
    mov rsp, rax                ; what waited for the device may go on at once
    call schedule_done
    LEAVE_KERNEL
%assign n n + 1
%endrep

section .data
global device_handlers
device_handlers:
%assign n 0
%rep 9
    dq device_handler_ %+ n
%assign n n + 1
%endrep
section .text
