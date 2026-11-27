# STATUS_LOGG — COHAI-OS 64-bit
**Sist oppdatert:** 26. november 2026

---

## ØKT 2 — 26. november 2026: Grafisk Kodeeditor (`EDIT.ELF`), Modal Fil-dialog, StatusPanel, Shell-fiks & Vindusnavigasjon

### 1. Milepæler oppnådd i dag
* **Komplett Grafisk Kodeeditor — Cohai Code Studio (`Programs/Build_Tools/edit/EDIT.ELF` -> `/PROGRAMS/TOOLS/EDIT.ELF`)**:
  * Egen frittstående 64-bit GUI-editor koblet direkte mot `libas_core.a` (`as_assemble_to_elf()`) slik at x86-64 assembly-kildekode kan skrives, lagres og bygges direkte til ekte `ELF64`-binærfiler med ett klikk på **Bygg ELF**.
  * Fullbredde kildekode-editor med tastaturstøtte (`Enter`, `Backspace`, `Tab` -> 4 mellomrom, og alle skrivbare tegn) og sanntids linjeteller i statuslinjen.
  * **Fil-meny (`Fil`)**: `Ny fil`, `Apne fil...`, `Lagre fil`, `Lagre som...`, `Slett fil` og `Avslutt` (`syscall 10` = `SYS_EXIT`, som også lukker prosessvinduet rent i kjernen).
  * **Bygg- & Hjelp-menyer + Verktøylinje (`ToolBar`)**: Rask tilgang til `Ny`, `Apne`, `Lagre`, `Lagre som`, `Bygg ELF` og `Hjelp`.
  * **Profesjonell beskyttelse mot ulagrede endringer (`bool g_saved`)**:
    * Sporer automatisk om dokumentet er endret siden siste lagring (viser `[Ulagret]` i statuslinjen).
    * Ved **Ny fil** eller **Avslutt** med ulagrede endringer åpnes en modal advarselsdialog (`MB_YESNOCANCEL`) med tre valg: **Lagre** (lagrer eksisterende fil eller åpner *Lagre som*-dialog først, deretter ny fil/avslutt), **Forkast** (tømmer/avslutter uten å lagre) og **Avbryt**.
* **Modal Ring 0 Fil-dialogboks (`component_filedialog_create` i `Kernel/Graphics/component.c` + `libwidget`)**:
  * Felles gjenbrukbar Ring 0 filvelger for **Åpne** og **Lagre som** tilgjengelig for alle brukerprogrammer via `widget_user_show_filedialog()` og `widget_user_filedialog_get_path()`.
  * Støtter mappenavigasjon (`..` for overordnet mappe + klikk på mapper), filliste, filnavn-inntasting ved lagring, og event-varsling tilbake til brukerland (`WIDGET_EVENT_FILEDIALOG_OK` / `WIDGET_EVENT_FILEDIALOG_CANCEL`).
* **Automatisk linjebryting (Word-Wrap) & Modal Lukking i `component_messagebox_create`**:
  * Meldingsbokser bryter automatisk lange tekster ved mellomrom og `\n` slik at teksten aldri går utenfor boksens grenser.
  * Støtter `MB_YESNOCANCEL` (`Lagre` / `Forkast` / `Avbryt`) og sender resultatet tilbake til brukerprogrammet (`WIDGET_EVENT_MSGBOX_RESULT`).
  * `component_close_modal_window()` lukker modale dialoger uten å utløse `kjerne_pending_kill_pid = 0` og gjenoppretter både `aktivt_vindu` og Z-order slik at underliggende menyer fortsetter å fungere ubegrenset.
* **Oppgradert StatusPanel & Start-meny (`Kernel/Graphics/StatusPanel.c` & `LibSys/StatusPanel/statuspanel.c`)**:
  * Kompakte `34x32` px app-ikoner uten tekst ved siden av, med svevende **tooltip-boble** over ikonet ved mouse-over.
  * Oppdaterte klikk-koordinater i `fallback_mouse_down` til å matche kompakt ikonbredde (`40` px steg), og la til **Edit** (`/Programs/Tools/EDIT.ELF`, `/Icons/EDIT.PNG`) i både StatusPanel og Start-menyen.
