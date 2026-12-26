; =======================================================================
; FILE: Kernel/Memory/vmm_core.asm
; DESCRIPTION: Low-level 64-bit 4-Level Page Table MMU Gateways for CohaiOS.
;              👑 NO HARDCODING: Flags and addresses passed dynamically via ABI!
; =======================================================================

BITS 64

global init_paging_hardware
global asm_vmm_map_page_til_kart
extern vmm_sikre_sti_for_asm
global asm_current_user_directory

section .data
align 8
asm_current_user_directory:
    dq 0

section .text

; -----------------------------------------------------------------------
; FUNCTION: init_paging_hardware(uint64_t pml4_phys)
; ABI: RDI = pml4_phys
; -----------------------------------------------------------------------
init_paging_hardware:
    mov [rel asm_current_user_directory], rdi
    mov cr3, rdi                        ; Last 64-bits PML4 inn i CR3 (flusher også TLB)
    ret

; -----------------------------------------------------------------------
; FUNCTION: asm_vmm_map_page_til_kart(uint64_t virt, uint64_t phys_with_flags, uint64_t pml4_phys)
; ABI: RDI = virt, RSI = phys_with_flags, RDX = pml4_phys
; -----------------------------------------------------------------------
asm_vmm_map_page_til_kart:
    push rdi
    push rsi
    push rdx
    mov rsi, rdx                        ; 2. arg til C: pml4_phys (1. arg RDI er allerede virt)
    sub rsp, 8
    call vmm_sikre_sti_for_asm
    add rsp, 8
    pop rdx
    pop rsi
    pop rdi

    ; Maske for 52-bit fysisk sideadresse (fjerner flagg og NX-bit 63)
    mov r8, 0x000FFFFFFFFFF000

    ; 1. PML4 indeks: (virt >> 39) & 0x1FF
    mov rax, rdi
    shr rax, 39
    and rax, 0x1FF
    mov rcx, [rdx + rax * 8]            ; Hent PML4E
    test rcx, 1                         ; Sjekk Present-bit
    jz .exit_map
    and rcx, r8                         ; RCX = fysisk base til PDPT

    ; 2. PDPT indeks: (virt >> 30) & 0x1FF
    mov rax, rdi
    shr rax, 30
    and rax, 0x1FF
    mov rcx, [rcx + rax * 8]            ; Hent PDPTE
    test rcx, 1
    jz .exit_map
    and rcx, r8                         ; RCX = fysisk base til PD

    ; 3. PD indeks: (virt >> 21) & 0x1FF
    mov rax, rdi
    shr rax, 21
    and rax, 0x1FF
    mov rcx, [rcx + rax * 8]            ; Hent PDE
    test rcx, 1
    jz .exit_map
    and rcx, r8                         ; RCX = fysisk base til PT

    ; 4. PT indeks: (virt >> 12) & 0x1FF
    mov rax, rdi
    shr rax, 12
    and rax, 0x1FF

    ; Skriv 64-bits oppføring (fysisk ramme + flagg sendt fra C) inn i PT
    mov [rcx + rax * 8], rsi

    ; Tøm TLB for denne spesifikke virtuelle siden
    invlpg [rdi]

.exit_map:
    ret
