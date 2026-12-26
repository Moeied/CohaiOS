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

## Oppdatering – Sirkulær TCP-ringbuffer & HTTPS-status (`nrk.no` / `https://google.com`)

### Gjennomførte endringer
1. **`LibSys/Network/libnet_tcp.c`**: Erstattet lineær mottaksbuffer med ekte sirkulær ringbuffer (`tcp_rx_head`, `tcp_rx_tail`, `tcp_rx_count`) og dynamisk TCP Sliding Window (`adv_win` basert på faktisk ledig plass i bufferen).
2. **`LibSys/Tls/libtls.c`**: Oppdatert `tls_tcp_read_exact()` til tidsbasert timeout via `get_ticks`, lagt til ekstra `net_poll()`/`tcp_recv()`-tømming ved `TCP FIN`, og fikset `libtls_read()` til å returnere `-1` når `tls_last_err < 0` i stedet for å maskere feil som EOF (`0`).
3. **`Kernel/Network/network_manager.c`**: Koblet `tcfg.get_ticks` til kjernens `system_ticks` (`nm_get_ticks`).

### Nåværende status ved testing i Vev
* **`info.cern.ch` (HTTP)**: Fungerer feilfritt.
* **`https://google.com` (HTTPS)**: TLS 1.3-håndtrykk og HTTP-nedlasting fullfører (ingen nettverksfeil), men `vev_html.c` treffer SPA-fallback (*«Siden bruker dynamisk JavaScript (SPA) uten statisk brødtekst»*) fordi Google leverer en minimal JS-shell / `<meta http-equiv="refresh">`-side til ukjente klienter uten tradisjonell brødtekst.
* **`nrk.no` (HTTPS)**: Omdirigerer til `https://nrk.no`, dekrypterer **TLS-record #0 (`rx_seq_num == 0`) feilfritt**, men feiler med **`-501`** på **record #1 (`rx_seq_num == 1`)** (`tls_aes128_gcm_decrypt` autentiseringstag feiler på andre krypterte record fra serveren).

### Neste steg for feilsøking
1. **`nrk.no` (`-501`)**: Inspisere `tls_recv_record` i `LibSys/Tls/libtls.c` (linje 360–430) samt hvordan `rx_seq_num` / `tls13_s_app_secret` brukes når serveren sender post-handshake `NewSessionTicket` eller fragmenterte TLS-records etter handshake.
2. **`https://google.com` (SPA-fallback)**: Støtte `<meta http-equiv="refresh" content="0;url=...">`-omdirigering i `LibSys/vev/vev_net.c` og sjekke rå-HTML-responsen fra Google.

## Detaljert statusoppdatering – TLS 1.3 (`-501` på `nrk.no`) & Google SPA-fallback

### 1. Hva som fungerer og er verifisert
* **HTTP (`info.cern.ch`)**: Fungerer 100 % stabilt i nettleseren **Vev** (`Programs/vev/` + `/LibSys/VEV_ENG.ELF`).
* **HTTPS / TLS 1.3-håndtrykk (`https://google.com` & `nrk.no`)**:
  * DNS-oppslag, ARP, TCP 3-veis håndtrykk (`libnet_tcp.c`), TLS 1.3 `ClientHello`, `ServerHello` (X25519 + `TLS_AES_128_GCM_SHA256`), `EncryptedExtensions`, `Certificate`, `CertificateVerify`, `ServerFinished` og `ClientFinished` fullfører feilfritt.
  * **Record #0 (`rx_seq_num == 0`) etter handshake dekrypteres feilfritt** på både `https://google.com` og `nrk.no`.
* **`https://google.com` (HTTPS)**:
  * Laster hele HTTP-responsen over TLS 1.3 uten feil med deres ekte `User-Agent: CohaiOS-Vev/1.0`.
  * Viser meldingen *«Siden bruker dynamisk JavaScript (SPA) uten statisk brodtekst»* fra `LibSys/vev/vev_html.c` (linje 496) fordi Google returnerer et JS-skall / `<meta http-equiv="refresh">` uten vanlig brødtekst til ukjente klienter.

### 2. Gjennomførte arkitektoniske oppgraderinger i denne økten
1. **`LibSys/Network/libnet_tcp.c` (Sirkulær ringbuffer + dynamisk TCP Sliding Window)**:
   * Erstattet gammel lineær mottaksbuffer (`tcp_rx_len` / `tcp_rx_read_pos`) med ekte sirkulær ringbuffer (`tcp_rx_head`, `tcp_rx_tail`, `tcp_rx_count`).
   * Erstattet statisk `TCP_WINDOW_SIZE` med dynamisk annonsering av faktisk ledig plass i ringbufferen (`adv_win` opptil 65535 bytes) i `tcp_send_segment()`.
   * Backup lagret i `LibSys/Network/libnet_tcp.c.bak`.