* **Shell-tekstboks & Vindu-snarveier (`Alt+Tab` og `Alt+F4`)**:
  * Rettet bug i `Kernel/Graphics/window.c` der tekstboksen i `SHELL.ELF` ble krympet når nye programmer ble startet (`as` / `run as`).
  * Implementert **`Alt+Tab`** (`window_manager_cycle_windows()` i `Kernel/Graphics/window_manager.c` + `Kernel/IO/keyboard_manager.c`) for å bla gjennom åpne vinduer, samtidig som **`Alt+F4`** fungerer parallelt.

---

### 2. Problemer vi støtte på og hvordan de ble løst
1. **Shell-tekstboksen ble krympet ved oppstart av andre programmer**:
   * *Årsak:* `window.c` overstyrte posisjon/størrelse på aktive tekstbokser globalt når vinduslisten endret seg.
   * *Løsning:* Sikret riktig klientområde-beregning (`window_get_client_top` / `bottom`) og vindusspesifikk layout.
2. **Fil-menyen i `EDIT.ELF` sluttet å reagere etter lukking av dialogbokser**:
   * *Årsak:* `window_manager_lukk_vindu_ved_peker()` satte `kjerne_pending_kill_pid = target_pid` (som var `0` for kjerne-eide dialoger) og lot `aktivt_vindu` / Z-order henge igjen på skrivebordet eller en åpen dropdown.
   * *Løsning:* Innførte `component_close_modal_window()` som fjerner dialogen rent, nullstiller `active_menu_id`, og flytter forrige vindu øverst i `vindus_liste_hode`.
3. **Verktøylinjeknappene (ToolBar) i `EDIT.ELF` viste bare smale streker**:
   * *Årsak:* Tekstboksen var plassert på `y = 52`, mens tittel (24) + menylinje (22) + verktøylinje (28) krever `74` px — dermed dekket tekstboksen de nederste 22 px av verktøylinjen.
   * *Løsning:* Flyttet tekstboksen ned til `y = 78` (`actual_top >= 76U`) og sikret minimumsbredde + ramme på verktøylinjeknappene.
4. **StatusPanel åpnet feil program ved klikk etter innføring av kompakte ikoner**:
   * *Årsak:* `fallback_draw_panel()` tegnet ikoner med `40` px steg, mens `fallback_mouse_down()` fortsatt brukte `102` px steg.
   * *Løsning:* Synkroniserte klikk-koordinatene i `fallback_mouse_down()` med `40` px steg og `34` px bredde.
5. **`Alt+Tab` blokkerte `Alt+F4`**:
   * *Årsak:* Tidlig `return;` på scancode `0x38` (`Alt` ned) hindret `Alt+F4`-sjekken lenger nede i `keyboard_manager.c`.
   * *Løsning:* Lot `0x38` / `0xB8` oppdatere `alt_pressed` uten å returnere tidlig, og returnerte kun når `alt_pressed && scancode == 0x0F` (`Tab`).
6. **`SYS_EXIT` (`syscall 10`) etterlot tomt programvindu**:
   * *Løsning:* Oppdaterte `syscall 10` i `Kernel/Process/syscalls.c` til å lukke prosessens vindu via `window_manager_lukk_vindu_ved_peker()` før tråden avsluttes.

---

### 3. Gjenværende punkter & kjent vedlikehold
1. **Gjenstående fra Økt 1 — `hexdump` i `shell.elf`**:
   * `cmd_hexdump()` i `Programs/shell/shell_cmd.c` skriver ut riktig hex, men kan få PF/GPF på slutten ved frigjøring av minne (`case 17` / `free()`). Bør verifiseres og fikses ved behov.
