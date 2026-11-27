/* =======================================================================
 * FIL: linker.ld (Oppdatert og profesjonelt ELF32-linkerscript)
 * DESCRIPTION: Definerer adresserommet for CohaiOS sin kjerne-binær.
 *              Garanterer ren 4KB-alignment for alle minneseksjoner.
 * ======================================================================= */
ENTRY(start_real)
OUTPUT_FORMAT("elf64-x86-64")

SECTIONS
{
    . = 0x00009000;

    .text : ALIGN(4096)
    {
        Kernel/kernel_entry.o(.text)
        Kernel/kernel_entry.o(.bootdata)
        Kernel/kernel_entry.o(.data)
        *(.text)
    }

    .rodata : ALIGN(4096)
    {
        *(.rodata*)
    }

    .data : ALIGN(4096)
    {
        *(.data)
    }

    .bss : ALIGN(4096)
    {
        _bss_start = .;
        *(.bss)
        *(COMMON)
        . = ALIGN(4096);
        _bss_end = .;
    }

    _kernel_end = .;
}

PROVIDE(KERNEL_SIZE_SECTORS = (_kernel_end - 0x00009000 + 511) / 512);
