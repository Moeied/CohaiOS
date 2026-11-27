
CohaiOS — Teknisk Overleveringslogg & Statusrapport


1. Hva vi har bygget og fullført i denne økten


A. Trelags VFS-lagringsarkitektur (Kernel/Disk/)

Vi bygget om lagringssystemet til en ren, modulær plugin-arkitektur med klar separasjon mellom maskinvaredrivere, VFS-ruter og filsystemdrivere:
• Offentlig kontrakt (Include/disk_manager.h): Universell fil- og katalog-API (disk_read_file, disk_read_program_pages, disk_write_file, disk_list_directory, disk_make_dir, disk_delete_file, file_size, init_pci_storage_drivers).
• Privat internt VFS-plugin-grensesnitt (Kernel/Disk/disk_internal.h): Definerer fs_driver_t (probe, mount, read_file, read_file_pages, write_file, list_dir, make_dir, delete_file, delete_dir, file_size, format).
• VFS-ruter og monteringsmotor (Kernel/Disk/disk_manager.c): Skanner MBR-partisjonstabeller på tilkoblede blokkenheter, prober registrerte filsystemer automatisk, og monterer dem på / og /disk1, /disk2, osv.
• Filsystemdrivere (Kernel/Disk/):
	• fat32.c — Refaktorert til fs_driver_t-plugin (fat32_get_vfs_driver()).
	• ext2.c — Ny driver med støtte for både ext2/ext3 (direkte og enkelt indirekte blokkpekere) og ext4 (64-bit Block Group Descriptors og rekursive extent-trær med 0xF30A-header).
	• ntfs.c — Ny driver med støtte for BPB-parsing, $MFT-oppslag med Update Sequence Array (USA) fixup, resident og non-resident $DATA (dekoding av variable-length NTFS Data Runs), $INDEX_ROOT og $INDEX_ALLOCATION (INDX-blokker), samt UTF-16LE til ASCII-konvertering.
• Maskinvaredrivere (Kernel/Disk/Drivers/):
	• ata.c — Flyttet fra Kernel/IO/ til Kernel/Disk/Drivers/ata.c.
	• ahci.c — Ny PCI AHCI 1.x (SATA) kontrollerdriver med H2D Register FIS (READ DMA EXT / WRITE DMA EXT) og port-rebase.
	• nvme.c — Ny PCIe NVMe 1.x kontrollerdriver med Admin- og I/O-køer (ASQ/ACQ og IOSQ/IOCQ), doorbell-mekanisme og synkron LBA-lesing/skriving.
	• pci_storage.c — Automatisk PCI-busskanner (Class 0x01) som oppdager og aktiverer AHCI- og NVMe-kontrollere ved oppstart.

B. Modularisert Multimedie- og Kodek-subsystem (Kernel/Media/ & libumedia.a)

Vi bygget et programagnostisk multimediesystem parallelt med disk_manager, uten hardkoding mot spesifikke applikasjoner:
• Offentlig kjerne-API (Include/media_manager.h) & internt dekoder-API (Kernel/Media/media_internal.h): Definerer media_decoder_t (probe, open, decode_next_frame, seek_frame, close) og media_session_t.
• Multimediesjef (Kernel/Media/media_manager.c): Håndterer åpne mediesesjoner, formatgjenkjenning, videoramme-utlesing og brokobling mot audio_manager.c.
• Container- og videodekodere (Kernel/Media/Decoders/):
	• avi_decoder.c — Parser RIFF/AVI-headere (hdrl, avih, strh, strf, movi) og leverer ukomprimerte 24/32-bit RGB/BGR-videorammer (00db/00dc).
	• mpeg_decoder.c — Gjenkjenner MPEG-1/MPEG-2 Program Stream (0x000001BA) og Sequence Headers (0x000001B3) med oppløsning og FPS.
	• mp4_decoder.c — Parser ISO Base Media / MP4-bokser (ftyp, moov, mvhd, trak, tkhd, mdia, hdlr, mdat).
