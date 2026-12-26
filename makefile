# =======================================================================
# FIL: Makefile (Hoveddirigent i rotmappen for CohaiOS)
# DESCRIPTION: Modularisert kjernebygg og automatisert distribusjon.
#              Håndterer uavhengige ELF-programmer og systembiblioteker.
#              Krever strengt frittstående i686-elf-* krysskompilator.
# =======================================================================

CROSS_BIN ?= /home/user/opt/cross64/bin/

export CROSS_BIN
CC      := $(CROSS_BIN)x86_64-elf-gcc
LD      := $(CROSS_BIN)x86_64-elf-ld
OBJCOPY := $(CROSS_BIN)x86_64-elf-objcopy
AR      := $(CROSS_BIN)x86_64-elf-ar
NASM    := nasm

CFLAGS  := -m64 -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-stack-protector \
           -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -mno-3dnow -mno-avx \
           -I./Include -c
LDFLAGS := -m elf_x86_64 -T linker.ld

# 1. KJERNE-OBJEKTER: Lavnivå CPU-grunnmur og avbruddshåndtering
OBJ_CORE = Kernel/kernel_entry.o \
           Kernel/pm_start.o \
           Kernel/kernel.o \
           Kernel/gdt.o \
           Kernel/pic.o \
           Kernel/idt.o \
           Kernel/pit.o \
           Kernel/binfmt_elf.o \
           Kernel/binfmt_pe.o \
           Kernel/binfmt_flat.o \
           Kernel/interrupt_manager.o \
           Kernel/isr_vectors.o \
           Kernel/Memory/vmm_core.o

# 2. MODULARISERT MINNESUBSYSTEM: Fysisk, virtuell og Ring 0 heap-allokator
OBJ_MEMORY = Kernel/Memory/pmm.o \
             Kernel/Memory/vmm.o \
             Kernel/Memory/heap.o

# 3. PROSESS- OG SYSTEMKONTROLL: Schedulering, bibliotekslaster og systemkall
OBJ_PROCESS = Kernel/Process/scheduler.o \
              Kernel/Process/lib_loader.o \
              Kernel/Process/process.o \
              Kernel/Process/syscalls.o \
              Kernel/Process/win64_abi.o \
              Kernel/Process/starter.o

# 4. STORAGE & FILESYSTEM: VFS-ruter, filsystemdrivere, diskdrivere og ELF-laster
OBJ_DISK = Kernel/Disk/disk_manager.o \
           Kernel/Disk/fat32.o \
           Kernel/Disk/ext2.o \
           Kernel/Disk/ntfs.o \
           Kernel/Disk/program_loader.o \
           Kernel/Disk/Drivers/ata.o \
           Kernel/Disk/Drivers/ahci.o \
           Kernel/Disk/Drivers/nvme.o \
           Kernel/Disk/Drivers/pci_storage.o

# 5. I/O DRIVERE: Periferimaskinvare for input
OBJ_IO = Kernel/IO/keyboard_manager.o \
         Kernel/IO/mouse_driver.o

# 5b. KONFIGURASJONSSUBSYSTEM: Universell .cfg tekstparser
OBJ_CONFIG = Kernel/IO/config_parser.o

# 6. MULTIMEDIA & GRAFIKK: VBE-drivere, vindushåndtering og livssyklus
OBJ_GRAPHICS = Kernel/Graphics/video_driver.o \
               Kernel/Graphics/Drivers/vbe_driver.o \
               Kernel/Graphics/display_manager.o \
               Kernel/Graphics/input_manager.o \
               Kernel/Graphics/draw.o \
               Kernel/Graphics/window.o \
               Kernel/Graphics/window_manager.o \
               Kernel/Graphics/window_lifecycle.o \
               Kernel/Graphics/window_interaction.o \
               Kernel/Graphics/window_keyboard.o \
               Kernel/Graphics/widget.o \
               Kernel/Graphics/component.o \
               Kernel/Graphics/StatusPanel.o \
               Kernel/Graphics/resource_loader.o \
               Kernel/Graphics/font.o \
               Kernel/Graphics/text.o

# 7. LYDSUBSYSTEM: SoundBlaster 16 & Intel AC'97 PCI maskinvare-kontroll
OBJ_AUDIO = Kernel/Audio/audio_manager.o \
            Kernel/Audio/Drivers/sb16.o \
            Kernel/Audio/Drivers/ac97.o

