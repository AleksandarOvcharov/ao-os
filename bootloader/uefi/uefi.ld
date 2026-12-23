OUTPUT_FORMAT(elf64-x86-64)
ENTRY(efi_main)

SECTIONS
{
    . = 0;
    .header : { *(.header) }
    . = 0x1000;
    .all : { *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) *(.bss .bss.*) *(COMMON) BYTE(0) . = ALIGN(4K); }
    _reloc_rva = .;
    .reloc : { *(.reloc) . = ALIGN(4K); }
    _image_size = .;
    _code_size = _reloc_rva - 0x1000;
    _entry_rva = efi_main;
    /DISCARD/ : { *(.eh_frame) *(.note .note.*) *(.comment) }
}