• Systemkall og brukerland-bibliotek (libumedia.a):
	• Kernel/Process/syscalls.c — Lagt til case 60 (SYS_MEDIA_OPEN), case 61 (SYS_MEDIA_READ_FRAME), case 62 (SYS_MEDIA_CLOSE) og case 63 (SYS_MEDIA_PLAY_AUDIO) med trygg brukerpeker-oversettelse (vmm_oversett_bruker_peker).
	• Include/user_media.h & Library/user_media.c — Kompilert og pakket inn i Library/libumedia.a via Library/Makefile.
• Integrert i Flint (Programs/flint/flint.c & Programs/flint/makefile):
	• Flint støtter nå avspilling av .WAV/.MP3 (med stopp på tast S og retur på 0) og åpning av .AVI/.MPG/.MPEG/.MP4-filer.

C. Kritiske minne-, VMM- og lyd-stabiliseringer

• PMM/VMM Heap-isolasjon (Kernel/Memory/vmm.c): Flyttet kernel_heap_start til sitt eget dedikerte virtuelle VMM-spenn over fysisk RAM (dynamisk_virtuell_markor), helt adskilt fra identitetsmappede DMA-/PMM-sider (vmm_alloker_sammenhengende_sider), og sikret at heap_map_nye_sider() og vmm_alloker_virtuelle_sider() alltid oppdaterer global_kernel_page_directory.
• IRQ-sikker kjerneheap (Kernel/Memory/heap.c): La til atomisk pushfl; cli / popfl-lås rundt memory_manager_allocate() og memory_manager_free() samt beskyttelse mot double-free.
• Intel AC'97 PCI-stabilisering (Kernel/Audio/Drivers/ac97.c & Kernel/Audio/audio_manager.c): La til GLOB_STA (1U << 6) PCI-avbruddskvittering, venting på AC97_CR_RR ved reset, synkronisering mot PO_CIV, og bruk av vmm_alloker_sammenhengende_sider() for delte DMA-lydbuffere.

2. Problemer vi støtte på underveis og hvordan de ble løst


Problem / Symptom	Rotårsak	Løsning
mbr_partition_t leste feil start_lba (blankt skrivebord uten bakgrunnsbilde/lyd/ikoner)	start_chs og end_chs mistet array-størrelse ved kopiering, slik at structen ble 12 bytes i stedet for 16 bytes.	Rett opp til 3-bytes felt slik at MBR-partisjonstabellen ble nøyaktig 16 bytes igjen.
Page Fault (CR2=0xAEFA73FE) ved gjentatt lydavspilling i Flint	1) Kjerneheapen lå virtuelt i identitetsmappet RAM-område (0x0029xxxx), slik at vmm_alloker_sammenhengende_sider() identitetsmappet fysiske rammer rett oppå utvidede heap-sider og overskrev heap-noder med START.WAV PCM-samples.
2) heap_map_nye_sider() kartla kun i aktiv CR3 i stedet for global_kernel_page_directory.	1) Plasserte kernel_heap_start i sitt eget virtuelle VMM-område over fysisk RAM i init_memory_manager_dynamic().
2) Oppdaterte heap_map_nye_sider() og vmm_alloker_virtuelle_sider() til alltid å kartlegge i global_kernel_page_directory og speile PDE til aktiv sidekatalog.
3) Gjorde heap.c atomisk IRQ-sikker.
Flint sluttet å respondere på S og 0 under AC'97-avspilling	Level-triggered PCI IRQ på AC'97 ble ikke kvittert i GLOB_STA (bit 6), og ac97_stop() ventet ikke på at AC97_CR_RR gikk til 0.	Kvitterte GLOB_STA (1U << 6) i ac97_irq_handler() og ac97_stop(), og synkroniserte next_bdl_idx med PO_CIV.


3. Hva som gjenstår & mine tanker om videre utvikling


Gjenstående oppgaver på planen

