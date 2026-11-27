# 💾 Kernel/Disk/ - Lagringsadministrasjon og Filsystem (Lag 1.5)

Dette subsystemet fungerer som kjernens lagringsgrensesnitt. Det abstraherer de rå disksektorene levert av I/O-driverne, og bygger filsystemstrukturer over dem.

## 🚨 Arkitektoniske Prinsipper
* **Driver-Agnostisk:** `disk_manager.c` kommuniserer utelukkende via det universelle `block_device_t`-grensesnittet. Den aner ikke om den underliggende disken er IDE, SATA, USB eller en RAM-disk.
* **Prosess-Fødsel:** `program_loader.c` har det unike ansvaret for å lese ELF-binærfiler fra filsystemet, be minnebehandleren om sider, og klargjøre dem for scheduleren.

## 🛠️ Moduler
* `disk_manager.c` - Registrerer blokkenheter, administrerer partisjonstabeller og monterer FAT32-filsystemet.
* `program_loader.c` - ELF-parser og dynamisk brukerland-lansering.
