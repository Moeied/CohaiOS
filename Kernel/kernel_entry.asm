; =======================================================================
; FILE: Kernel/kernel_entry.asm
; DESCRIPTION: Entry point for the real-mode kernel setup stage (64-bit).
;              Performs BIOS memory scanning, discovers and configures VBE
;              graphics modes, enables the A20 address line, builds dynamic
;              bootstrap page tables in .bss, and switches the processor
;              from 16-bit Real Mode -> 32-bit PM -> 64-bit Long Mode.
; DEPENDENCIES: pm_start (64-bit handler), KERNEL_SIZE_SECTORS,
;               _bss_start, _bss_end
; =======================================================================

BITS 16

global start_real
global vbe_info_block
global bios_total_ram_bytes

extern pm_start
extern KERNEL_SIZE_SECTORS
extern _bss_start
extern _bss_end

; -----------------------------------------------------------------------
; KERNEL HEADER DATA (Leses dynamisk av boot.asm ved oppstart)
; -----------------------------------------------------------------------
kernel_size_header:
    dd KERNEL_SIZE_SECTORS      ; Offset 0: Total størrelse i sektorer
kernel_entry_pointer:
    dd start_real               ; Offset 4: Inngangsadresse til start_real

; -----------------------------------------------------------------------
; FUNCTION: start_real (16-bit Real Mode)
; -----------------------------------------------------------------------
start_real:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x7C00

    ; ===================================================================
    ; 1. BIOS MEMORY DETECTION (INT 15h, E801)
    ; ===================================================================
    mov ax, 0xE801
    int 0x15
    jc .fallback_mem_detect
    cmp ah, 0x86
    je .fallback_mem_detect

    movzx ecx, ax
    shl ecx, 10                 ; KB mellom 1MB og 16MB -> Bytes

    movzx edx, bx
    shl edx, 16                 ; 64KB blokker over 16MB -> Bytes

    add ecx, edx
    add ecx, 0x100000           ; Legg til første 1MB
    mov [bios_total_ram_bytes], ecx
    mov dword [bios_total_ram_bytes + 4], 0
    jmp .vbe_search_start

.fallback_mem_detect:
    mov dword [bios_total_ram_bytes], 512 * 1024 * 1024
    mov dword [bios_total_ram_bytes + 4], 0

    ; ===================================================================
    ; 2. DYNAMIC VBE MODE DISCOVERY
    ; ===================================================================
.vbe_search_start:
    mov ax, 0x4F00
    mov di, vbe_controller_buffer
    int 0x10
    cmp ax, 0x004F
    jne fallback_text

    mov si, [vbe_controller_buffer + 14]
    mov ax, [vbe_controller_buffer + 16]
    mov fs, ax

.find_mode_loop:
    mov cx, [fs:si]
    cmp cx, 0xFFFF
    je .search_done

    add si, 2
    push si

    mov ax, 0x4F01
    mov di, vbe_mode_buffer
    int 0x10
    pop si
    cmp ax, 0x004F
    jne .find_mode_loop

    mov al, [vbe_mode_buffer]
    and al, 0x80                ; Krever Linear Frame Buffer (bit 7)
    jz .find_mode_loop

    mov al, [vbe_mode_buffer + 25]
    cmp al, 32                  ; Krever 32-bit fargedybde
    jne .find_mode_loop

    mov bx, [vbe_mode_buffer + 18] ; Bredde
    mov dx, [vbe_mode_buffer + 20] ; Høyde

    mov [vbe_info_block.mode], cx
    mov [vbe_info_block.width], bx
    mov [vbe_info_block.height], dx

    mov eax, [vbe_mode_buffer + 40]
    mov [vbe_info_block.addr], eax

    cmp bx, 1024
    je .search_done
    cmp bx, 800
    je .search_done

    jmp .find_mode_loop

.search_done:
    cmp word [vbe_info_block.mode], 0
    je fallback_text

    mov ax, 0x4F02
    mov bx, [vbe_info_block.mode]
    or bx, 0x4000               ; Aktiver Linear Frame Buffer
    int 0x10
    cmp ax, 0x004F
    je enable_a20

fallback_text:
    mov ax, 0x0003
    int 0x10
    mov dword [vbe_info_block.addr], 0

    ; ===================================================================
    ; 2b. ENABLE A20 ADDRESS LINE
    ; ===================================================================
enable_a20:
    call check_a20
    jnz transition_to_pm

    mov ax, 0x2401
    int 0x15
    call check_a20
    jnz transition_to_pm

    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al
    jmp transition_to_pm

check_a20:
    pushf
    push ds
    push es
    push di
    push si

    xor ax, ax
    mov es, ax
    not ax
    mov ds, ax

    mov di, 0x0500
    mov si, 0x0510

    mov al, byte [es:di]
    push ax
    mov al, byte [ds:si]
    push ax

    mov byte [es:di], 0x00
    mov byte [ds:si], 0xFF
    cmp byte [es:di], 0xFF

    pop ax
    mov byte [ds:si], al
    pop ax
    mov byte [es:di], al

    pop si
    pop di
    pop es
    pop ds
    popf
    ret

    ; ===================================================================
    ; 3. TRANSITION TO 32-BIT PROTECTED MODE
    ; ===================================================================
