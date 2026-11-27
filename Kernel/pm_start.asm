BITS 64

global pm_start
extern idt_desc
extern kernel_main
extern bios_total_ram_bytes

SECTION .text

pm_start:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Sikre 16-byte stack alignment før 'call' (påkrevd av x86_64 ABI)
    and rsp, ~0xF

    ; Last 64-bits IDT
    lidt [rel idt_desc]

    ; Send bios_total_ram_bytes som 1. argument i RDI (System V 64-bit ABI)
    mov edi, [rel bios_total_ram_bytes]

    ; Aktiver maskinvare-SSE (OSFXSR + OSXMMEXCPT i CR4, fjern EM i CR0)
    mov rax, cr0
    and ax, 0xFFFB
    or ax, 0x2
    mov cr0, rax
    mov rax, cr4
    or ax, (3 << 9)
    mov cr4, rax

    call kernel_main

hang:
    cli
    hlt
    jmp hang
