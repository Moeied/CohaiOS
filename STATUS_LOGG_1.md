================================================================================
STATUSOPPDATERING – 64-BITS STABILISERING & VEIEN VIDERE FOR VEV
================================================================================

1. FULLFØRT OG VERIFISERT:
- 64-bits Userland Allocator (Library/libmalloc.c):
  * Oppgradert malloc() og free() fra uint32_t til ekte 64-bits (size_t / uint64_t).
  * Endret IPC-broens retur-slot til 8-byte justerte offsets (pseudo_teller * 8ULL)
    for å unngå trunkering av 64-bits pekere.
- Sidetabell-synkronisering i VMM (Kernel/Memory/vmm.c):
  * Løst krasj ved flerprogramkjøring (Shell + Flint samtidig) og Vev-nettlasting.
  * Årsak: Kjerneheapen (0x20000000) og brukerprogrammets .bss (0x24004000) deler
    pdpt[0] (første 1 GiB). Tidligere overskrev heap-utvidelse hele pml4[0] eller
    pdpt[0], noe som slettet brukerprosessens egne PD-oppføringer.
  * Løsning: Synkroniserer nå kun enkeltstående Page Directory-oppføringer
    (act_pd[pd_idx] = krn_pd[pd_idx]) mellom kjerne og aktiv prosess.
- Opprydding av 64-bits compiler-advarsler (Kernel/Media/media_manager.c):
  * Fjernet (uint32_t)-cast på pekere før kall til vmm_frigjor_sammenhengende_sider()
    i media_open() og media_close().
  * Systemet kompilerer nå rent og kjører flere programmer samtidig uten krasj.

2. BERØRTE FILER I DENNE ØKTEN:
- Library/libmalloc.c
- Kernel/Memory/vmm.c
- Kernel/Media/media_manager.c

3. NESTE ØKT – VEV NETTLESER (GOOGLE.COM & TLS 1.3 FOR NRK.NO):
- Steg 1: Inspisere Vev sin HTTP-klient og HTML-renderer for å finne hvorfor
  ://google.com gir hvit skjerm:
  * Sjekke HTTP statuskoder (301/302 redirect-håndtering og Location-header).
  * Sjekke Transfer-Encoding: chunked, Content-Encoding og HTTP_BUF_SIZE.
  * Sjekke hvordan HTML-parseren håndterer tekst inni <div>, <span> og <a>
    samt filtrering av <style>- og <script>-blokker.
- Steg 2: Implementere TLS 1.3 (RFC 8446) med SNI for HTTPS-støtte (nrk.no):
  * Kjernekomponenter: X25519 nøkkelutveksling, SHA-256 + HKDF, og
    ChaCha20-Poly1305 (eller AES-128-GCM) AEAD-kryptering.
  * TLS 1.3 handshake-tilstandsmaskin (ClientHello -> ServerHello ->
    EncryptedExtensions / Certificate / Finished -> Application Data).
================================================================================
EOF
tail -n 45 STATUS_LOGG.md

================================================================================
STATUSOPPDATERING – 64-BITS STABILISERING & VEIEN VIDERE FOR VEV
================================================================================

1. FULLFØRT OG VERIFISERT:
- 64-bits Userland Allocator (Library/libmalloc.c):
  * Oppgradert malloc() og free() fra uint32_t til ekte 64-bits (size_t / uint64_t).
  * Endret IPC-broens retur-slot til 8-byte justerte offsets (pseudo_teller * 8ULL)
    for å unngå trunkering av 64-bits pekere.
- Sidetabell-synkronisering i VMM (Kernel/Memory/vmm.c):
  * Løst krasj ved flerprogramkjøring (Shell + Flint samtidig) og Vev-nettlasting.
  * Årsak: Kjerneheapen (0x20000000) og brukerprogrammets .bss (0x24004000) deler
    pdpt[0] (første 1 GiB). Tidligere overskrev heap-utvidelse hele pml4[0] eller
    pdpt[0], noe som slettet brukerprosessens egne PD-oppføringer.
  * Løsning: Synkroniserer nå kun enkeltstående Page Directory-oppføringer
    (act_pd[pd_idx] = krn_pd[pd_idx]) mellom kjerne og aktiv prosess.
- Opprydding av 64-bits compiler-advarsler (Kernel/Media/media_manager.c):
  * Fjernet (uint32_t)-cast på pekere før kall til vmm_frigjor_sammenhengende_sider()
    i media_open() og media_close().
  * Systemet kompilerer nå rent og kjører flere programmer samtidig uten krasj.

2. BERØRTE FILER I DENNE ØKTEN:
- Library/libmalloc.c
- Kernel/Memory/vmm.c
- Kernel/Media/media_manager.c

3. NESTE ØKT – VEV NETTLESER (GOOGLE.COM & TLS 1.3 FOR NRK.NO):
- Steg 1: Inspisere Vev sin HTTP-klient og HTML-renderer for å finne hvorfor
  ://google.com gir hvit skjerm:
  * Sjekke HTTP statuskoder (301/302 redirect-håndtering og Location-header).
  * Sjekke Transfer-Encoding: chunked, Content-Encoding og HTTP_BUF_SIZE.
  * Sjekke hvordan HTML-parseren håndterer tekst inni <div>, <span> og <a>
    samt filtrering av <style>- og <script>-blokker.
- Steg 2: Implementere TLS 1.3 (RFC 8446) med SNI for HTTPS-støtte (nrk.no):
  * Kjernekomponenter: X25519 nøkkelutveksling, SHA-256 + HKDF, og
    ChaCha20-Poly1305 (eller AES-128-GCM) AEAD-kryptering.
  * TLS 1.3 handshake-tilstandsmaskin (ClientHello -> ServerHello ->
    EncryptedExtensions / Certificate / Finished -> Application Data).
================================================================================
