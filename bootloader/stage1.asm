; AO OS Stage 1 Bootloader - MBR (512 bytes)
; Loads stage2 from the next sectors to 0x7E00 and jumps there.
; BIOS loads this at 0x7C00.

[BITS 16]
[ORG 0x7C00]

; Leave the standard BPB/EBPB window free.  The installer overlays bytes
; 3..89 with FAT12/16/32 metadata without touching executable code.
; One field of it is read here and in stage2: where on the disk the volume
; starts. On a disk with a GPT this sector is there twice, in the volume and,
; with that field and a partition table, as the disk's own first sector.
%define VOLUME_START 0x7C00 + 28
start:
    jmp short boot_code
    nop
    times 90 - ($ - $$) db 0

boot_code:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    ; Save boot drive number
    mov [boot_drive], dl

    ; Print loading message
    mov si, msg_loading
    call print_str

    ; Load stage2, the sectors after this one, to 0x0000:0x7E00
    mov eax, [VOLUME_START]
    inc eax
    mov [dap_lba], eax
    mov si, dap
    mov ah, 0x42        ; BIOS extended read
    mov dl, [boot_drive]
    int 0x13
    jc  disk_error

    ; Jump to stage2
    jmp 0x0000:0x7E00

disk_error:
    mov si, msg_disk_err
    call print_str
.halt:
    cli
    hlt
    jmp .halt

; Print null-terminated string in SI
print_str:
    push ax
    push bx
    mov ah, 0x0E
    mov bh, 0x00
.loop:
    lodsb
    test al, al
    jz .done
    int 0x10
    jmp .loop
.done:
    pop bx
    pop ax
    ret

boot_drive: db 0

dap:         db 16, 0
             dw STAGE2_SECS, 0x7E00, 0
dap_lba:     dq 0

msg_loading:  db "AO Bootloader Stage1...", 0x0D, 0x0A, 0
msg_disk_err: db "Disk read error!", 0x0D, 0x0A, 0

; Room for a partition table, and the boot signature
times 446 - ($ - $$) db 0
times 510 - ($ - $$) db 0
dw 0xAA55
