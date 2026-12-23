OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)

SECTIONS
{
    . = 1M;

    _kernel_start = .;

    .text BLOCK(4K) : ALIGN(4K)
    {
        *(.text .text.*)
        . = ALIGN(4K);
        _text_end = .;
    }

    .rodata BLOCK(4K) : ALIGN(4K)
    {
        *(.rodata .rodata.*)
        . = ALIGN(4K);
        _rodata_end = .;
    }

    .data BLOCK(4K) : ALIGN(4K)
    {
        *(.data .data.*)
        *(.kernel_api)
    }

    _kernel_load_end = .;

    /* User processes map their code and data over the virtual range
     * 0x200000..0x800000 (see process.h). Anything the kernel needs there
     * would be shadowed during a syscall, so BSS (kernel stacks, tables,
     * buffers) lives above it. The PMM reserves everything from 1 MB up to
     * _kernel_end, so no page table or heap block lands in that range either.
     * Needs at least 16 MB of RAM. */
    .bss 0xA00000 (NOLOAD) : ALIGN(4K)
    {
        _bss_start = .;
        *(COMMON)
        *(.bss .bss.*)
        . = ALIGN(8);
        _bss_end = .;
    }

    . = ALIGN(4K);
    _kernel_end = .;

    ASSERT(_kernel_end <= 0x1000000, "the variables do not fit in BOOT_BSS_END (bootlayout.h)")
    ASSERT(_kernel_load_end <= 0x200000, "kernel image reaches the user address window")

    /DISCARD/ : { *(.eh_frame) *(.note .note.*) *(.comment) }
}
