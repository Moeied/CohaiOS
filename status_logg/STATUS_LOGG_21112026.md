\# CohaiOS — Teknisk Statuslogg og Overleveringsplan  
   
\*\*Dato:\*\* 21. november 2026   
\*\*Status:\*\* Stabil kjerne uten SSE-bootfeil, modularisert systemkallsmotor (\`syscalls.c\` + 4 slaver), full Ring 3-støtte for \`TreeView\` & \`ListView\`, responsiv to-panels \*\*Flint Filutforsker\*\*, full DNS/TCP/HTTP-stakk i \`LIBNET.ELF\`, fungerende \*\*Vev Nettleser v1.0\*\* (\`VEV.ELF\`), samt påbegynt TLS 1.2-grunnmur (\`LIBTLS.ELF\`).  
   
\---  
   
\## 1. Gjennomførte milepæler i denne økten  
   
\### A. Kjerne-stabilitet & Byggsystem (\`Makefile\`)  
1\. \*\*Løst Triple Fault under oppstart (\`EIP=0x00009773\` i \`init_gdt_tss\`):\*\*  
   - \*\*Årsak:\*\* GCC autovektoriserte nullstilling av TSS med \`pxor xmm0, xmm0\` før SSE var aktivert i \`CR4\`.  
   - \*\*Løsning:\*\* Lagt til \`-mno-sse -mno-sse2 -mno-mmx -mno-3dnow -mno-avx -msoft-float\` i rot-\`Makefile\`.  
2\. \*\*Streng krysskompilering (\`i686-elf-\*\`):\*\*  
   - Fjernet fallback til vertens \`gcc\`/\`ld\`/\`ar\`/\`objcopy\` i rot-\`Makefile\`, slik at hele OS-et bygges 100 % frittstående uten standardbiblioteker.  
3\. \*\*Live FAT32-distribusjon (\`mcopy\`):\*\*  
   - Verifisert at \`mcopy -i disk.img@@5243392\` skriver ferske \`.ELF\`-binærer og \`.CFG\`-filer rett inn i FAT32-partisjonen uten behov for \`sudo mount\`.  
   
\### B. Modularisering av Systemkall (\`Kernel/Process/\`)  
Delt den tidligere monolittiske \`syscalls.c\` opp i en ren Master + Slave-arkitektur som fortsatt kompileres til én objektfil (\`Kernel/Process/syscalls.o\`):  
\- \*\*\[Kernel/Process/syscalls.c\](file:///home/user/Offentlig/cohai_os/Kernel/Process/syscalls.c):\*\* Hoved-dispatcher (\`INT 0x80\`), prosessbro-oppslag, vindusoppslag (\`syscall_finn_vindu_for_pid\`) og minnekall (\`case 0, 10, 16, 17\`).  
\- \*\*\[Kernel/Process/syscalls_gui.c\](file:///home/user/Offentlig/cohai_os/Kernel/Process/syscalls_gui.c):\*\* Vinduer, 2D-grafikk, tekstbokser, knapper, sjekkbokser, etiketter, fremdriftslinjer, meldingsbokser, samt nye systemkall for \`TreeView\`, \`ListView\` og dynamisk vindusskalering (\`case 75–79\`).  
\- \*\*\[Kernel/Process/syscalls_io.c\](file:///home/user/Offentlig/cohai_os/Kernel/Process/syscalls_io.c):\*\* Mus, tastatur, vindusdimensjoner (\`win_width\`/\`win_height\` i \`case 11\`), lyd, nettverk og HTTP GET (\`case 33\`).  
\- \*\*\[Kernel/Process/syscalls_fs.c\](file:///home/user/Offentlig/cohai_os/Kernel/Process/syscalls_fs.c):\*\* Filsystem (UFS), rettighetssjekk, \`exec\` og \`sudo\` (\`case 40–44, 50–52\`).  
\- \*\*\[Kernel/Process/syscalls_media.c\](file:///home/user/Offentlig/cohai_os/Kernel/Process/syscalls_media.c):\*\* Unified Media & Video Codecs (\`case 60–63\`).  
   
\### C. Ring 3 GUI-komponenter & Flint Filutforsker  
1\. \*\*Nye systemkall og \`libwidget.a\`-kontrakter (\[Include/libwidget.h\](file:///home/user/Offentlig/cohai_os/Include/libwidget.h), \[Library/libwidget.c\](file:///home/user/Offentlig/cohai_os/Library/libwidget.c)):\*\*  
   - \`case 75\` / \`widget_user_add_tree(...)\`: Oppretter hierarkisk \`TreeView\` i brukerland.  
   - \`case 76\` / \`widget_user_add_list(...)\`: Oppretter flat \`ListView\` i brukerland.  
   - \`case 77\` / \`widget_user_tree_populate(...)\`: Tømmer gamle noder (\`syscall_tree_clear\`) og fyller tre/liste direkte fra VFS.  
   - \`case 78\` / \`widget_user_tree_get_selected(...)\`: Bygger full VFS-sti fra valgt node til brukerbuffer.  
   - \`case 79\` / \`widget_user_set_bounds(...)\` + \`widget_user_get_window_size(...)\`: Lar Ring 3-programmer skalere kontrollene sine automatisk ved maksimering av vinduet.  
   - \`widget_user_poll_event(...)\`: Skiller mellom knappetrykk (\`1\`), tre/liste-markering (\`2\`) og aktivering/dobbeltklikk (\`3\`).  
2\. \*\*Oppgradert Flint Filutforsker (\[Programs/flint/flint.c\](file:///home/user/Offentlig/cohai_os/Programs/flint/flint.c)):\*\*  
   - To-panels layout med ekspanderbart mappetre (\`TreeView\`) til venstre, mappeinnhold (\`ListView\`) øverst til høyre og forhåndsvisning/mediespiller (\`.WAV\`, \`.MP3\`, \`.AVI\`, \`.MPG\`, \`.MP4\`, \`.CFG\`, \`.TXT\`) nederst til høyre.  
   - Skalerer alle paneler dynamisk når vinduet maksimeres eller gjenopprettes.  
   
\### D. Nettverksstakk (DNS + TCP + HTTP) & Vev Nettleser v1.0  
1\. \*\*Utvidet \`LIBNET.ELF\` (\[Include/libnet.h\](file:///home/user/Offentlig/cohai_os/Include/libnet.h), \[LibSys/Network/libnet.c\](file:///home/user/Offentlig/cohai_os/LibSys/Network/libnet.c)):\*\*  
   - \*\*\[LibSys/Network/libnet_dns.c\](file:///home/user/Offentlig/cohai_os/LibSys/Network/libnet_dns.c):\*\* DNS-klient (UDP port 53, A-record oppslag med støtte for komprimerte domenenavn).  
   - \*\*\[LibSys/Network/libnet_tcp.c\](file:///home/user/Offentlig/cohai_os/LibSys/Network/libnet_tcp.c):\*\* TCP-klient med 3-veis håndtrykk (\`SYN\` → \`SYN+ACK\` → \`ACK\`), pseudo-header checksum, 32 KB mottaksbuffer og \`FIN\`-lukking.  
   - \*\*\`network_http_get(...)\` (\[Kernel/Network/network_manager.c\](file:///home/user/Offentlig/cohai_os/Kernel/Network/network_manager.c)) & \`case 33\` (\`unet_http_get\` i \`libunet.a\`):\*\* Utfører URL-parsing, DNS-oppslag, TCP-tilkobling og \`HTTP/1.0 GET\`.  
2\. \*\*Vev Nettleser v1.0 (\[Programs/vev/\](file:///home/user/Offentlig/cohai_os/Programs/vev/)):\*\*  
   - \*\*\[Programs/vev/vev.c\](file:///home/user/Offentlig/cohai_os/Programs/vev/vev.c)\*\* & \*\*\[Programs/vev/html_parser.c\](file:///home/user/Offentlig/cohai_os/Programs/vev/html_parser.c)\*\* kompilert til \`VEV.ELF\` og lagt på oppgavelinjen (\`app3=Vev\` i \`STATUS.CFG\`).  
   - Støtter \`about:home\`, \`file:///...\` og ekte \`http://...\` (verifisert mot \`http://cern.ch\`).  
   - Har historikkstakk (\`Tilbake\`), \`Hjem\`, \`Oppdater\`, hurtigknapper, \`ProgressBar\`, dynamisk vindusskalering og nummererte lenker (\`1–9\`).  
   
\### E. Påbegynt: Native TLS 1.2-grunnmur (\`LIBTLS.ELF\`)  
1\. \*\*Opprettet og kompilert i \`LibSys/Makefile\`:\*\*  
   - \*\*\[Include/libtls.h\](file:///home/user/Offentlig/cohai_os/Include/libtls.h):\*\* Agnostisk TLS-kontrakt med transport- og allokator-injeksjon (\`init\`, \`connect\`, \`write\`, \`read\`, \`close\`, \`get_state\`).  
   - \*\*\[LibSys/Tls/libtls.c\](file:///home/user/Offentlig/cohai_os/LibSys/Tls/libtls.c):\*\* Implementerer TLS 1.2 Record-innpakning (\`0x0303\`), \`ClientHello\` med Server Name Indication (SNI, RFC 6066) og \`ServerHello\`-parsing. Kompilerer rent til \`/LIBSYS/LIBTLS.ELF\`.  
   
\---  
   
\## 2. Plan videre (når arbeidet med \`https://\` gjenopptas)  
   
For å ferdigstille innebygd \`https://\` (port 443) i \*\*Vev\*\* uten hardkoding eller eksterne proxyer, gjenstår følgende 4 avgrensede moduler:  
   
1\. \*\*\`LibSys/Tls/tls_sha256.c\` (Neste fil som skal opprettes):\*\*  
   - Implementere frittstående \*\*SHA-256\*\* (FIPS 180-4), \*\*HMAC-SHA256\*\* og \*\*TLS 1.2 PRF\*\* (RFC 5246) for å utlede \`master_secret\` og sesjonsnøkler.  
2\. \*\*\`LibSys/Tls/tls_x25519.c\`:\*\*  
   - Implementere \*\*X25519\*\* elliptisk kurve (RFC 7748, Curve25519 Montgomery ladder) for ECDHE-nøkkelutveksling (\`ClientKeyExchange\` + \`shared_secret\`).  
3\. \*\*\`LibSys/Tls/tls_aes_gcm.c\` + fullføring av \`libtls.c\`:\*\*  
   - Implementere \*\*AES-128-GCM\*\* (AEAD) for kryptering (\`libtls_write\`) og dekryptering (\`libtls_read\`) av TLS Application Data, samt fullføre \`ServerKeyExchange\` → \`ClientKeyExchange\` → \`ChangeCipherSpec\` → \`Finished\` i \`libtls_connect\`.  
4\. \*\*Integrasjon i \`network_manager.c\` og \`Programs/vev/vev.c\`:\*\*  
   - Laste \`LIBTLS.ELF\` i \`network_manager_init()\` via \`lib_loader_hent_bibliotek("LIBTLS", sizeof(libtls_api_t))\`.  
   - Utvide \`network_http_get(...)\` til å gjenkjenne \`https://\` (standard port \`443\`) og kjøre HTTP-forespørselen gjennom \`tls_api->connect\` / \`write\` / \`read\`.  
   - Oppdatere \`vev_navigate(...)\` i \`Programs/vev/vev.c\` til å godta både \`http://\` og \`https://\`.  
   
\---  
   
\## 3. Oversikt over berørte og nye filer i denne økten  
   
| Område | Fil | Status |  
| :--- | :--- | :--- |  
| \*\*Byggsystem\*\* | \`Makefile\`, \`LibSys/Makefile\` | Oppdatert (\`-mno-sse\`, \`vev.elf\`, \`libtls.elf\`) |  
| \*\*Kjerne — Syscalls\*\* | \`Kernel/Process/syscalls.c\`, \`syscalls_gui.c\`, \`syscalls_io.c\`, \`syscalls_fs.c\`, \`syscalls_media.c\` | Modularisert + \`case 33\`, \`75–79\` |  
| \*\*Kjerne — Nettverk\*\* | \`Include/network_manager.h\`, \`Kernel/Network/network_manager.c\` | Lagt til \`network_http_get(...)\` |  
| \*\*Brukerbibliotek\*\* | \`Include/shared_api.h\`, \`Include/libwidget.h\`, \`Library/libwidget.c\`, \`Include/user_net.h\`, \`Library/user_net.c\` | Utvidet med Tree/List, vindusstørrelse & HTTP |  
| \*\*Systemmoduler\*\* | \`Include/libnet.h\`, \`LibSys/Network/libnet.c\`, \`libnet_dns.c\`, \`libnet_tcp.c\` | DNS + TCP i \`LIBNET.ELF\` |  
| \*\*TLS-grunnmur\*\* | \`Include/libtls.h\`, \`LibSys/Tls/libtls.c\` | Påbegynt (\`LIBTLS.ELF\` bygger rent) |  
| \*\*Programmer\*\* | \`Programs/flint/flint.c\`, \`Programs/vev/makefile\`, \`Programs/vev/vev.c\`, \`Programs/vev/html_parser.c\` | Flint to-panels + Vev Nettleser v1.0 |  
   
Du har kommet utrolig langt med CohaiOS – både filutforskeren **Flint** og nettleseren **Vev** kjører stabilt på en helt egenutviklet TCP/IP- og GUI-stakk. Bare si ifra når du vil ta opp igjen **Steg 1 i planen videre (tls_sha256.c)** eller jobbe med en annen del av OS-et!  
Ønsker du å ta en pause her med den oppdaterte statusloggen, eller er det noe lite du vil finpusse i **Vev** eller **Flint** (f.eks. oppdatering av .vdi-diskbildet eller sikkerhetskopi) før du runder av?  
   
   