2. **Videreutvikling av `EDIT.ELF` (senere)**:
   * Kan på sikt utvides med markørbevegelse med piltaster, linjenummer-marg, syntaksutheving og direkte `.C`-kompilering via `libcc_core.a`.

---

### 4. Endrede og nye filer i Økt 2
* `Programs/Build_Tools/edit/edit.c`, `edit_core.c`, `edit_core.h`, `makefile` *(nytt program: `EDIT.ELF`)*
* `Kernel/Graphics/component.c` *(Fil-dialogboks, `MB_YESNOCANCEL`, word-wrap i meldingsboks, `component_close_modal_window`)*
* `Kernel/Graphics/StatusPanel.c` & `LibSys/StatusPanel/statuspanel.c` *(Kompakte ikoner uten tekst, hover-tooltips, Edit-ikon, klikk-koordinater)*
* `Kernel/Graphics/window.c`, `window_manager.c`, `window_interaction.c` *(Klientområde-grenser, `window_manager_cycle_windows`, hover-oppdatering for panel)*
* `Kernel/IO/keyboard_manager.c` *(`Alt+Tab` + `Alt+F4`)*
* `Kernel/Process/syscalls.c` & `Kernel/Process/syscalls_gui.c` *(`SYS_EXIT` vinduslukking, syscalls for filedialog, menubar, toolbar, statusbar og messagebox-callback)*
* `Include/component.h`, `Include/libwidget.h`, `Library/libwidget.c`
* `makefile` *(Deploy av `EDIT.ELF` til `::/PROGRAMS/TOOLS/EDIT.ELF` og `Edit`-oppføring i `STATUS.CFG`)*

---

### 5. Neste økt — Plan: Standard C-bibliotek (`libc`) & Egen C-kompilator (`CC.ELF`)
1. **Steg 1 — Opprette Standard C-bibliotek (`libc`) med egne include-mapper**:
   * Opprette dedikert include-struktur: `Include/libc/` med:
     * `stddef.h` (`size_t`, `ptrdiff_t`, `NULL`, `offsetof`)
     * `stdint.h` / `stdbool.h` / `stdarg.h` (variadiske argumenter for `printf` / `snprintf`)
     * `string.h` (`strlen`, `strcpy`, `strncpy`, `strcmp`, `strncmp`, `strcat`, `strchr`, `strstr`, `memcpy`, `memmove`, `memset`, `memcmp`)
     * `stdlib.h` (`malloc`, `free`, `calloc`, `realloc`, `atoi`, `strtol`, `exit`, `abort`, `abs`)
     * `stdio.h` (`printf`, `snprintf`, `sprintf`, `puts`, `putchar`, `FILE`, `fopen`, `fread`, `fwrite`, `fseek`, `ftell`, `fclose`)
   * Opprette `Library/libc/` med implementasjoner og oppstartskode **`crt0.S` / `crt0.o`** (setter opp stack, nullstiller `.bss`, kaller `main(argc, argv)` og avslutter med `exit()` -> `syscall 10`).
   * Oppdatere kompilator-flagg (`-isystem Include/libc` / `-IInclude/libc`) slik at alle nye brukerprogrammer og kompilatoren selv kan bruke standard `#include <stdio.h>`, `#include <stdlib.h>`, `#include <string.h>`.
2. **Steg 2 — Bygge egen lettvekts 64-bit C-kompilator (`Programs/Build_Tools/cc/CC.ELF` + `libcc_core.a`)**:
   * Oversetter C-kildekode til x86-64 assembly-tekst og sender den rett videre til den eksisterende assembleren `libas_core.a` (`as_assemble_to_elf()`) for å produsere ferdige `ELF64`-binærfiler.
   * Støtter variabler (`int`, `char`, `long`, `void`, pekere, arrays, `struct`), uttrykk, `if`/`else`, `while`, `for`, `return`, funksjonskall (System V AMD64 ABI) og inline/eksterne `libc`-kall.
