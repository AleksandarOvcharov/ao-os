; Graphics mode: the BIOS font, then a 32-bit linear-framebuffer VBE mode.
%define VBE_INFO       0x9000          ; scratch, the kernel is already read
%define VBE_MODE       0x9200
%define BOOT_FONT_SEG  0x7000          ; 0x70000

vbe_setup:
    push es
    pusha
    mov  byte [BOOT_VIDEO + 11], 0

    ; The BIOS 8x16 font, copied below the kernel's reach.
    mov  ax, 0x1130
    mov  bh, 0x06
    int  0x10                          ; ES:BP -> 256 glyphs of 16 bytes
    push ds
    push es
    pop  ds
    mov  si, bp
    mov  ax, BOOT_FONT_SEG
    mov  es, ax
    xor  di, di
    mov  cx, 2048
    cld
    rep  movsw
    pop  ds

    xor  ax, ax
    mov  es, ax
    mov  di, VBE_INFO
    mov  ax, 0x4F00
    int  0x10
    cmp  ax, 0x004F
    jne  .done

    movzx si, byte [res_sel]           ; the wanted one first, then the smaller ones
    shl  si, 2
    add  si, vbe_targets
.target:
    mov  dx, [si]                      ; wanted width
    test dx, dx
    jz   .done
    mov  bp, [si+2]                    ; wanted height
    mov  bx, [VBE_INFO + 14]           ; offset of the list of modes
.mode:
    push ds
    mov  ds, [VBE_INFO + 16]
    mov  cx, [bx]
    pop  ds
    cmp  cx, 0xFFFF
    je   .next
    add  bx, 2
    mov  ax, 0x4F01
    mov  di, VBE_MODE
    pusha
    int  0x10
    mov  [vbe_ax], ax
    popa
    cmp  word [vbe_ax], 0x004F
    jne  .mode
    mov  ax, [VBE_MODE]                ; attributes: supported, graphics, linear
    and  ax, 0x0091
    cmp  ax, 0x0091
    jne  .mode
    cmp  byte [VBE_MODE + 0x19], 32
    jne  .mode
    cmp  [VBE_MODE + 0x12], dx
    jne  .mode
    cmp  [VBE_MODE + 0x14], bp
    jne  .mode

    mov  ax, 0x4F02
    mov  bx, cx
    or   bx, 0x4000                    ; linear framebuffer
    int  0x10
    cmp  ax, 0x004F
    jne  .done
    mov  eax, [VBE_MODE + 0x28]
    mov  [BOOT_VIDEO], eax
    mov  ax, [VBE_MODE + 0x10]
    mov  [BOOT_VIDEO + 4], ax
    mov  [BOOT_VIDEO + 6], dx
    mov  [BOOT_VIDEO + 8], bp
    mov  byte [BOOT_VIDEO + 10], 32
    mov  byte [BOOT_VIDEO + 11], 1
    jmp  .done
.next:
    add  si, 4
    jmp  .target
.done:
    popa
    pop  es
    ret

vbe_ax:      dw 0
vbe_targets: dw 1920, 1080, 1280, 1024, 1024, 768, 800, 600, 640, 480, 0
res_sel:     db 2                      ; index into vbe_targets (1024x768); keys 1-5 in the menu
res_names:   db "1920x1080", 0, "1280x1024", 0, " 1024x768", 0, " 800x600 ", 0, " 640x480 ", 0
