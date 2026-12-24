; AO OS Stage 2 Bootloader
; Boot flag @ 0x7000: 0x00=normal boot, 0x01=reinstall
;
; VGA direct-write layout (0xB800):
;   Each cell = [char][attr], row*80+col)*2
;   row*80 = (row<<6)+(row<<4)  — no imul needed
;
; Colour palette:
;   0x17 = white on blue        (background)
;   0x07 = dark white on black  (dim)
;   0x1F = bright white on blue (normal item)
;   0x70 = black on light grey  (normal item alt)
;   0x1E = yellow on blue       (selected row)
;   0x3F = bright white on cyan (selected row alt)
;   0x4F = white on red         (warning/error)
;   0x4E = yellow on red        (warning title)
;   0x2F = bright white on green (Yes selected)
;   0x1A = bright green on blue (Yes normal)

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

    ; ── Draw UI, start menu loop ──────────────────────────────────────
    call ui_draw_main
    mov  byte [sel], 0
    call ui_draw_items

.key_loop:
    xor  ah, ah
    int  0x16              ; AH=scancode

    cmp  ah, 0x48          ; Up
    je   .up
    cmp  ah, 0x50          ; Down
    je   .down
    cmp  ah, 0x1C          ; Enter
    je   .enter
    cmp  ah, 0x02          ; keys 1-5 pick the resolution
    jb   .key_loop
    cmp  ah, 0x06
    ja   .key_loop
    sub  ah, 0x02
    mov  [res_sel], ah
    call ui_draw_screen
    jmp  .key_loop
.up:
    cmp  byte [sel], 0
    je   .key_loop
    dec  byte [sel]
    call ui_draw_items
    jmp  .key_loop
.down:
    cmp  byte [sel], 1
    je   .key_loop
    inc  byte [sel]
    call ui_draw_items
    jmp  .key_loop
.enter:
    cmp  byte [sel], 0
    je   .do_boot
    call ui_draw_confirm
    mov  byte [conf_sel], 1  ; default = No
    call ui_draw_yesno
.ck:
    xor  ah, ah
    int  0x16
    cmp  ah, 0x4B          ; Left
    je   .cl
    cmp  ah, 0x4D          ; Right
    je   .cr
    cmp  ah, 0x1C          ; Enter
    je   .ce
    cmp  ah, 0x01          ; Esc
    je   .cc
    jmp  .ck
.cl:
    cmp  byte [conf_sel], 0
    je   .ck
    dec  byte [conf_sel]
    call ui_draw_yesno
    jmp  .ck
.cr:
    cmp  byte [conf_sel], 1
    je   .ck
    inc  byte [conf_sel]
    call ui_draw_yesno
    jmp  .ck
.ce:
    cmp  byte [conf_sel], 0
    jne  .cc
    mov  byte [boot_flag], 0x01
    jmp  load_kernel
.cc:
    call ui_draw_main
    mov  byte [sel], 1
    call ui_draw_items
    jmp  .key_loop
.do_boot:
    mov  byte [boot_flag], 0x00
    jmp  load_kernel

; ════════════════════════════════════════════════════════════════════
; Primitives
; ════════════════════════════════════════════════════════════════════

%include "stage2/video.asm"
%include "stage2/menu/main.asm"
%include "stage2/menu/items.asm"
%include "stage2/menu/confirm.asm"
%include "stage2/menu/screen.asm"
%include "stage2/load.asm"
%include "stage2/vbe.asm"
%include "stage2/modes.asm"
