; Reading the kernel from disk.
; ════════════════════════════════════════════════════════════════════
; Kernel loader
; ════════════════════════════════════════════════════════════════════
load_kernel:
    ; loading screen
    push es
    push di
    mov  ax, VGA_SEG
    mov  es, ax
    xor  di, di
    mov  cx, 80*25
    mov  ax, 0x1720
    rep  stosw
    pop  di
    pop  es
    mov  ah, 0x1F
    mov  bh, 12
    mov  bl, 31
    mov  si, msg_loading
    call vga_puts

    mov  eax, [0x7C00 + 28]                ; where the volume starts (stage1.asm)
    add  eax, KERNEL_LBA
    mov  [lba_cur], eax
    mov  dword [dest],      0x100000
    mov  word  [remaining], KERNEL_SECS

.batch:
    cmp  word [remaining], 0
    je   .done_read
    mov  ax, [remaining]
    cmp  ax, 32
    jbe  .got_batch
    mov  ax, 32
.got_batch:
    mov  [batch], ax

    ; Extended (LBA) read: the disk geometry, which differs between BIOSes
    ; and disk sizes, plays no part.
    mov  ax, [batch]
    mov  [dap_count], ax
    mov  eax, [lba_cur]
    mov  [dap_lba], eax
    mov  si, dap
    mov  ah, 0x42
    mov  dl, [boot_drive]
    int  0x13
    jc   .disk_err

    movzx ecx, word [batch]
    shl   ecx, 9
    mov   esi, 0x9000
    mov   edi, [dest]
.copy:
    mov   al, [esi]
    a32   mov [fs:edi], al
    inc   esi
    inc   edi
    dec   ecx
    jnz   .copy

    movzx eax, word [batch]
    add   [lba_cur], eax
    shl   eax, 9
    add   [dest], eax
    mov   ax, [batch]
    sub   [remaining], ax
    jmp   .batch

.done_read:
    movzx eax, byte [boot_flag]
    a32   mov [fs:0x7000], al
    xor   eax, eax                     ; BOOT_ACPI: the kernel looks for the tables itself
    a32   mov [fs:0x7020], eax
    a32   mov [fs:0x7024], eax

    call vbe_setup               ; graphics mode if the BIOS has one

    ; ── Enter 32-bit protected mode first ───────────────────────────
    cli
    lgdt [gdt_ptr]
    mov  eax, cr0
    or   al, 1
    mov  cr0, eax
    jmp  0x08:pmode32

.disk_err:
    mov  ah, 0x4F
    mov  bh, 14
    mov  bl, 29
    mov  si, msg_disk_err
    call vga_puts
.halt:
    cli
    hlt
    jmp  .halt

; ════════════════════════════════════════════════════════════════════
; Data
; ════════════════════════════════════════════════════════════════════
boot_drive:  db 0
boot_flag:   db 0
sel:         db 0
conf_sel:    db 1
lba_cur:     dd KERNEL_LBA
dest:        dd 0x100000
remaining:   dw KERNEL_SECS
batch:       dw 0

align 4
dap:                        ; disk address packet for INT 13h AH=42h
             db 16, 0
dap_count:   dw 0
             dw 0, 0x0900   ; buffer 0900:0000 = 0x9000
dap_lba:     dq 0

; The Makefile passes the size of the kernel it is about to put on the disk.
%ifndef KERNEL_SECS
%error "KERNEL_SECS is not defined"
%endif
%ifndef KERNEL_LBA
%error "KERNEL_LBA is not defined"
%endif

str_hdr:      db "AO OS  Bootloader", 0
str_os:       db "AO  OS", 0
str_tag:      db "v2.0.0  -  Nebula", 0
str_prompt:   db "Please select a boot option:", 0
str_opt0:     db "Boot AO OS normally", 0
str_opt1:     db "Reinstall  /  Format disk", 0
str_screen:   db "Screen resolution, keys 1-5:", 0
str_footer:   db "[ Up/Down ] Navigate    [ Enter ] Select", 0
str_warn_hdr: db "! WARNING !", 0
str_warn1:    db "All data on the primary disk will be ERASED.", 0
str_warn2:    db "The filesystem will be completely reformatted.", 0
str_warn3:    db "This action CANNOT be undone.", 0
str_question: db "Are you sure you want to reinstall?", 0
str_yes:      db "  YES - Reinstall  ", 0
str_no:       db "  NO  - Go Back  ", 0
str_cfooter:  db "[ Left/Right ] Navigate    [ Enter ] Confirm    [ Esc ] Cancel", 0
msg_loading:  db "Loading kernel...", 0
msg_disk_err: db "DISK READ ERROR!", 0

; ════════════════════════════════════════════════════════════════════
; GDT — used for initial 32-bit protected mode (unreal mode + PM entry)
; ════════════════════════════════════════════════════════════════════
align 8
