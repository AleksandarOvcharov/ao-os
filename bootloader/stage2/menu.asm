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

; ════════════════════════════════════════════════════════════════════
; UI — Confirm reinstall screen
; ════════════════════════════════════════════════════════════════════
ui_draw_confirm:
    push ax
    push bx
    push cx
    push si

    ; Refill screen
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

    ; ── Red warning header row 0 ─────────────────────────────────────
    mov  ah, 0x4F
    mov  al, ' '
    mov  bh, 0
    mov  bl, 0
    mov  cx, 80
    call vga_fill_row
    mov  ah, 0x4E
    mov  bh, 0
    mov  bl, 28
    mov  si, str_warn_hdr
    call vga_puts

    ; ── Warning icon + text rows 4,5,6 ───────────────────────────────
    mov  ah, 0x1E            ; yellow on blue
    mov  bh, 4
    mov  bl, 20
    mov  si, str_warn1
    call vga_puts
    mov  ah, 0x1F
    mov  bh, 5
    mov  bl, 20
    mov  si, str_warn2
    call vga_puts
    mov  ah, 0x1F
    mov  bh, 6
    mov  bl, 20
    mov  si, str_warn3
    call vga_puts

    ; ── Question row 9 ───────────────────────────────────────────────
    mov  ah, 0x1F
    mov  bh, 9
    mov  bl, 22
    mov  si, str_question
    call vga_puts

    ; ── Footer row 24 ────────────────────────────────────────────────
    mov  ah, 0x70
    mov  al, ' '
    mov  bh, 24
    mov  bl, 0
    mov  cx, 80
    call vga_fill_row
    mov  ah, 0x70
    mov  bh, 24
    mov  bl, 8
    mov  si, str_cfooter
    call vga_puts

    pop  si
    pop  cx
    pop  bx
    pop  ax
    ret

; ui_draw_yesno: draw Yes/No buttons at row 12, conf_sel=0→Yes
ui_draw_yesno:
    push ax
    push bx
    push si

    ; clear button row 12
    mov  ah, 0x17
    mov  al, ' '
    mov  bh, 12
    mov  bl, 0
    mov  cx, 80
    call vga_fill_row

    ; Yes button col 24
    cmp  byte [conf_sel], 0
    je   .yhi
    mov  ah, 0x1A            ; green on blue (normal)
    jmp  .ydr
.yhi:
    mov  ah, 0x2F            ; bright white on green (selected)
.ydr:
    mov  bh, 12
    mov  bl, 24
    mov  si, str_yes
    call vga_puts

    ; No button col 40
    cmp  byte [conf_sel], 1
    je   .nhi
    mov  ah, 0x1F            ; normal
    jmp  .ndr
.nhi:
    mov  ah, 0x4F            ; white on red (selected)
.ndr:
    mov  bh, 12
    mov  bl, 42
    mov  si, str_no
    call vga_puts

    pop  si
    pop  bx
    pop  ax
    ret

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