3. **Steg 3 — Integrere `libcc_core.a` i `EDIT.ELF`**:
   * La **Bygg ELF** i `EDIT.ELF` gjenkjenne både `.ASM` og `.C` automatisk!

---

## ØKT 1 — 25. november 2026: Selvstendig x86-64 Assembler (`AS.ELF`), FAT32 Filopprettelse & Shell-utvidelser

* **Selvstendig 64-bit x86-64 Assembler (`Programs/Build_Tools/as/AS.ELF` -> `/PROGRAMS/TOOLS/AS.ELF`)**:
  * To-pass x86-64 assembler i ren C (`as.c`, `as_core.c`, `as_core.h`, `makefile`) som genererer ekte `ELF64`-binærfiler (`0x7F 'E' 'L' 'F'`, `ELFCLASS64`, `EM_X86_64`, `PT_LOAD`).
* **Full opprettelse og skriving av nye filer + flernivå-mapper i FAT32 (`Kernel/Disk/fat32.c`)**:
  * `fat32_create_or_write_file()` og `dm_resolve_directory_cluster()`.
* **Eksakt byte-filstørrelse og side-sikker VMM-kopiering (`Kernel/Process/syscalls_fs.c`)**:
  * `SYS_UFS_FILE_SIZE` (`case 41`), `SYS_UFS_READ_FILE` (`case 42`) og `SYS_UFS_WRITE_FILE` (`case 45`).
* **Norsk Shift-tastatur i brukerland (`Kernel/IO/keyboard_manager.c` + `Library/libio.c`)**.
* **Utvidet `shell.elf` (`Programs/shell/shell_cmd.c`)**:
cat, write, append, hexdump, direkte oppstart fra /PROGRAMS og /PROGRAMS/TOOLS uten run, argumentoverføring via /TMP/CMDLINE.TXT og arv av sudo-status.

---

## Øktlogg – 27. november 2026 (Media Player, Minnehåndtering, Fildialog & Flint)

### 1. Hva vi jobbet med i dag
1. **Cohai Media Player (`Programs/media_player/media_player.c`) & Kjerne-mediamotor (`Kernel/Media/`):**
   - Utvidet maksimalt filstørrelsestak i `Kernel/Media/media_manager.c` fra `1.5 MB` (`1572864` bytes) til **`10 MB` (`10485760` bytes)**, med ryddig feilhåndtering (`-6`) i stedet for krasj.
   - Oppdatert lydvolum ved oppstart i `Programs/media_player/media_player.c` fra `220` til **`255` (100 %)** og verifisert at **`/Sounds/START.WAV`** spilles av stabilt via AC'97 / lydmotoren.
   - Utvidet `Kernel/Media/Decoders/avi_decoder.c` til å godta både `BI_RGB` (`0`) og `"DIB "` (`0x20424944`) for ukomprimerte 24-bit og 32-bit RGB/BGR-videorammer.
   - Implementert ny kjerne-syscall **`SYS_GFX_BLIT_RECT` (`syscall 92`)** i `Kernel/Process/syscalls_gui.c`, samt `draw_rgba_rect()` i `Include/libgfx.h` og `Library/libgfx.c`, og koblet både **Media** (`media_player.c`) og **Flint** (`flint.c`) til denne slik at hele videorammer tegnes i **1 enkelt syscall** i stedet for 19 200 enkeltpiksel-syscalls (`draw_pixel`).
   - Generert en ren testvideo (`DEMO.AVI`, 30 rammer, `160x120`, 24-bit BI_RGB) og lagt den inn på `disk.img` under `::/SOUNDS/DEMO.AVI`.

