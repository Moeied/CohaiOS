# COHAI-OS – Statuslogg og Veikart
**Sist oppdatert:** 24. november 2026 (kveld)

---

## 1. Hva som er fullført og verifisert i dag

### A. Norsk tastatur & full Shift-støtte i kjerne og brukerland
* **`Kernel/IO/keyboard_manager.c`**: `kb_push_scancode()` sender nå både key-press (`< 0x80`) og key-release (`>= 0x80`, inkl. `0xAA` og `0xB6` for slipp av Venstre/Høyre Shift) til brukerlandets ringbuffer.
* **`Library/libio.c` (`libio.a`)**: Oppgradert `io_get_char()` med full norsk Base + Shift-tastaturtabell og `g_user_shift`-tilstand. Alle spesialtegn som `:`, `_`, `"`, `/`, `(`, `)`, `=`, `?`, `;`, `<`, `>`, `!` fungerer nå feilfritt i alle brukerprogrammer (`shell.elf`, `as.elf`, `vev.elf`).

### B. FAT32-filsystem – Opprettelse og dynamisk skriving av nye filer
* **`Kernel/Disk/fat32.c`**: Implementert `fat32_create_or_write_file()` og koblet `fat32_vfs_write_file()` til den.
* Tidligere kunne `fat32_write_existing_file()` kun skrive til filer som allerede fantes. Nå opprettes nye katalogoppføringer (`attr = 0x20`, 8.3-format) automatisk, gamle klyngekjeder frigjøres ved overskriving, og nye klynger allokeres og lenkes sammen dynamisk for vilkårlig filstørrelse.

### C. Shell (`Programs/shell/`) – Utviklerkommandoer og argumentoverføring
* **`Programs/shell/shell_cmd.c` & `Programs/shell/makefile`**:
  * Lagt til `cat <fil>`, `write <fil> <tekst>`, `append <fil> <tekst>` og `hexdump <fil>` med dynamisk `malloc`/`free`-minnehåndtering.
  * `cmd_run` splitter nå programnavn og kommandolinjeargumenter, og skriver argumentene til `/TMP/CMDLINE.TXT` før programmet startes.
  * `makefile` bygger `libshell_cmd.a` og deployer `SHELL.ELF` direkte til `disk.img` under `::/PROGRAMS/SHELL.ELF`.

### D. Første utviklingsverktøy: 64-bit x86-64 Assembler (`Programs/Build_Tools/as/`)
* **`as_core.h` / `as_core.c` (`libas_core.a`)**: To-pass x86-64 assembler med dynamisk ekspanderende kode-, data- og symboltabeller (`malloc`/`free`), støtte for etiketter (`labels:`), `.text`/`.data`, `db`, 64-bit registre (`rax`–`r15`), `mov`, `add`, `sub`, `cmp`, `jmp`/`je`/`jne`, `call`/`ret`, `push`/`pop`, `int 0x80`, `nop`, `hlt`, og generering av kjørbare `ELF64` (`ET_EXEC` / `PT_LOAD` på `0x400000`) binærfiler.
* **`as.c` & `makefile`**: Leser argumenter fra `/TMP/CMDLINE.TXT` (eller interaktivt i eget terminalvindu), skriver ut ferdig `.ELF` til VFS, og deployer til `::/PROGRAMS/BUILD_TOOLS/AS.ELF` på `disk.img`.

### E. Vev Nettleser (`Programs/vev/`) – Satt midlertidig på pause
* Har nå en fast, selvstendig statusbar nederst i vinduet (`lbl_status_id`), inline farge-/stilkoder i `widget_draw_textbox_multiline`, dynamisk 4 KiB-chunk-kjede i `network_manager.c` og RFC-kompatibel ALPN i `libtls.c`.
* Gjenstående når vi tar opp Vev igjen: diagnostisere TLS-svar på `nrk.no` (`libtls_get_state()` returnerer nå spesifikk feilkode `-101`/`-2xx`/`-401`/`-402`) og forbedre `<script>`/`<style>`-filtreringen i `vev_html.c` for `://google.com`.

---

## 2. Første test i morgen (Verifisere `AS.ELF` live i QEMU)
Start QEMU, åpne `shell.elf` og kjør:
```text
sudo su
mkdir /src
cd /src
write hei.asm mov rax, 42
append hei.asm hlt
cat hei.asm
run /programs/build_tools/as.elf /src/hei.asm /programs/hei.elf
hexdump /programs/hei.elf
```
Forventet resultat i `hexdump`: ELF64-header (`7F 45 4C 46 02 ...`) etterfulgt av maskinkoden `48 B8 2A 00 00 00 00 00 00 00 F4` (`mov rax, 42; hlt`).

---

## 3. Plan videre for `Programs/Build_Tools/`
1. **Snarvei i `shell.elf`**: La `run <verktøy>` også søke i `/PROGRAMS/BUILD_TOOLS/` automatisk slik at man kan skrive `run as /src/hei.asm /programs/hei.elf`.
2. **ELF64 & Binærinspektør (`Programs/Build_Tools/dump/` -> `DUMP.ELF`)**: Verktøy som inspiserer `Elf64_Ehdr`, `PT_LOAD`-segmenter, `e_entry`, relokasjoner og seksjoner i enhver `.ELF`-fil.
3. **Grafisk Kildekode-editor (`Programs/Build_Tools/edit/` -> `EDIT.ELF`)**: Eget vindu for å åpne, redigere, lagre og bygge `.asm`- og `.c`-filer direkte på `disk.img`.
4. **Mini C-kompilator (`Programs/Build_Tools/cc/` -> `CC.ELF`)**: Kompilerer et rent C-subsett (`int`, `uint64_t`, `char*`, `if`/`else`, `while`, funksjoner og `asm`) til `.asm` som `AS.ELF` bygger til kjørbare `.ELF`-programmer inne i COHAI-OS.
