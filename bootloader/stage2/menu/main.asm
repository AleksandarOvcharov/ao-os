; The boot menu and confirmation screens.
ui_draw_main:
    push ax
    push bx
    push cx
    push si

    ; ── Fill whole screen dark blue ───────────────────────────────────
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

    ; ── Header row 0: full-width cyan on dark blue ────────────────────
    mov  ah, 0x3F            ; bright white on cyan
    mov  al, ' '
    mov  bh, 0
    mov  bl, 0
    mov  cx, 80
    call vga_fill_row
    ; header text centred
    mov  ah, 0x3E            ; yellow on cyan
    mov  bh, 0
    mov  bl, 31
    mov  si, str_hdr
    call vga_puts

    ; ── OS title row 2 ───────────────────────────────────────────────
    mov  ah, 0x1F
    mov  bh, 2
    mov  bl, 37
    mov  si, str_os
    call vga_puts

    ; ── Tagline row 3 ────────────────────────────────────────────────
    mov  ah, 0x1B            ; cyan on blue
    mov  bh, 3
    mov  bl, 31
    mov  si, str_tag
    call vga_puts

    ; ── Box rows 5..12, cols 12..67 (width 56) ───────────────────────
    ; top ┌─...─┐
    mov  ah, 0x17
    mov  al, 0xDA            ; ┌
    mov  bh, 5
    mov  bl, 12
    call vga_putc
    mov  al, 0xC4            ; ─
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row
    mov  al, 0xBF            ; ┐
    mov  bl, 67
    call vga_putc

    ; sides rows 6..11
    mov  bh, 6
.sides:
    mov  ah, 0x17
    mov  al, 0xB3            ; │
    mov  bl, 12
    call vga_putc
    mov  al, ' '
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row
    mov  al, 0xB3
    mov  bl, 67
    call vga_putc
    inc  bh
    cmp  bh, 12
    jb   .sides

    ; bottom └─...─┘
    mov  ah, 0x17
    mov  al, 0xC0            ; └
    mov  bh, 12
    mov  bl, 12
    call vga_putc
    mov  al, 0xC4
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row
    mov  al, 0xD9            ; ┘
    mov  bl, 67
    call vga_putc

    ; prompt row 6
    mov  ah, 0x1B
    mov  bh, 6
    mov  bl, 14
    mov  si, str_prompt
    call vga_puts

    ; divider row 7
    mov  ah, 0x18
    mov  al, 0xC4
    mov  bh, 7
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row

    ; divider row 11
    mov  ah, 0x18
    mov  al, 0xC4
    mov  bh, 11
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row

    ; ── Footer row 24 ────────────────────────────────────────────────
    mov  ah, 0x70            ; black on light grey
    mov  al, ' '
    mov  bh, 24
    mov  bl, 0
    mov  cx, 80
    call vga_fill_row
    mov  ah, 0x70
    mov  bh, 24
    mov  bl, 20
    mov  si, str_footer
    call vga_puts

    pop  si
    pop  cx
    pop  bx
    pop  ax
    jmp  ui_draw_screen
