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
