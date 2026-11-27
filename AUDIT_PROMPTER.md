# Kodegjennomgang (Audit) av COHAI-OS 64 med LM Studio

**Slik bruker du denne filen:**
1. Start alltid en **ny chat** i LM Studio for hver runde (slik at 16k-konteksten er helt tom).
2. Lim inn teksten for den aktuelle runden.
3. Når modellen stopper etter 3 filer, skriv bare **"Fortsett"** til hele runden er ferdig.
4. Avslutt gjerne hver runde med å be modellen lagre funnene: *"Lagre alle funnene fra denne runden i en fil kalt `AUDIT_RUNDE_X.md` i prosjektmappen."*

---

## RUNDE 1: Boot, Avbrudd (IDT/GDT) og Minnehåndtering
> Undersøk **kun** følgende filer i `/home/user/Offentlig/cohai_os_64`:
> - `linker.ld`
> - Alle `.c`- og `.asm`-filer direkte i `Kernel/` (ikke undermapper enda, og hopp over `boot.kopi.asm`)
> - Alle filer i `Kernel/Memory/`
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (minneadresser, segment-offsets, stack-pekere, IRQ-er, porter, konstanter som burde vært `#define` eller hentet fra linker-symboler/minnekart).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, tomme `while`-løkker, antakelser om fast RAM-mengde eller maskinvare).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.

---

## RUNDE 2: Prosesser, Syscalls og Binærformater (ELF / PE / FLAT)
> Undersøk **kun** følgende filer i `/home/user/Offentlig/cohai_os_64`:
> - Alle filer i `Kernel/Process/`
> - `Kernel/binfmt_elf.c`, `Kernel/binfmt_flat.c` og `Kernel/binfmt_pe.c`
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (faste stack-adresser, maks antall prosesser/tråder, syscall-numre, ABI-offsets i `win64_abi.c`, relokasjonskonstanter).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, manglende validering av pekere fra user-space, midlertidige workarounds i ELF/PE-lasting).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.

---

## RUNDE 3: Diskdrivere og Filsystemer (FAT32 / ext2 / NTFS)
> Undersøk **kun** følgende filer i `/home/user/Offentlig/cohai_os_64`:
> - `Kernel/fileSystem.c`
> - Alle filer i `Kernel/Disk/` (inkludert `Kernel/Disk/Drivers/`)
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (antatt sektorstørrelse som 512 bytes, partisjons-offsets, I/O-porter for ATA/AHCI, faste bufferstørrelser eller maks filnavnlengder).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, tomme `while`-løkker uten timeout, ufullstendig støtte for skriving/sletting eller manglende feilsjekk i FAT32/ext2/NTFS).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.

---

## RUNDE 4: Grafikk, Lyd, Media og Input (IO)
> Undersøk **kun** følgende mapper i `/home/user/Offentlig/cohai_os_64`:
> - `Kernel/IO/`
> - `Kernel/Graphics/` (inkludert `Drivers/`)
> - `Kernel/Audio/` (inkludert `Drivers/`)
> - `Kernel/Image/` og `Kernel/Media/`
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (framebuffer-adresser, fast skjermoppløsning/fargedybde, PS/2- eller PCI-porter, samplingsfrekvenser, faste vindus-/komponentstørrelser).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, busy-wait-løkker uten timeout, manglende grensekontroll ved tegning til skjermbuffer).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.

---

## RUNDE 5: Nettverk og TLS / Kryptografi
> Undersøk **kun** følgende mapper i `/home/user/Offentlig/cohai_os_64`:
> - `Kernel/Network/` (inkludert `Drivers/`)
> - `LibSys/Network/`
> - `LibSys/Tls/`
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (hardkodete IP-adresser, MAC-adresser, DNS-servere, porter, pakkestørrelser/MTU, kryptografiske konstanter).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, manglende sertifikatvalidering, forenklede/usikre tilfeldig-tall-generatorer (RNG), manglende timeout på pakker).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.

---

## RUNDE 6: Systembiblioteker og Eget C-bibliotek (`Library/` og resten av `LibSys/`)
> Undersøk **kun** følgende mapper i `/home/user/Offentlig/cohai_os_64`:
> - `Library/` (inkludert `Library/libc/`)
> - `LibSys/Audio/`, `LibSys/Graphics/`, `LibSys/StatusPanel/` samt `libmath.c`, `libmem.c`, `libstr.c`
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (faste heap-størrelser i `libmalloc.c`, syscall-numre, faste bufferstørrelser i `stdio.c`/`string.c`/dekodere).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, uferdige standardfunksjoner i `libc`, potensiell buffer overflow eller manglende `NULL`-sjekker).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.

---

## RUNDE 7: Brukerprogrammer, Shell, Nettleser (`vev`) og Byggverktøy
> Undersøk **kun** kildekodefilene (`.c`, `.h`, `.asm`) i `/home/user/Offentlig/cohai_os_64/Programs/` (hopp over `.o`, `.elf` og `vev (kopi).c`).
>
> **Oppgave:** Finn og rapporter:
> 1. **Hardkodete verdier og magiske tall** (hardkodete filstier som `/disk/...`, faste linje-/kommandolengder i `shell`, faste tabellstørrelser i `as`/`cc`/`html_parser`).
> 2. **Quick fixes / hacks** (`TODO`, `FIXME`, `HACK`, usikre strengoperasjoner, midlertidige snarveier i parserne).
>
> **Regler:**
> - Les maks **3 filer per svar** og vent på mitt *"Fortsett"* før du leser de neste 3.
> - Hold resonneringen kort.
> - List kun **filnavn, linjenummer, kodelinje og konkret forbedringsforslag**. Ikke endre noen filer.


////////////////////////////////////////////////////////////////// Slett duplikat /////////////////////////////
////////////////////////////////////////////////////////////////// 
Undersøk hele mappen /home/user/Offentlig/cohai_os_64 og finn alle filer og tomme mapper som ser ut til å være duplikater, sikkerhetskopier, midlertidige filer eller bygde objektfiler som ikke bør ligge i kildekodetreet (f.eks. *kopi*, temp*, *.o, *.bin, error*.md som ikke brukes i Makefile).
Regler:
• IKKE slett eller flytt noen filer selv.
• Gi meg en oversiktlig liste med filbane, filstørrelse, og en kort forklaring på hvorfor du tror filen kan slettes (og sjekk Makefile først så du ikke foreslår å slette en .bin eller .o som byggesystemet forventer ferdigbygd).