# 8. METADATA & BILDEGRENSESNITT: Dekoderne er flyttet til LibSys/Graphics/
OBJ_IMAGE = Kernel/Image/image_manager.o

# 9. NETTVERKSSUBSYSTEM: Network Manager & Realtek RTL8139 PCI
OBJ_NET = Kernel/Network/network_manager.o \
          Kernel/Network/Drivers/rtl8139.o

# 10. MULTIMEDIA & CODEC SUBSYSTEM: Unified Media Manager (AVI, MPG, MP4, Audio)
OBJ_MEDIA = Kernel/Media/media_manager.o \
            Kernel/Media/Decoders/avi_decoder.o \
            Kernel/Media/Decoders/mpeg_decoder.o \
            Kernel/Media/Decoders/mp4_decoder.o

# Samlet lenkeliste for linkeren
OBJ = $(OBJ_CORE) $(OBJ_MEMORY) $(OBJ_PROCESS) $(OBJ_DISK) $(OBJ_IO) $(OBJ_CONFIG) \
      $(OBJ_GRAPHICS) $(OBJ_AUDIO) $(OBJ_IMAGE) $(OBJ_NET) $(OBJ_MEDIA)

.PHONY: all userland run clean

all: disk.img

kernel.bin: $(OBJ) linker.ld
	$(LD) $(LDFLAGS) $(OBJ) -o Kernel/kernel.elf
	$(OBJCOPY) -O binary Kernel/kernel.elf kernel.bin

# MODULARISERT BYGGING: Bygger brukerland-biblioteker og programmer
userland:
	@$(MAKE) -C Library
	@$(MAKE) -C Programs/shell
	@$(MAKE) -C Programs/flint
	@$(MAKE) -C Programs/desktop
	@$(MAKE) -C Programs/vev
	@$(MAKE) -C Programs/control
	@$(MAKE) -C Programs/media_player

