; =======================================================================
; FILE: Kernel/isr_vectors.asm
; DESCRIPTION: Low-level 64-bit hardware Assembly Interrupt Service Routines.
;              👑 SYSTEM V AMD64 ABI COMPLIANT & ZERO HARDCODING
; =======================================================================
BITS 64

global sys_call_handler_asm
global switch_to_user_mode
global timer_irq_handler_asm
global keyboard_irq_handler_asm
global mouse_irq_handler_asm
global sb16_irq_handler_asm
global ac97_irq_handler_asm
global spurious_irq_handler_asm
global gpf_handler_asm
global page_fault_handler_asm
global rtl8139_irq_handler_asm

extern syscall_handler
extern keyboard_handler_c
extern mouse_driver_handle_byte
extern local_timer_stub
extern schedule
extern sb16_irq_handler
extern ac97_irq_handler
extern gpf_handler_c
extern page_fault_handler_c
extern rtl8139_irq_handler
extern rtl8139_send_eoi
extern scheduler_neste_cr3

; -----------------------------------------------------------------------
; MAKROER: Lagrer og gjenoppretter alle 15 generelle 64-bits registre
; -----------------------------------------------------------------------
%macro PUSH_ALL_REGS 0
    push rax
    push rcx
    push rdx
    push rbx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
%endmacro

%macro POP_ALL_REGS 0
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    pop rdx
    pop rcx
    pop rax
%endmacro

SECTION .text

; -----------------------------------------------------------------------
; Dynamisk Ring 3 overgang (RDI = user_rip, RSI = user_rsp)
; -----------------------------------------------------------------------
switch_to_user_mode:
    cli
    mov ax, 0x23                ; User Data Segment (RPL 3)
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push qword 0x23             ; SS (User Data)
    push rsi                    ; RSP (Dynamisk brukerstakk fra RDI/RSI)
    push qword 0x202            ; RFLAGS (IF = 1)
    push qword 0x1B             ; CS (User 64-bit Code, RPL 3)
    push rdi                    ; RIP (Dynamisk bruker-inngangspunkt)
    iretq

; =======================================================================
; SYSTEM CALL INT 0x80 PORTAL
; =======================================================================
sys_call_handler_asm:
    push qword 0                ; Dummy error_code
    PUSH_ALL_REGS

    mov rdi, rsp                ; 1. argument til syscall_handler(registers_t*)
    mov rbx, rsp
    and rsp, ~0xF               ; Sikre 16-byte ABI alignment før C-kall
    call syscall_handler
    mov rsp, rbx

    POP_ALL_REGS
    add rsp, 8                  ; Fjern dummy error_code
    iretq

; =======================================================================
; HARDWARE INTERRUPT: PIT SYSTEM CLOCK (IRQ 0 / INT 32)
; =======================================================================
timer_irq_handler_asm:
    push qword 0                ; Dummy error_code
    PUSH_ALL_REGS

    mov rbx, rsp
    and rsp, ~0xF
    call local_timer_stub
    mov rsp, rbx

    mov al, 0x20
    out 0x20, al

    mov rdi, rsp                ; 1. argument til schedule(uint64_t current_rsp)
    mov rbx, rsp
    and rsp, ~0xF
    call schedule
    mov rsp, rax                ; schedule() returnerer ny 64-bit RSP i RAX!

    mov rax, [rel scheduler_neste_cr3]
    test rax, rax
    jz .skip_cr3
    mov rcx, cr3
    cmp rax, rcx
    je .skip_cr3
    mov cr3, rax
.skip_cr3:

    POP_ALL_REGS
    add rsp, 8
    iretq

; =======================================================================
; HARDWARE INTERRUPT: PS/2 KEYBOARD (IRQ 1 / INT 33)
; =======================================================================
keyboard_irq_handler_asm:
    push qword 0
    PUSH_ALL_REGS

    in al, 0x60
    movzx edi, al               ; 1. argument (scancode) i RDI/EDI
    mov rbx, rsp
    and rsp, ~0xF
    call keyboard_handler_c
    mov rsp, rbx

    mov al, 0x20
    out 0x20, al

    POP_ALL_REGS
    add rsp, 8
    iretq

; =======================================================================
; HARDWARE INTERRUPT: PS/2 MOUSE (IRQ 12 / INT 44)
; =======================================================================
mouse_irq_handler_asm:
    push qword 0
    PUSH_ALL_REGS

    in al, 0x60
    movzx edi, al               ; 1. argument (mouse byte) i RDI/EDI
    mov rbx, rsp
    and rsp, ~0xF
    call mouse_driver_handle_byte
    mov rsp, rbx

    mov al, 0x20
    out 0xA0, al
    out 0x20, al

    POP_ALL_REGS
    add rsp, 8
    iretq

; =======================================================================
; HARDWARE INTERRUPT: SOUND BLASTER 16 AUDIO (IRQ 5/7/10)
; =======================================================================
sb16_irq_handler_asm:
    push qword 0
    PUSH_ALL_REGS

    mov rbx, rsp
    and rsp, ~0xF
    call sb16_irq_handler
    mov rsp, rbx

    POP_ALL_REGS
    add rsp, 8
    iretq

; =======================================================================
; HARDWARE INTERRUPT: INTEL AC'97 PCI AUDIO & SHARED PCI IRQ
; =======================================================================
ac97_irq_handler_asm:
rtl8139_irq_handler_asm:
    cli
    push qword 0
    PUSH_ALL_REGS

    mov rbx, rsp
    and rsp, ~0xF
    call rtl8139_irq_handler
    call ac97_irq_handler
    call rtl8139_send_eoi
    mov rsp, rbx

    POP_ALL_REGS
    add rsp, 8
    iretq

; =======================================================================
; HARDWARE INTERRUPT: SPURIOUS / UNUSED IRQ STUB (IRQ 2-15)
; =======================================================================
spurious_irq_handler_asm:
    iretq

; =======================================================================
; HARDWARE EXCEPTION: GENERAL PROTECTION FAULT (INT 13)
; =======================================================================
gpf_handler_asm:
    cli
    ; CPU pusher allerede error_code for INT 13!
    PUSH_ALL_REGS

    mov rdi, rsp                ; registers_t *regs i RDI
    mov rbx, rsp
    and rsp, ~0xF
    call gpf_handler_c
    mov rsp, rbx

    POP_ALL_REGS
    add rsp, 8                  ; Fjern CPU error_code
    iretq

; =======================================================================
; HARDWARE EXCEPTION: ARCHITECTURAL PAGE FAULT (INT 14)
; =======================================================================
page_fault_handler_asm:
    cli
    ; CPU pusher allerede error_code for INT 14!
    PUSH_ALL_REGS

    mov rdi, rsp                ; registers_t *regs i RDI
    mov rbx, rsp
    and rsp, ~0xF
    call page_fault_handler_c
    mov rsp, rbx

    POP_ALL_REGS
    add rsp, 8                  ; Fjern CPU error_code
    iretq
