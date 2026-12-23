; AO OS - Global Descriptor Table (64-bit long mode)
; Kernel and user segments, and room for the TSS descriptors.
[BITS 64]

section .data

; ─── GDT entries ─────────────────────────────────────────────────────────────
; 64-bit long mode GDT: most fields are ignored, but the structure must exist.
; Entry 0: Null descriptor (required)
; Entry 1: Kernel code segment (selector 0x08)
; Entry 2: Kernel data segment (selector 0x10)

global gdt_start
global gdt_end
global gdt_descriptor

CPU_MAX equ 16                  ; as in smp.h

align 16
gdt_start:
    ; Entry 0: Null descriptor
    dq 0x0000000000000000

    ; Entry 1: Kernel Code Segment (selector 0x08)
    ; Base=0, Limit=0xFFFFF, Access=0x9A (present, ring 0, code, exec/read)
    ; Flags=0xA (64-bit, 4K granularity)
    dw 0xFFFF       ; Limit low
    dw 0x0000       ; Base low
    db 0x00         ; Base mid
    db 10011010b    ; Access: P=1, DPL=00, S=1, Type=1010 (code, exec/read)
    db 10101111b    ; Flags=1010 (G=1, L=1), Limit high=1111
    db 0x00         ; Base high

    ; Entry 2: Kernel Data Segment (selector 0x10)
    ; Base=0, Limit=0xFFFFF, Access=0x92 (present, ring 0, data, read/write)
    ; Flags=0xC (32-bit compatible, 4K granularity)
    dw 0xFFFF       ; Limit low
    dw 0x0000       ; Base low
    db 0x00         ; Base mid
    db 10010010b    ; Access: P=1, DPL=00, S=1, Type=0010 (data, read/write)
    db 11001111b    ; Flags=1100 (G=1, D/B=1), Limit high=1111
    db 0x00         ; Base high

    ; Not used (selectors 0x18 and 0x20)
    dq 0, 0

    ; Entry 5: User Data Segment (selector 0x28, RPL 3 = 0x2B)
    ; Base=0, Limit=0xFFFFF, Access=0xF2 (present, ring 3, data, read/write)
    ; Flags=0xC (32-bit, 4K granularity)
    dw 0xFFFF       ; Limit low
    dw 0x0000       ; Base low
    db 0x00         ; Base mid
    db 11110010b    ; Access: P=1, DPL=11, S=1, Type=0010 (data, read/write)
    db 11001111b    ; Flags=1100 (G=1, D/B=1), Limit high=1111
    db 0x00         ; Base high

    ; Entry 6: User Code Segment (selector 0x30, RPL 3 = 0x33)
    ; Base=0, Limit=0xFFFFF, Access=0xFA (present, ring 3, code, exec/read)
    ; Flags=0xA (64-bit, 4K granularity)
    dw 0xFFFF       ; Limit low
    dw 0x0000       ; Base low
    db 0x00         ; Base mid
    db 11111010b    ; Access: P=1, DPL=11, S=1, Type=1010 (code, exec/read)
    db 10101111b    ; Flags=1010 (G=1, L=1), Limit high=1111
    db 0x00         ; Base high

    ; From entry 7 (selector 0x38): a TSS descriptor of 16 bytes for each processor, filled in by gdt.c
global gdt_tss_entries
gdt_tss_entries:
    times 2 * CPU_MAX dq 0
gdt_end:

; GDT descriptor (pointer for lgdt)
gdt_descriptor:
    dw gdt_end - gdt_start - 1  ; Limit (size - 1)
    dq gdt_start                 ; Base address