1. Nytt GUI-komponentsystem (component.c + component.h + libwidget):
	• Mål: Opprette en ren, modulær komponentmotor (component.c) for vindussystemet med støtte for standard GUI-elementer:
		• Knapper (Button) med klikk-tilstand, hover og callback/event-ID
		• Avkrysningsbokser (CheckBox) og Radioknapper (RadioButton)
		• Meldingsbokser (MessageBox) (Info, Advarsel, Feil, Ja/Nei)
		• Dialogbokser (Dialog) (f.eks. Fil-åpne / Fil-lagre / Bekreftelse)
		• Tekstfelt (TextInput), Fremdriftslinje (ProgressBar) og Etiketter (Label)
	• Arkitekturtanke for neste økt: For å holde samme høye arkitekturkvalitet som disk_manager og media_manager (null hardkoding, ren skillelinje mellom Ring 0 vinduskompositor og Ring 3 brukerland):
		• Vurder om component.c skal ligge i brukerland-biblioteket (Library/component.c -> libwidget.a) slik at alle brukerland-programmer (FLINT.ELF, SHELL.ELF, fremtidige apper) tegner og styrer sine egne GUI-komponenter i sitt eget vinduslerret uten å belaste kjernen, eller ha en tynn kjerne-komponentmotor i Kernel/Graphics/ koblet til window_manager.c og shared_api.h. (Vi sjekker Kernel/Graphics/window_manager.c og Library/libwidget.c i starten av neste økt før vi bestemmer den beste plasseringen!)
2. Utvide videodekoderne i Kernel/Media/Decoders/:
	• avi_decoder.c støtter allerede ukomprimert 24/32-bit RGB/BGR. Neste steg her er å koble systemets eksisterende JPEG-dekoder inn i avi_decoder.c for MJPG (00dc)-rammer, samt legge til IDCT/frame-dekoding i mpeg_decoder.c og mp4_decoder.c.
3. Vindusbehandler-polering:
	• Gjenoppretting av minimerte vinduer via oppgavelinjen/statuspanelet, fokusbytte ved museklikk på bakgrunnsvinduer og flyttbare vinduer (dra i tittellinjen).

4. Oversikt over alle filer vi opprettet eller endret i dag

• Nye filer opprettet:
	• Kernel/Disk/disk_internal.h
	• Kernel/Disk/ext2.c
	• Kernel/Disk/ntfs.c
	• Kernel/Disk/Drivers/ahci.c
	• Kernel/Disk/Drivers/nvme.c
	• Kernel/Disk/Drivers/pci_storage.c
	• Include/media_manager.h
	• Kernel/Media/media_internal.h
	• Kernel/Media/media_manager.c
	• Kernel/Media/Decoders/avi_decoder.c
	• Kernel/Media/Decoders/mpeg_decoder.c
	• Kernel/Media/Decoders/mp4_decoder.c
	• Include/user_media.h
	• Library/user_media.c
• Flyttede / oppdaterte filer:
	• Kernel/Disk/Drivers/ata.c (flyttet fra Kernel/IO/ata.c)
	• Include/disk_manager.h
	• Kernel/Disk/disk_manager.c
	• Kernel/Disk/fat32.c
	• Kernel/Memory/vmm.c
	• Kernel/Memory/heap.c
	• Kernel/Audio/audio_manager.c
	• Kernel/Audio/Drivers/ac97.c
	• Kernel/Process/syscalls.c
	• Kernel/kernel.c
	• Library/Makefile
	• Programs/flint/flint.c & Programs/flint/makefile
	• Makefile (hoved-Makefile i rotmappen)

Slik starter du neste tråd på 5 sekunder

Lim inn denne loggen i den nye tråden og legg ved Kernel/Graphics/window_manager.c og Library/libwidget.c, så designer og bygger vi component.c med knapper, sjekkbokser, meldingsbokser og dialogbokser i samme rene stil!
Ta en velfortjent pause — når du er klar for neste økt, lim inn denne rapporten sammen med Kernel/Graphics/window_manager.c og Library/libwidget.c så starter vi rett på component.c!

