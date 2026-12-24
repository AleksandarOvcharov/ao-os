; ui_draw_items: redraw the two selectable rows using [sel]
ui_draw_items:
    push ax
    push bx
    push cx
    push si

    ; ── Item 0 row 8 ─────────────────────────────────────────────────
    cmp  byte [sel], 0
    je   .i0hi
    mov  ah, 0x17            ; normal: white on blue
    jmp  .i0draw
.i0hi:
    mov  ah, 0x70            ; selected: black on light grey
.i0draw:
    mov  al, ' '
    mov  bh, 8
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row
    ; arrow indicator
    cmp  byte [sel], 0
    jne  .i0text
    mov  ah, 0x70
    mov  al, 0x10            ; ► (filled right arrow)
    mov  bh, 8
    mov  bl, 14
    call vga_putc
.i0text:
    mov  ah, 0x70
    cmp  byte [sel], 0
    je   .i0put
    mov  ah, 0x1F
.i0put:
    mov  bh, 8
    mov  bl, 16
    mov  si, str_opt0
    call vga_puts

    ; ── Item 1 row 10 ────────────────────────────────────────────────
    cmp  byte [sel], 1
    je   .i1hi
    mov  ah, 0x17
    jmp  .i1draw
.i1hi:
    mov  ah, 0x70
.i1draw:
    mov  al, ' '
    mov  bh, 10
    mov  bl, 13
    mov  cx, 54
    call vga_fill_row
    cmp  byte [sel], 1
    jne  .i1text
    mov  ah, 0x70
    mov  al, 0x10
    mov  bh, 10
    mov  bl, 14
    call vga_putc
.i1text:
    mov  ah, 0x70
    cmp  byte [sel], 1
    je   .i1put
    mov  ah, 0x1F
.i1put:
    mov  bh, 10
    mov  bl, 16
    mov  si, str_opt1
    call vga_puts

    pop  si
    pop  cx
    pop  bx
    pop  ax
    ret