# SELVSTENDIGE SYSTEMBIBLIOTEKER: Bygges og kopieres KUN hvis koden i LibSys/ endres
.libsys_deployed: $(wildcard LibSys/*.c) $(wildcard LibSys/Graphics/*.c) $(wildcard LibSys/Audio/*.c) $(wildcard LibSys/Network/*.c) $(wildcard LibSys/Tls/*.c) $(wildcard LibSys/StatusPanel/*.c) $(wildcard LibSys/vev/*.c) $(wildcard Include/*.h)
	@if [ ! -f disk.img ]; then \
		echo "FEIL: disk.img finnes ikke i rotmappen!"; \
		exit 1; \
	fi
	@$(MAKE) -C LibSys
	@$(MAKE) -C LibSys/Graphics
	@$(MAKE) -C LibSys/StatusPanel
	@$(MAKE) -C LibSys/vev
	@if command -v mcopy >/dev/null 2>&1; then \
		for f in LibSys/*.elf; do \
			upper_name=$$(basename "$$f" | tr 'a-z' 'A-Z'); \
			mcopy -o -i disk.img@@5243392 "$$f" "::/LIBSYS/$$upper_name"; \
		done; \
	else \
		-sudo umount -l "./mnt_part2" 2>/dev/null || true; \
		mkdir -p "./mnt_part2"; \
		sudo mount -o loop,offset=5243392 disk.img "./mnt_part2"; \
		sudo mkdir -p "./mnt_part2/LibSys"; \
		for f in LibSys/*.elf; do \
			upper_name=$$(basename "$$f" | tr 'a-z' 'A-Z'); \
			sudo cp "$$f" "./mnt_part2/LibSys/$$upper_name"; \
		done; \
		sudo umount -l "./mnt_part2"; \
	fi
	@touch .libsys_deployed
	@echo "SUKSESS: Oppdaterte systembiblioteker er lagt ut på disk.img!"

# SAMLE ALT LIVE PÅ DISKBILDET
disk.img: kernel.bin userland .libsys_deployed
	@if [ ! -f disk.img ]; then \
		echo "FEIL: disk.img finnes ikke i rotmappen!"; \
		exit 1; \
	fi
	dd if=kernel.bin of=disk.img bs=512 seek=1 conv=notrunc status=none
	@if command -v mcopy >/dev/null 2>&1; then \
		mmd -D s -i disk.img@@5243392 ::/ICONS 2>/dev/null || true; \
		mmd -D s -i disk.img@@5243392 ::/SYSTEM 2>/dev/null || true; \
		mmd -D s -i disk.img@@5243392 ::/ICONS/VEV 2>/dev/null || true; \
		mmd -D s -i disk.img@@5243392 ::/ICONS/VEV/PROGRAM_ICONS 2>/dev/null || true; \
		mmd -D s -i disk.img@@5243392 ::/ICONS/VEV/MOUSE_CURSORS 2>/dev/null || true; \
		if [ -f "System/VEV.CFG" ]; then mcopy -o -i disk.img@@5243392 System/VEV.CFG ::/SYSTEM/VEV.CFG; fi; \
		for f in Icons/vev/program_icons/*; do if [ -f "$$f" ]; then upper=$$(basename "$$f" | tr 'a-z' 'A-Z'); mcopy -o -i disk.img@@5243392 "$$f" "::/ICONS/VEV/PROGRAM_ICONS/$$upper"; fi; done; \
		for f in Icons/vev/mouse_cursors/*; do if [ -f "$$f" ]; then upper=$$(basename "$$f" | tr 'a-z' 'A-Z'); mcopy -o -i disk.img@@5243392 "$$f" "::/ICONS/VEV/MOUSE_CURSORS/$$upper"; fi; done; \
		for ic in start.png shell.png flint.png vev.png Icons/*.png Icons/*.ico *.ico; do \
			if [ -f "$$ic" ]; then \
				upper_ic=$$(basename "$$ic" | tr 'a-z' 'A-Z'); \
				mcopy -o -i disk.img@@5243392 "$$ic" "::/ICONS/$$upper_ic"; \
			fi; \
		done; \
		if [ -f test.jpg ]; then mcopy -o -i disk.img@@5243392 test.jpg ::/CONFIG/TEST.JPG; fi; \
		if [ -f start.wav ]; then mcopy -o -i disk.img@@5243392 start.wav ::/SOUNDS/START.WAV; fi; \
		printf "# CohaiOS Skrivebordskonfigurasjon\nbgcolor=0x003A6EA5\nwallpaper=/Config/TEST.JPG\nstartsound=/Sounds/START.WAV\n" > /tmp/desktop.cfg; \
		mcopy -o -i disk.img@@5243392 /tmp/desktop.cfg ::/CONFIG/DESKTOP.CFG; \
		rm -f /tmp/desktop.cfg; \
		printf "[DEFAULT]\nposition=bottom\nbgcolor=0x00212121\nheight=40\nstarticon=/Icons/START.PNG\napp1=Shell CMD|/Programs/SHELL.ELF|0x00D32F2F|/Icons/SHELL.PNG\napp2=Flint|/Programs/FLINT.ELF|0x001565C0|/Icons/FLINT.PNG\napp3=Vev|/Programs/VEV.ELF|0x002E7D32|/Icons/VEV.PNG\napp4=Kontroll|/Programs/CONTROL.ELF|0x00455A64|/Icons/START.PNG\napp5=Edit|/Programs/Tools/EDIT.ELF|0x000284C7|/Icons/EDIT.PNG\napp6=Media|/Programs/MEDIA.ELF|0x008E24AA|/Icons/MEDIA.PNG\n\n[USER]\nposition=bottom\nbgcolor=0x00212121\n#\n" > /tmp/status.cfg; \
		mcopy -o -i disk.img@@5243392 /tmp/status.cfg ::/CONFIG/STATUS.CFG; \
		rm -f /tmp/status.cfg; \
		mcopy -o -i disk.img@@5243392 Programs/shell/shell.elf ::/PROGRAMS/SHELL.ELF; \
		mcopy -o -i disk.img@@5243392 Programs/flint/flint.elf ::/PROGRAMS/FLINT.ELF; \
		mcopy -o -i disk.img@@5243392 Programs/desktop/desktop.elf ::/PROGRAMS/DESKTOP.ELF; \
		mcopy -o -i disk.img@@5243392 Programs/vev/vev.elf ::/PROGRAMS/VEV.ELF; \
		mcopy -o -i disk.img@@5243392 Programs/control/control.elf ::/PROGRAMS/CONTROL.ELF; \
		mcopy -o -i disk.img@@5243392 Programs/media_player/media.elf ::/PROGRAMS/MEDIA.ELF; \
		if [ -f DEMO.AVI ]; then mcopy -o -i disk.img@@5243392 DEMO.AVI ::/SOUNDS/DEMO.AVI; fi; \
		mmd -D s -i disk.img@@5243392 ::/PROGRAMS/TOOLS 2>/dev/null || true; \
		mcopy -o -i disk.img@@5243392 Programs/Build_Tools/edit/edit.elf ::/PROGRAMS/TOOLS/EDIT.ELF; \
		mcopy -o -i disk.img@@5243392 Programs/Build_Tools/cc/cc.elf ::/PROGRAMS/TOOLS/CC.ELF; \
		mmd -D s -i disk.img@@5243392 ::/INCLUDE 2>/dev/null || true; \
		mmd -D s -i disk.img@@5243392 ::/INCLUDE/LIBC 2>/dev/null || true; \
		mmd -D s -i disk.img@@5243392 ::/LIB 2>/dev/null || true; \
		for h in Include/libc/*.h; do upper_h=$$(basename "$$h" | tr 'a-z' 'A-Z'); mcopy -o -i disk.img@@5243392 "$$h" "::/INCLUDE/LIBC/$$upper_h"; done; \
		mcopy -o -i disk.img@@5243392 Library/crt0.o ::/LIB/CRT0.O; \
		mcopy -o -i disk.img@@5243392 Library/libc.a ::/LIB/LIBC.A; \
		printf "category1=Skjerm & Tema|/Config/DESKTOP.CFG|Bakgrunnsbilde, farge og oppstartslyd\ncategory2=Panel & Meny|/Config/STATUS.CFG|Oppgavelinje, startmeny og glass-effekt\ncategory3=Nettverk|/Config/NET.CFG|DHCP, IP-adresse, Gateway og DNS for Vev\n" > /tmp/control.cfg; \
		mcopy -o -i disk.img@@5243392 /tmp/control.cfg ::/CONFIG/CONTROL.CFG; \
		printf "dhcp=true\nip=10.0.2.15\nnetmask=255.255.255.0\ngateway=10.0.2.2\ndns=10.0.2.3\n" > /tmp/net.cfg; \
		mcopy -o -i disk.img@@5243392 /tmp/net.cfg ::/CONFIG/NET.CFG; \
		printf "homepage=about:home\nbookmark1=info.cern.ch (Verdens forste nettside)|http://cern.ch\nbookmark2=CERN Home|http://cern.ch\nbookmark3=Example Domain|http://example.com\nbookmark4=Lokal Server (10.0.2.2:8000)|http://10.0.2.2:8000\nbookmark5=Systemkonfigurasjon|file:///CONFIG/STATUS.CFG\n" > /tmp/vev.cfg; mcopy -o -i disk.img@@5243392 /tmp/vev.cfg ::/CONFIG/VEV.CFG; rm -f /tmp/control.cfg /tmp/net.cfg /tmp/vev.cfg; \
	else \
		-sudo umount -l "./mnt_part2" 2>/dev/null || true; \
		mkdir -p "./mnt_part2"; \
		sudo mount -o loop,offset=5243392 disk.img "./mnt_part2"; \
		sudo mkdir -p "./mnt_part2/Programs"; \
		sudo mkdir -p "./mnt_part2/Config"; \
		sudo mkdir -p "./mnt_part2/Sounds"; \
		sudo mkdir -p "./mnt_part2/Icons"; \
		for ic in start.png shell.png flint.png vev.png Icons/*.png Icons/*.ico *.ico; do \
			if [ -f "$$ic" ]; then \
				upper_ic=$$(basename "$$ic" | tr 'a-z' 'A-Z'); \
				sudo cp "$$ic" "./mnt_part2/Icons/$$upper_ic"; \
			fi; \
		done; \
		if [ -f test.jpg ]; then sudo cp test.jpg "./mnt_part2/Config/TEST.JPG"; fi; \
		if [ -f start.wav ]; then sudo cp start.wav "./mnt_part2/Sounds/START.WAV"; fi; \
		printf "# CohaiOS Skrivebordskonfigurasjon\nbgcolor=0x003A6EA5\nwallpaper=/Config/TEST.JPG\nstartsound=/Sounds/START.WAV\n" | sudo tee "./mnt_part2/Config/DESKTOP.CFG" > /dev/null; \
		printf "[DEFAULT]\nposition=bottom\nbgcolor=0x00212121\nheight=40\nstarticon=/Icons/START.PNG\napp1=Shell CMD|/Programs/SHELL.ELF|0x00D32F2F|/Icons/SHELL.PNG\napp2=Flint|/Programs/FLINT.ELF|0x001565C0|/Icons/FLINT.PNG\napp3=Vev|/Programs/VEV.ELF|0x002E7D32|/Icons/VEV.PNG\napp4=Kontroll|/Programs/CONTROL.ELF|0x00455A64|/Icons/START.PNG\napp5=Edit|/Programs/Tools/EDIT.ELF|0x000284C7|/Icons/EDIT.PNG\napp6=Media|/Programs/MEDIA.ELF|0x008E24AA|/Icons/MEDIA.PNG\n\n[USER]\nposition=bottom\nbgcolor=0x00212121\n#\n" | sudo tee "./mnt_part2/Config/STATUS.CFG" > /dev/null; \
		sudo cp Programs/shell/shell.elf "./mnt_part2/Programs/SHELL.ELF"; \
		sudo cp Programs/flint/flint.elf "./mnt_part2/Programs/FLINT.ELF"; \
		sudo cp Programs/desktop/desktop.elf "./mnt_part2/Programs/DESKTOP.ELF"; \
		sudo cp Programs/vev/vev.elf "./mnt_part2/Programs/VEV.ELF"; \
		sudo cp Programs/control/control.elf "./mnt_part2/Programs/CONTROL.ELF"; \
		sudo cp Programs/media_player/media.elf "./mnt_part2/Programs/MEDIA.ELF"; \
		printf "category1=Skjerm & Tema|/Config/DESKTOP.CFG|Bakgrunnsbilde, farge og oppstartslyd\ncategory2=Panel & Meny|/Config/STATUS.CFG|Oppgavelinje, startmeny og glass-effekt\ncategory3=Nettverk|/Config/NET.CFG|DHCP, IP-adresse, Gateway og DNS for Vev\n" | sudo tee "./mnt_part2/Config/CONTROL.CFG" > /dev/null; \
		printf "dhcp=true\nip=10.0.2.15\nnetmask=255.255.255.0\ngateway=10.0.2.2\ndns=10.0.2.3\n" | sudo tee "./mnt_part2/Config/NET.CFG" > /dev/null; \
		sudo umount -l "./mnt_part2"; \
	fi
	@echo "SUKSESS: Systemet, Shell CMD, Flint og Vev Nettleser er lagt live på disken!"

run:
	qemu-system-x86_64 -m 512M -drive file=disk.img,format=raw -boot c -audiodev pa,id=snd0 -device AC97,audiodev=snd0 -netdev user,id=net0 -device rtl8139,netdev=net0 || \
	qemu-system-x86_64 -m 512M -drive file=disk.img,format=raw -boot c -audiodev alsa,id=snd0 -device AC97,audiodev=snd0 -netdev user,id=net0 -device rtl8139,netdev=net0 || \
	qemu-system-x86_64 -m 512M -drive file=disk.img,format=raw -boot c -audiodev sdl,id=snd0 -device AC97,audiodev=snd0 -netdev user,id=net0 -device rtl8139,netdev=net0 || \
	qemu-system-x86_64 -m 512M -drive file=disk.img,format=raw -boot c -audiodev dummy,id=snd0 -device AC97,audiodev=snd0 -netdev user,id=net0 -device rtl8139,netdev=net0

# =======================================================================
# KOMPILERINGSREGLER FOR ALLE UNDERMAPPER UNDER KERNEL/
# =======================================================================

Kernel/%.o: Kernel/%.c
	$(CC) $(CFLAGS) $< -o $@

Kernel/%.o: Kernel/%.asm
	$(NASM) -f elf64 $< -o $@

clean:
	rm -f $(OBJ) *.bin Kernel/*.elf .libsys_deployed
	@$(MAKE) -C LibSys clean
	@$(MAKE) -C LibSys/Graphics
	@$(MAKE) -C LibSys/StatusPanel clean
	@$(MAKE) -C LibSys/vev clean
	@$(MAKE) -C Library clean
	@$(MAKE) -C Programs/shell clean
	@$(MAKE) -C Programs/flint clean
	@$(MAKE) -C Programs/desktop clean
	@$(MAKE) -C Programs/vev clean
	@$(MAKE) -C Programs/control clean