transition_to_pm:
    cli
    lgdt [boot_gdt32_desc]
    mov eax, cr0
    or  eax, 1
    mov cr0, eax
    jmp dword 0x08:protected_mode_entry

BITS 32
protected_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x7C00
    mov ebp, esp

    ; ===================================================================
    ; 4. DYNAMISK NULLSTILLING AV HELE .BSS (inkl. bootstrap-sidetabeller)
    ; ===================================================================
    mov edi, _bss_start
    mov ecx, _bss_end
    sub ecx, edi
    xor eax, eax
    cld
    rep stosb

    ; ===================================================================
    ; 5. BYGG 4-NIVÅS BOOTSTRAP PAGING (Identity map 0 - 4 GiB via .bss)
    ;    Dekker både kjerne, minne og VBE Linear Frame Buffer dynamisk!
    ; ===================================================================
    mov eax, boot_pdpt
    or eax, 0x03                ; Present (1) + Read/Write (2)
    mov [boot_pml4], eax

    ; Koble 4 Page Directories inn i PDPT[0..3] (4 x 1 GiB = 4 GiB)
    mov eax, boot_pd
    or eax, 0x03
    mov [boot_pdpt + 0], eax
    add eax, 4096
    mov [boot_pdpt + 8], eax
    add eax, 4096
    mov [boot_pdpt + 16], eax
    add eax, 4096
    mov [boot_pdpt + 24], eax

    ; Fyll ut alle 2048 oppføringene (2048 * 2 MiB = 4 GiB)
    mov edi, boot_pd
    mov eax, 0x00000083         ; Present (1) + RW (2) + PageSize 2MB (0x80)
    mov ecx, 2048
.map_boot_pages:
    mov [edi], eax
    mov dword [edi + 4], 0
    add eax, 0x00200000         ; Neste 2 MiB fysisk blokk
    add edi, 8
    loop .map_boot_pages

    ; ===================================================================
    ; 6. AKTIVER PAE, LONG MODE (EFER.LME) OG PAGING
    ; ===================================================================
    mov eax, boot_pml4
    mov cr3, eax                ; Last fysisk PML4-adresse inn i CR3

    mov eax, cr4
    or eax, (1 << 5)            ; Sett PAE-bit (bit 5)
    mov cr4, eax

    mov ecx, 0xC0000080         ; EFER MSR
    rdmsr
    or eax, (1 << 8)            ; Sett LME-bit (Long Mode Enable, bit 8)
    wrmsr

    mov eax, cr0
    or eax, (1 << 31)           ; Aktiver Paging (bit 31) -> Kompatibilitetsmodus
    mov cr0, eax

    ; ===================================================================
    ; 7. LAST 64-BITS GDT OG HOPP TIL EKTE 64-BITS LONG MODE
    ; ===================================================================
    lgdt [boot_gdt64_desc]
    jmp 0x08:long_mode_entry

BITS 64
long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov rsp, kernel_stack_top   ; 64-bits stakkpeker i .bss (dekket av _kernel_end)
    mov rbp, rsp

    call pm_start               ; Hopp til 64-bits C-broen i pm_start.asm

.halt:
    hlt
    jmp .halt

; -----------------------------------------------------------------------
; EARLY BOOT DATA STRUCTURES (Ligger trygt under 64KB i .text/.bootdata)
; -----------------------------------------------------------------------
align 8
boot_gdt32:
    dq 0x0000000000000000       ; Null Descriptor
    dq 0x00cf9a000000ffff       ; 32-bit Kernel Code
    dq 0x00cf92000000ffff       ; 32-bit Kernel Data
boot_gdt32_desc:
    dw (3 * 8) - 1
    dd boot_gdt32

align 8
boot_gdt64:
    dq 0x0000000000000000       ; Null Descriptor
    dq 0x00af9a000000ffff       ; 64-bit Kernel Code (L=1, D=0)
    dq 0x00cf92000000ffff       ; 64-bit Kernel Data
boot_gdt64_desc:
    dw (3 * 8) - 1
    dq boot_gdt64               ; 64-bit lineær adresse

section .data
align 4
vbe_info_block:
.width  dw 0
.height dw 0
.addr   dd 0
.mode   dw 0

align 8
bios_total_ram_bytes:
    dq 0

vbe_controller_buffer:
    times 512 db 0
vbe_mode_buffer:
    times 256 db 0

; -----------------------------------------------------------------------
; DYNAMISK BOOTSTRAP PAGING-RESERVASJON I .BSS (4096-byte justert)
; Nullstilles automatisk av _bss_start -> _bss_end før bruk!
; -----------------------------------------------------------------------
section .bss
align 4096
boot_pml4:
    resb 4096
boot_pdpt:
    resb 4096
boot_pd:
    resb 4096 * 4               ; 4 stk Page Directories = 4 GiB

align 16
kernel_stack_bottom:
    resb 65536                  ; 64 KiB kjerne-stakk i .bss (automatisk inkludert i _kernel_end)
kernel_stack_top:
