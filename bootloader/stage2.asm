; AO OS Stage 2 Bootloader
; Finds out about the memory, reads the kernel, sets the graphics mode and starts it. The boot menu comes later:
; the kernel shows it (kernel/window/bootmenu.c), with the mouse and USB keyboards.
;
; VGA direct-write layout (0xB800):
;   Each cell = [char][attr], row*80+col)*2
;   row*80 = (row<<6)+(row<<4)  - no imul needed

%define VGA_SEG  0xB800

; What the kernel is told about the screen (include/bootinfo.h reads it):
;   0x7010 dd framebuffer address, +4 dw bytes per line, +6 dw width,
;   +8 dw height, +10 db bits per pixel, +11 db 1 = graphics mode, 0 = text
;   0x70000: the BIOS 8x16 font (4 KB), valid when the byte at +11 is 1
%define BOOT_VIDEO 0x7010

; ── Macro: compute VGA offset DI = (row*80 + col)*2 ─────────────────
; row in BH, col in BL. Uses AX as scratch, trashes nothing else.
%macro VGA_OFFSET 0
    push ax
    xor  ax, ax
    mov  al, bh          ; ax = row
    mov  di, ax
    shl  di, 6           ; di = row*64
    shl  ax, 4           ; ax = row*16
    add  di, ax          ; di = row*80
    xor  ah, ah
    mov  al, bl
    add  di, ax          ; di = row*80+col
    shl  di, 1           ; *2 = byte offset
    pop  ax
%endmacro

[BITS 16]
[ORG 0x7E00]

    jmp  short stage2_main
    db   "AOSC"                        ; the boot menu writes the next byte (kernel/window/bootmenu.c)
res_sel: db 2                          ; index into vbe_targets: 1024x768

stage2_main:
    cli
    xor  ax, ax
    mov  ds, ax
    mov  es, ax
    mov  ss, ax
    mov  sp, 0x7C00
    sti
    mov  [boot_drive], dl

    ; ── A20 ──────────────────────────────────────────────────────────
    mov  ax, 0x2401
    int  0x15

    ; ── Unreal mode: FS = 4 GB flat ──────────────────────────────────
    cli
    lgdt [gdt_ptr]
    mov  eax, cr0
    or   al, 1
    mov  cr0, eax
    mov  ax, 0x10
    mov  fs, ax
    and  al, 0xFE
    mov  cr0, eax
    sti

    ; ── E820 Memory Map Detection ──────────────────────────────────────
    ; Store at 0x6000 (free low memory, below boot sector at 0x7C00):
    ;   [uint16_t count] [entries × 24 bytes each]
    ; Entry format: base(8) + length(8) + type(4) + acpi_ext(4)
    xor  bp, bp              ; entry counter
    mov  di, 0x6004          ; first entry starts after count word
    xor  ebx, ebx            ; continuation = 0 = start
.e820_loop:
    mov  eax, 0xE820
    mov  ecx, 24             ; request 24 bytes per entry
    mov  edx, 0x534D4150     ; 'SMAP' magic
    int  0x15
    jc   .e820_done          ; CF = error or not supported
    cmp  eax, 0x534D4150     ; verify 'SMAP' returned
    jne  .e820_done
    ; Skip zero-length entries
    cmp  dword [di+8], 0
    jne  .e820_valid
    cmp  dword [di+12], 0
    je   .e820_skip
.e820_valid:
    inc  bp
    add  di, 24
.e820_skip:
    test ebx, ebx            ; ebx=0 means last entry
    jnz  .e820_loop
.e820_done:
    mov  [0x6000], bp        ; store entry count

    ; ── VGA mode 3, hide cursor ───────────────────────────────────────
    mov  ax, 0x0003
    int  0x10
    mov  ah, 0x01
    mov  cx, 0x2000        ; hide cursor (start > end)
    int  0x10

    ; ── A key from 1 to 5 picks the resolution for this start: for a screen that cannot show the one of the menu ──
.key:
    mov  ah, 0x01
    int  0x16
    jz   load_kernel
    xor  ah, ah
    int  0x16              ; AH=scancode
    sub  ah, 0x02
    cmp  ah, 4
    ja   .key
    mov  [res_sel], ah
    jmp  .key

; ════════════════════════════════════════════════════════════════════
; Primitives
; ════════════════════════════════════════════════════════════════════

%include "stage2/video.asm"
%include "stage2/load.asm"
%include "stage2/vbe.asm"
%include "stage2/modes.asm"