2. **Minnehåndtering (VMM / PMM) & Prosess-stacker (`Kernel/Memory/` & `Kernel/Process/`):**
   - Rettet 32-bit pekeravkutting for `vmm_alloker_sammenhengende_sider` (`extern uint32_t` -> `extern uint64_t`) i `Kernel/Disk/fat32.c`, `Kernel/Disk/ntfs.c` og `Kernel/Image/image_manager.c`.
   - Utvidet brukerprosessenes kjerne-stack i `Kernel/Process/scheduler.c` fra 1 side (`4 KB`) til **5 sider (`20 KB`)** for å tåle dype disk-/mediesyscalls kombinert med maskinvareavbrudd.
   - Låst hele det fysiske minneområdet **`0x00000000 .. 0x01000000` (0–16 MiB)** permanent i `pmm_bitmap` i `Kernel/Memory/vmm.c` (`kjerne_reservert_grense`), slik at `pmm_alloc_page()` / `vmm_alloker_virtuelle_sider()` aldri kan overskrive boot-stacken (`0x007c0000` / `RSP=0x007bff28`).
   - Lagt til `invlpg` i `vmm_alloker_virtuelle_sider` (`Kernel/Memory/vmm.c`) og forenklet `vmm_oversett_bruker_peker()` til direkte virtuell adresseoversettelse i aktiv `CR3`.

3. **Filsystem & ATA-driver (`Kernel/Disk/`):**
   - Økt `ata_block_device.total_sectors` i `Kernel/Disk/Drivers/ata.c` fra `184320` (~90 MB) til **`2097152` (1 GiB)** slik at filer plassert langt ute på den 128 MB store `disk.img` ikke blokkeres.
   - Sikret `dm_resolve_directory_cluster()` i `Kernel/Disk/fat32.c` til å returnere `0xFFFFFFFFU` hvis en undermappe i stien ikke finnes (i stedet for å falle stille tilbake til rotmappen).

4. **Filutforskeren Flint (`Programs/flint/flint.c`):**
   - Rettet `Slett`-knappen i Flint ved å lagre sist valgte filsti og type (`selected_file_path`, `selected_item_kind`) ved `WIDGET_EVENT_TREE_SELECT`, slik at slettedialogen alltid mottar riktig filsti selv om tre-widgeten mister fokus når verktøylinjeknappen klikkes.

---

### 2. Hva som er løst vs. hva som gjenstår

#### Løst i dag:
- ✅ **Systemkrasj (`#PF` / `#GP` på `RIP=0xae72 iretq`, `RSP=0x007bff28`) ved lasting av store mediefiler (2.9 MB – 3.6 MB):** Løst ved å låse `0–16 MiB` i `pmm_bitmap` slik at boot-stacken på `0x007c0000` aldri overskrives av VMM-allokeringer, samt øke prosessens kjerne-stack til `20 KB`.
- ✅ **Lydavspilling i Cohai Media Player (`MEDIA.ELF`):** `/Sounds/START.WAV` spilles nå av uten krasj med 100 % volum.
- ✅ **Bulk-blitting av videorammer (`syscall 92` / `draw_rgba_rect`):** På plass i kjerne, `libgfx`, `MEDIA.ELF` og `FLINT.ELF`.
- ✅ **Flint `Slett`-knapp:** Oppdatert med `selected_file_path` slik at valgt fil huskes ved klikk på `Slett`.

#### Gjenværende problemer til neste økt:
1. **Videoåpning i Media (`DEMO.AVI` / `TESTVID.AVI`) gir `feilkode -4` (`Ukjent / ikke-støttet medieformat`) med `Header: 0x7F454C46 / 0x00000000` (`\x7FELF`):**
   - **Hypotese / rotårsak å verifisere først i neste økt:**
     1. Da feilmeldingen ble skrevet ut i Media tidligere, viste stien **`/sound/TESTVID.AVI`** (uten `s` på slutten av `/Sounds`, og med liten `s`), selv om mappen på disken heter `/Sounds` og du dobbeltklikket i fildialogen. Det tyder sterkt på at fildialogen (`Kernel/Graphics/component.c`: `fd_on_list_select` / `fd_finish`) eller `component_tree_populate_from_dir` lagrer/bygges med en sti der siste tegn eller katalognavn kuttes/endres.
     2. Når stien blir `/sound/DEMO.AVI` (uten `s`), returnerer `dm_resolve_directory_cluster("/sound/DEMO.AVI")` enten `0xFFFFFFFFU` eller (dersom en annen kodevei i `fat32.c` brukes) rotmappen, eller `fat32_read_file_pages` / `vmm_alloker_virtuelle_sider` leser inn i en virtuell adresse (`0x2055d000+`) der `MEDIA.ELF` eller en ELF-side ligger (`0x7F454C46` = `\x7FELF`).
     3. **Konkret sjekk i neste økt:**
        - Skriv ut den eksakte `path`-strengen som `media_open(path, out_info)` mottar inne i `Kernel/Media/media_manager.c` (f.eks. kopier de første 15 tegnene av `path` inn i `out_info->format_name` ved feil `-4`!), så ser vi umiddelbart om `media_open` mottar `"/sound/DEMO.AVI"` (feil mappenavn fra fildialogen!) eller `"/Sounds/DEMO.AVI"`.
        - Sjekk samtidig `component_tree_populate_from_dir` i `Kernel/Graphics/component.c` (hvordan mappenavn leses fra `vfs_list_dir` — om FAT32 LFN/8.3-navn for `"SOUNDS"` ble avkuttet til `"sound"`!).
2. **MP4-videokodek (`Kernel/Media/Decoders/mp4_decoder.c`):**
   - `mp4_decoder.c` parser ISO BMFF-bokser (`ftyp`, `moov`, `trak`), men `mp4_decode_next_frame()` er fortsatt en stubb som returnerer `0`. Når `.AVI`-avspillingen sitter, kan vi enten utvide MP4-dekoderen eller støtte MJPEG-dekoding i `avi_decoder.c` via systemets JPEG-dekoder.
3. **Verifisering av Flint `Slett`-knapp:**
   - Teste i `make run` at klikk på fil -> `Slett` -> `Slett` i bekreftelsesdialogen sletter filen fra `disk.img` og oppdaterer fillisten.

---

### 3. Oversikt over berørte filer i dag
- `Kernel/Media/media_manager.c` (10 MB filgrense, hex-header-diagnostikk ved `-4`, `disk_read_program_pages` / `vmm_frigjor_virtuelle_sider`)
- `Kernel/Media/Decoders/avi_decoder.c` (støtte for både `BI_RGB=0` og `"DIB "=0x20424944`)
- `Kernel/Memory/vmm.c` (`0–16 MiB` låst i `pmm_bitmap`, `invlpg` i `vmm_alloker_virtuelle_sider`, direkte virtuell peker i `vmm_oversett_bruker_peker`)
- `Kernel/Process/scheduler.c` (prosessens kjerne-stack økt fra 4 KB til 20 KB)
- `Kernel/Process/syscalls_gui.c` (`case 92: SYS_GFX_BLIT_RECT`)
- `Kernel/Disk/fat32.c` (`uint64_t` VMM-deklarasjon, `vmm_alloker_virtuelle_sider` i `fat32_read_file_pages`, `0xFFFFFFFFU` ved ukjent undermappe i `dm_resolve_directory_cluster`)
- `Kernel/Disk/ntfs.c` & `Kernel/Image/image_manager.c` (`uint64_t` VMM-deklarasjon)
- `Kernel/Disk/Drivers/ata.c` (`total_sectors` økt til `2097152`)
- `Kernel/Graphics/component.c` (`fd_strcpy` lengdesjekk)
- `Include/libgfx.h` & `Library/libgfx.c` (`draw_rgba_rect()`)
- `Programs/media_player/media_player.c` (volum `255`, `draw_rgba_rect()`, feilkode-/header-visning)
- `Programs/flint/flint.c` (`selected_file_path` for `Slett`-knappen, `draw_rgba_rect()` i videoforhåndsvisning)
- `makefile` (automatisk kopiering av `DEMO.AVI` til `::/SOUNDS/DEMO.AVI`)