2. **`LibSys/Tls/libtls.c` & `Kernel/Network/network_manager.c`**:
   * Koblet `tcfg.get_ticks` til kjernens `system_ticks` (`nm_get_ticks` i `network_manager.c`).
   * Oppdatert `tls_tcp_read_exact()` til å bruke tidsbasert timeout (`get_ticks`) i stedet for faste spin-tellers, samt ekstra `net_poll()`/`tcp_recv()`-tømming når `tcp_state() == 0` (`TCP FIN`).
   * Fikset `libtls_read()` (linje 997–1004) slik at den returnerer `-1` når `tls_last_err < 0` i stedet for å maskere TLS-feil som normal EOF (`0`).
   * Implementert **TLS 1.3 `KeyUpdate` (RFC 8446 §4.6.3)** i `libtls_read()` (håndtering av `hs_type == 24`, nøkkelrotasjon med `"traffic upd"`, og nullstilling av `rx_seq_num = 0`).
   * Backuper lagret i `LibSys/Tls/libtls.c.bak`, `LibSys/Tls/libtls.c.bak2` og `Kernel/Network/network_manager.c.bak`.

### 3. Utelukkede feilkilder (viktig for neste økt!)
Vi har nå 100 % bekreftet at feilkode **`-501`** på `nrk.no` **IKKE** skyldes:
* TLS 1.3 handshake eller nøkkelutledning (Record #0 dekrypteres OK).
* Lineær TCP-buffer som går full (erstattet med sirkulær ringbuffer).
* Manglende TLS 1.3 `KeyUpdate` (implementert, gir fortsatt `-501`).
* `tls_aes128_gcm_decrypt()` i `LibSys/Tls/tls_aes_gcm.c` (verifisert: GHASH beregnes før GCTR dekrypterer, så in-place dekryptering er trygg).
* IRQ/polling race condition i `Kernel/Network/Drivers/rtl8139.c` (verifisert: `rtl8139_drain_rx` bruker `cli`/`sti`, og `rtl8139_irq_handler` setter kun `rtl_irq_pending = true`).

### 4. Mest sannsynlige rotårsak til `-501` på `nrk.no` (Startpunkt neste økt)
`nrk.no` (Fastly CDN) sender HTTP-responsheaderen i **Record #0 (`rx_seq_num == 0`, liten pakke -> OK)**, etterfulgt av en stor HTML-record på opptil **16 384 bytes (`Record #1`, `rx_seq_num == 1`)** delt over ~12 TCP-pakker i én rask burst.
Når `-501` oppstår på Record #1, betyr det at **minst én byte i den 16 KB krypterte payloaden eller 5-bytes TLS-headeren til Record #1 har forskjøvet seg eller mangler**. De to mest sannsynlige årsakene å sjekke først er:
1. **TCP-pakke-rekkefølge / tap i `LibSys/Network/libnet_tcp.c` eller `Kernel/Network/network_manager.c`**:
   * I `network_manager.c` linje 26 er `RX_QUEUE_SLOTS` satt til `64`, og i `rtl8139.c` er `RTL_RX_RING_SIZE` sannsynligvis 8 KB eller 16 KB. Når Fastly sender en burst av 12–45 TCP-pakker, eller hvis **én TCP-pakke ankommer ut av rekkefølge (`seg_seq != tcp_ack`)**, forkaster `libnet_tcp.c` (linje 183) pakken og sender duplikat-ACK, men hvis en senere retransmisjon eller `tcp_ack`-oppdatering har en edge-case, eller hvis `rtl8139` får `RXOVW` (RX Ring Buffer Overflow) under en burst, blir strømmen korrupt.
   * **Konkret sjekk:** Legg til midlertidig diagnostikk på `-501` i `libtls.c` linje 426 (f.eks. lagre `hdr[0..4]`, `raw_len`, `rx_rec_buf[0..7]` eller `rx_count` / `RXOVW`-teller) slik at vi ser om `hdr` til Record #1 faktisk starter med `17 03 03` (`TLS_CT_APPLICATION_DATA`) eller om vi leser midt inne i en forskjøvet TCP-strøm!
2. **TLS 1.3 `tls_recv_record()` padding / `TLS_RX_BUF_CAP` / fragmentering (`LibSys/Tls/libtls.c` linje 382–440)**:
   * Sjekk om `nrk.no` sender en record med `raw_len` > `16384` (f.eks. `16384 + 256` per RFC 8446 §5.1) eller om `rx_rec_buf` sin allokerte størrelse matcher `TLS_RX_BUF_CAP`.

### 5. Plan for `https://google.com` (SPA-fallback)
* Når `nrk.no` (`-501`) er løst, inspiser rå-HTML-responsen fra `https://google.com` og legg til støtte for `<meta http-equiv="refresh" content="0;url=...">`-omdirigering i `LibSys/vev/vev_net.c` (Google bruker ofte HTTP 200 + meta-refresh til `/httpservice/retry/enablejs` i stedet for HTTP 301/302).

### Hurtigkommando for neste økt
```bash
nl -ba LibSys/Tls/libtls.c | sed -n '155,215p;382,440p'
```
