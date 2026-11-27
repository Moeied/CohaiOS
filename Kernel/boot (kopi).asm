; =======================================================================
; boot.asm – FAT32-partisjonert Master Boot Record (MBR) for COHAI-OS
; =======================================================================
BITS 16
org 0x7C00

; --- Konstantedefinisjoner (Fjerner all hardkoding) ---
BOOT_STACK_TOP      equ 0x7C00  ; Toppen av MBR-stakken
KERNEL_LOAD_SEG     equ 0x0000  ; Segment-base for kjerneinnlasting
KERNEL_LOAD_OFF     equ 0x9000  ; Offset for kjerneinnlasting (Fysisk: 0x9000)
KERNEL_HEADER_SIZE  equ 0x9000  ; Adresse til kjernens header-start
KERNEL_ENTRY_LOOKUP equ 0x9004  ; Adresse til kjernens e_entry-peker

PARTITION_START_LBA equ 1       ; Sektor 2 (Første sektor i Partisjon 1)
PARTITION_1_SECTORS equ 10240   ; 5 MiB tildelt kjerne-partisjonen
PARTITION_2_LBA     equ 10241   ; Brukerland-partisjon start
PARTITION_2_SECTORS equ 120000  ; ~60 MiB tildelt brukerland (FAT32)

start:
    jmp short boot_code
    nop

boot_code:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, BOOT_STACK_TOP

    mov [boot_drive], dl
    call load_kernel

    ; =======================================================================
    ; 👑 100% DYNAMISK INNGANGSHOPP
    ; =======================================================================
    ; Henter den reelle, kalkulerte minneadressen til kjernens oppstartskode
    ; som ble lagt inn i headeren under linkingen.
    mov edx, [KERNEL_ENTRY_LOOKUP]

    ; Utfør det rene register-hoppet direkte til den dynamiske adressen
    jmp edx

; -----------------------------------------------------------------------
; FUNKSJON: load_kernel (Leser kjerne-partisjonen via BIOS int 13h)
; -----------------------------------------------------------------------
load_kernel:
    ; Trinn 1: Les kun 1 sektor for å hente kjerne-størrelsen fra headeren
    mov bx, KERNEL_LOAD_SEG
    mov es, bx
    mov bx, KERNEL_LOAD_OFF

    mov ah, 0x02                ; BIOS-funksjon: Les sektorer
    mov al, 1                   ; Les nøyaktig 1 sektor
    mov ch, 0                   ; Sylinder 0
    mov cl, 2                   ; Sektor 2 (LBA 1)
    mov dh, 0                   ; Hode 0
    mov dl, [boot_drive]
    int 13h
    jc disk_error

    ; Hent antall sektorer dynamisk fra de første 4 bytes i kjerne-headeren
    mov eax, [KERNEL_HEADER_SIZE]
    mov [dynamic_size], al

    ; Trinn 2: Les resten av den totale mengden kjerne-sektorer
    mov bx, KERNEL_LOAD_SEG
    mov es, bx
    mov bx, KERNEL_LOAD_OFF

    mov ah, 0x02
    mov al, [dynamic_size]      ; Dynamisk størrelse levert fra linkeren
    mov ch, 0
    mov cl, 2
    mov dh, 0
    mov dl, [boot_drive]
    int 13h
    jc disk_error

    ret

disk_error:
    cli
.hang:
    hlt
    jmp .hang

; --- Datasegment ---
boot_drive   db 0
dynamic_size db 0

; =========================================================================
; OFFISIELL MBR PARTISJONSTABELL (Plassert nøyaktig på byte-offset 446)
; =========================================================================
times 446-($-$$) db 0

; PARTISJON 1: KJERNEN (Rått kodesegment, maks 5 MiB)
db 0x80                 ; Boot-flagg (0x80 = Aktiv/Bootbar)
db 0x00, 0x01, 0x00     ; CHS Start (Standard x86-verdier for LBA-disker)
db 0x4F                 ; Partisjons-ID (0x4F = Dedikert COHAI-OS Kjerne-ID)
db 0x00, 0x00, 0x00     ; CHS Slutt
dd PARTITION_START_LBA  ; START LBA
dd PARTITION_1_SECTORS  ; ANTALL SEKTORE (5 MiB)

; PARTISJON 2: USERLAND (Persistent lagring via FAT32)
db 0x00                 ; Boot-flagg (0x00 = Ikke-bootbar)
db 0x00, 0x00, 0x00     ; CHS Start
db 0x0C                 ; Partisjons-ID (0x0C = Offisiell Microsoft FAT32 LBA-ID)
db 0x00, 0x00, 0x00     ; CHS Slutt
dd PARTITION_2_LBA      ; START LBA
dd PARTITION_2_SECTORS  ; ANTALL SEKTORE (~60 MiB)

times 32 db 0

dw 0xAA55               ; MBR Boot-signatur
