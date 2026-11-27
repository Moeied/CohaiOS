# 🧠 Kernel/Memory/ - Fysisk og Virtuell Minnehåndtering (Lag 1)

Dette subsystemet har det eksklusive ansvaret for datamaskinens RAM. Det skjuler den fysiske brikkearkitekturen og gir resten av kjernen og Ring 3-prosessene rene, isolerte adresserom.

## 🚨 Arkitektoniske Prinsipper
* **4KB Sidetabell-Isolasjon:** Systemet allokerer og mapper utelukkende i agnostiske 4KB-sider, noe som eliminerer fragmentering.
* **Separation of Concerns:** Denne mappen har 0% kunnskap om hva en tråd, en PID eller et GUI-vindu er. Den bryr seg kun om rå allokering av bytes og sider.
* **Dynamisk VBE-Mapping:** Linear Frame Buffer (LFB) kartlegges dynamisk under kjøring basert på registrerte drivere, helt uten faste magiske adresser.

## 🛠️ Moduler
* `memory_manager.c` - Eier PMM-bitmapen (Physical Page Manager), VMM-fabrikken (Virtual Memory) og Ring 0-allokatoren (malloc/free for kjerneheapen).
