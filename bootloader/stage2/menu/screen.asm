; Row 22: the screen resolution the kernel will get (keys 1-5 change it)
ui_draw_screen:
    push ax
    push bx
    push si
    mov  ah, 0x1B
    mov  bh, 22
    mov  bl, 22
    mov  si, str_screen
    call vga_puts
    movzx ax, byte [res_sel]
    mov  si, ax
    shl  si, 3
    add  si, ax
    add  si, ax                  ; 10 bytes per name
    add  si, res_names
    mov  ah, 0x1F
    mov  bl, 51
    call vga_puts
    pop  si
    pop  bx
    pop  ax
    ret
