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
; FUNKSJON: load_kernel (Leser kjerne-partisjonen dynamisk via BIOS LBA)
; -----------------------------------------------------------------------
load_kernel:
    ; Trinn 1: Les kun 1 sektor (LBA 1) for å hente dynamisk kjerne-størrelse
    mov dword [dap_lba_low], PARTITION_START_LBA
    mov dword [dap_lba_high], 0
    mov word  [dap_sectors], 1
    mov word  [dap_offset], KERNEL_LOAD_OFF
    mov word  [dap_segment], KERNEL_LOAD_SEG

    mov si, dap
    mov ah, 0x42                ; BIOS Extended Read (LBA)
    mov dl, [boot_drive]
    int 13h
    jc disk_error

    ; Hent totalt antall sektorer dynamisk fra de første 4 bytes i headeren
    mov eax, [KERNEL_HEADER_SIZE]
    mov [total_sectors], ax

    ; Trinn 2: Les hele kjernen i trygge bolker på maks 64 sektorer (32 KB)
    ; Ved å øke segmentet i stedet for 16-bit offset unngår vi 64 KB-wrapping.
    mov dword [dap_lba_low], PARTITION_START_LBA
    mov word  [dap_offset], 0x0000
    mov word  [dap_segment], (KERNEL_LOAD_OFF >> 4) ; 0x0900 -> Fysisk 0x9000

.read_loop:
    mov ax, [total_sectors]
    test ax, ax
    jz .done

    ; Les maks 64 sektorer (32 KB) per BIOS-kall
    cmp ax, 64
    jbe .last_chunk
    mov ax, 64
.last_chunk:
    mov [dap_sectors], ax

    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 13h
    jc disk_error

    ; Oppdater gjenværende sektorer og LBA-peker
    mov ax, [dap_sectors]
    sub [total_sectors], ax
    add [dap_lba_low], ax
    adc dword [dap_lba_high], 0

    ; Flytt mål-segmentet fremover: sektorer * 512 bytes / 16 = sektorer * 32
    shl ax, 5
    add [dap_segment], ax
    jmp .read_loop

.done:
    ret

disk_error:
    cli
.hang:
    hlt
    jmp .hang

; --- Datasegment ---
boot_drive    db 0
total_sectors dw 0

; --- Disk Address Packet (DAP) for BIOS INT 13h AH=42h ---
align 4
dap:
    db 0x10                     ; Størrelse på DAP-strukturen (16 bytes)
    db 0                        ; Reservert (alltid 0)
dap_sectors:
    dw 0                        ; Antall sektorer som skal leses
dap_offset:
    dw 0                        ; Mål-offset
dap_segment:
    dw 0                        ; Mål-segment
dap_lba_low:
    dd 0                        ; Start-LBA (nedre 32 bits)
dap_lba_high:
    dd 0                        ; Start-LBA (øvre 32 bits)

; =========================================================================
; OFFISIELL MBR PARTISJONSTABELL (Plassert nøyaktig på byte-offset 446)
; =========================================================================
times 446-($-$$) db 0

; PARTISJON 1: KJERNEN (Rått kodesegment, maks 5 MiB)
db 0x80                         ; Boot-flagg (0x80 = Aktiv/Bootbar)
db 0x00, 0x01, 0x00             ; CHS Start (Standard x86-verdier for LBA-disker)
db 0x4F                         ; Partisjons-ID (0x4F = Dedikert COHAI-OS Kjerne-ID)
db 0x00, 0x00, 0x00             ; CHS Slutt
dd PARTITION_START_LBA          ; START LBA
dd PARTITION_1_SECTORS          ; ANTALL SEKTORE (5 MiB)

; PARTISJON 2: USERLAND (Persistent lagring via FAT32)
db 0x00                         ; Boot-flagg (0x00 = Ikke-bootbar)
db 0x00, 0x00, 0x00             ; CHS Start
db 0x0C                         ; Partisjons-ID (0x0C = Offisiell Microsoft FAT32 LBA-ID)
db 0x00, 0x00, 0x00             ; CHS Slutt
dd PARTITION_2_LBA              ; START LBA
dd PARTITION_2_SECTORS          ; ANTALL SEKTORE (~60 MiB)

times 32 db 0

dw 0xAA55                       ; MBR Boot-signatur
