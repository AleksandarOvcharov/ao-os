; Text-mode output routines.
; vga_putc: AL=char AH=attr BH=row BL=col
vga_putc:
    push es
    push di
    push bx
    push ax
    mov  di, VGA_SEG
    mov  es, di
    VGA_OFFSET               ; DI = byte offset
    pop  ax
    mov  [es:di], al         ; char
    mov  [es:di+1], ah       ; attr
    pop  bx
    pop  di
    pop  es
    ret

; vga_puts: SI=str AH=attr BH=row BL=col  (BL advances per char)
vga_puts:
    push si
    push ax
    push bx
.lp:
    lodsb
    test al, al
    jz   .done
    call vga_putc
    inc  bl
    jmp  .lp
.done:
    pop  bx
    pop  ax
    pop  si
    ret
