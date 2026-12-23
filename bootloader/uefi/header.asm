; The PE32+ header that UEFI firmware wants around a program. The loader is linked to a flat file with
; this in front; all its addresses are relative, so there is nothing to relocate.
[BITS 64]

extern efi_main
extern _image_size
extern _entry_rva
extern _reloc_rva
extern _code_size

section .header
header:
    dw 0x5A4D                       ; "MZ"
    times 0x3C - ($ - header) db 0
    dd 0x40
    dd 0x00004550                   ; "PE"
    dw 0x8664, 2                    ; x86-64, two sections
    dd 0, 0, 0
    dw optional_end - optional
    dw 0x020E                       ; executable, no line numbers, no symbols, large addresses
optional:
    dw 0x020B                       ; PE32+
    dw 0
    dd _code_size, 0, 0
    dd _entry_rva
    dd 0x1000
    dq 0                            ; image base
    dd 0x1000, 0x1000               ; the file is laid out as the memory is
    dw 0, 0, 0, 0, 0, 0
    dd 0
    dd _image_size
    dd 0x1000                       ; size of the headers
    dd 0
    dw 10, 0                        ; an EFI application
    dq 0, 0, 0, 0
    dd 0, 6
    dq 0, 0, 0, 0, 0
    dd _reloc_rva, 8                ; the relocation table: one empty block
optional_end:
    db ".text", 0, 0, 0
    dd _code_size, 0x1000, _code_size, 0x1000
    dd 0, 0, 0
    dd 0xE0000020                   ; code, readable, writable, executable
    db ".reloc", 0, 0
    dd 0x1000, _reloc_rva, 0x1000, _reloc_rva
    dd 0, 0, 0
    dd 0x42000040

section .reloc
    dd 0, 8
