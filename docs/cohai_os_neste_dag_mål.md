
2. Komplett øktrapport og kontekst for oppstart i ny tråd (neste økt: Nettleseren VEV.ELF)

Her er hele oppsummeringen du kan kopiere rett inn i starten av en ny tråd i morgen:

Hva vi jobbet med i dag og hvilke problemer vi løste

1. Overgang fra statiske/hardkodede minnegrenser til runtime-dynamisk PMM/VMM/Heap:
	• Problem: pmm_bitmap og sidetabeller ble plassert rett etter _kernel_end, som havnet inne i det maskinvarereserverte x86 BIOS/VGA/ROM-hullet (0x000A0000 – 0x000FFFFF). Skriving til bitmapen i dette området ble ignorert av maskinvaren, slik at pmm_alloc_contiguous_pages returnerte 0 og FAT32-diskmonteringen feilet (dm_status = -4).
	• Løsning: Oppdaterte pmm_init() i Kernel/Memory/pmm.c slik at bitmap_start alltid hopper over det arkitekturelle x86 PC BIOS/ROM-hullet (< 0x00100000ULL) og reserverer hele området opp til slutten av bitmapen.
2. Guard Page-feil (#PF) ved opprettelse av kjernetråder:
	• Problem: scheduler_opprett_kjerne_traad() allokerte 33 sider til stakk og kalte vmm_frigjor_virtuelle_sider(raw_virt, 1ULL) for å lage en Guard Page i bunnen. Vår nye vmm_frigjor_virtuelle_sider() frigjorde imidlertid hele VMA-noden (alle 33 sidene) i stedet for bare 1 side, noe som ga umiddelbar Page Fault på stack_top.
	• Løsning: Oppdaterte vmm_frigjor_virtuelle_sider() i Kernel/Memory/vmm.c til å krympe VMA-noden (cur->start += to_free * PAGE_SIZE; cur->size -= to_free * PAGE_SIZE;) når antall_sider er mindre enn hele blokken.
3. Asymmetrisk malloc/free og minnekorrupsjon i Media/Flint ved AVI-avspilling:
	• Problem: SYS_USER_MALLOC (syscall 16) allokerte via VMM (vmm_alloker_bruker_heap_blokk), mens SYS_USER_FREE (syscall 17) fortsatt kalte kjerneheapens memory_manager_free(). Når test_av.avi ble ferdigspilt og free(g_video_buf) ble kalt, førte det enten til umiddelbar #PF/#GPF eller til at kjerneheapens lenkede liste og FAT32-buffere ble korrumpert (slik at alle filer på disken forsvant).
	• Løsning: Gjorde SYS_USER_FREE i Kernel/Process/syscalls.c 100 % symmetrisk med SYS_USER_MALLOC ved å rute brukerland-adresser til vmm_frigjor_bruker_heap_blokk().
4. Manglende lyd under AVI-avspilling (test_av.avi):
	• Problem: avi_decoder.c hoppet over "01wb"-lydchunkene i AVI-containeren, og ac97_play_pcm() utførte en full hardware-reset (ac97_stop()) for hvert kall, noe som ikke egner seg for strømmende audio/video.
	• Løsning: Implementerte ac97_stream_pcm() i Kernel/Audio/Drivers/ac97.c og audio_stream_pcm() i Kernel/Audio/audio_manager.c som konverterer 8/16-bit mono/stereo PCM til 16-bit stereo i sanntid og mater AC'97 sine 32 maskinvare-BDL-buffere kontinuerlig via AC97_NABM_PO_LVI. Koblet "01wb"-chunkene i Kernel/Media/Decoders/avi_decoder.c til audio_stream_pcm(). Både Media og Flint spiller nå både bilde og lyd synkronisert uten feil.

Filer vi jobbet med i dag

• Kernel/Memory/pmm.c
• Kernel/Memory/vmm.c
• Kernel/Memory/heap.c
• Kernel/Process/syscalls.c
• Kernel/Graphics/window_manager.c
• Include/audio_driver.h
• Include/audio_manager.h
• Kernel/Audio/audio_manager.c
• Kernel/Audio/Drivers/ac97.c
• Kernel/Media/Decoders/avi_decoder.c

Hva som er igjen og mine tanker om neste økt (VEV.ELF — Nettleseren)

1. Få nettsider vist i VEV.ELF (Programs/vev/vev.c, Programs/vev/src/vev_html.c, Programs/vev/src/vev_net.c):
	• Mine tanker om mulige årsaker til at sidene ikke vises i vinduet ennå:
		• Rendringspipeline / lerret-oppdatering: Sjekk hvordan vev.c og vev_html.c tegner innholdet etter at en side er hentet/parset. Bruker den window_user_blit_canvas(...) (slik som media_player.c gjør) eller tekst-/widget-kall? Og kalles io_refresh_screen() etter at HTML-dokumentet er ferdig tegnet?
		• Klientområde og koordinater: Sjekk om vev.c henter vinduets faktiske indre tegneflate via widget_user_get_client_bounds(&top, &bottom) slik at nettsiden tegnes under adresselinjen og verktøylinjen (og innenfor vinduets bredde/høyde), og ikke på koordinat (0, 0) eller utenfor synlig område.
		• Nettverks- / filhenting (vev_net.c): Sjekk om vev_net.c henger i en blokkerende socket-/HTTP-leseløkke eller får NULL tilbake fra malloc() / nettverkssyscalls (syscalls_io.c) før den rekker å sende HTML-bufferen videre til vev_html.c.
2. Arkitektonisk opprydding i Kernel/Memory/vmm.c (uten hardkodede offsets):
	• Når VEV.ELF fungerer, kan vi erstatte de gjenværende faste offset-konstantene i vmm.c (+128 MiB stack, +320 MiB heap, +480 MiB IPC-bro) med en per-prosess VMA-allokator slik at hele virtuelt adresserom for brukerprosesser er 100 % dynamisk beregnet.
Ha en riktig god pause, så tar vi fatt på nettleseren VEV i morgen!
