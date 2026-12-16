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

; vga_fill_row: fill row BH from col BL for CX chars with AL=char AH=attr
vga_fill_row:
    push cx
    push bx
.lp:
    call vga_putc
    inc  bl
    loop .lp
    pop  bx
    pop  cx
    ret

; ════════════════════════════════════════════════════════════════════
; UI — Main menu
; Layout (80x25):
;   Row  0   : header bar  (full width, dark blue BG, cyan text)
;   Row  1   : blank
;   Row  2   : OS name large
;   Row  3   : version / tagline
;   Row  4   : blank
;   Row  5   : ┌─ box top ─────────────────────────────────────────┐
;   Row  6   : │  "Please select a boot option:"                   │
;   Row  7   : │ ──────────────────────────────────────────────── │
;   Row  8   : │  item 0                                           │
;   Row  9   : │                                                   │
;   Row 10   : │  item 1                                           │
;   Row 11   : │ ──────────────────────────────────────────────── │
;   Row 12   : └───────────────────────────────────────────────────┘
;   Row 24   : footer hint bar
; ════════════════════════════════════════════════════════════════════
