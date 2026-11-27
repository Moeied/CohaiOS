Jeg bruker makefile, og kate som editor. Men er det et program som kan se i filene og generere dokumenter baser på koden i disse filene?
##
Ja, Doxygen gjør nettopp dette – det leser kildekoden din automatisk uten at du må skrive en eneste kommentar først, og Ctags gjør det samme direkte inne i Kate.
Her er hvordan du setter opp begge deler for Makefile og Kate på Arch Linux:

1. Automatisk nettside/PDF av hele kodebasen: Doxygen

Når du setter EXTRACT_ALL = YES i Doxygen, skanner programmet alle .c- og .h-filene dine og lager dokumentasjon basert på selve koden (funksjonsnavn, parametere, struct-er, globale variabler og hvilke filer som inkluderer hva).
Oppsett på Arch:
1. Installer pakkene:bash
sudo pacman -S doxygen graphviz
Vær forsiktig når du bruker koden
2. Gå til prosjektmappen din og lag en konfigurasjonsfil:bash
doxygen -g
Vær forsiktig når du bruker koden
3. Åpne Doxyfile i Kate og endre disse linjene (søk etter dem med Ctrl+F):
	• PROJECT_NAME = "Mitt OS"
	• EXTRACT_ALL = YES (Dette tvinger Doxygen til å lese all kode, selv uten kommentarer)
	• EXTRACT_PRIVATE = YES
	• EXTRACT_STATIC = YES (Viktig i C-kjerner der mange hjelpefunksjoner er static)
	• RECURSIVE = YES (Skanner alle undermapper automatisk)
	• HAVE_DOT = YES (Tegner flytdiagrammer for funksjonskall og fil-avhengigheter)
	• CALL_GRAPH = YES
	• OPTIMIZE_OUTPUT_FOR_C = YES
4. Kjør doxygen i terminalen. Åpne deretter html/index.html i nettleseren din.
Tips: Legg til en egen regel i din Makefile slik at du kan skrive make docs:
makefile
docs:
	doxygen Doxyfile
Vær forsiktig når du bruker koden

2. Innebygd kodeoversikt i Kate: Ctags + Build-plugin

Kate har innebygde verktøy som leser koden din i sanntid og gir deg full oversikt over filer, funksjoner og strukturer uten å forlate editoren.
1. Installer ctags:bash
sudo pacman -S ctags
Vær forsiktig når du bruker koden
2. Aktiver i Kate:
	• Gå til Innstillinger -> Sett opp Kate -> Programtillegg (Plugins).
	• Huk av for CTags og Prosjekt (Project).
3. Bruk det:
	• Åpne prosjektmappen din i Kate. Venstre sidepanel viser nå hele fil- og mappestrukturen din.
	• Høyreklikk på en funksjon eller struct i koden og velg Gå til definisjon (eller trykk Ctrl+.), så hopper Kate rett til riktig fil – selv om den ligger i en helt annen mappe.
	• Bruk Symboloversikt (Symbol Viewer) i sidepanelet for å se en automatisk generert liste over alle funksjoner og variabler i filen du har åpen.

3. Hvis du bruker Assembly (.s / .asm)

Doxygen forstår C/C++ rett ut av boksen, men hopper over rene Assembly-filer. Hvis du vil at Doxygen skal dokumentere Assembly-filer også (f.eks. boot.s eller interrupt-rutiner), kan du installere et lite filter som heter doxyasm fra AUR (yay -S doxyasm), eller legge inn en kort kommentarblokk øverst i en .h-fil som beskriver Assembly-rutinene.
Hvis du vil, kan vi gå videre med:
• Å sette opp clangd i Kate slik at du får rød strek under feil i koden basert på i686-elf-gcc-flaggene fra Makefilen din
• En ferdig Doxyfile-mal som ekskluderer bygg-mapper (.o- og .bin-filer)
• Hvordan du dokumenterer Assembly-filer i Doxygen
Hva vil du se nærmere på?
