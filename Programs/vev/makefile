CROSS_BIN ?= /home/user/opt/cross64/bin/

CC := $(CROSS_BIN)x86_64-elf-gcc
LD := $(CROSS_BIN)x86_64-elf-ld

CFLAGS := -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector \
          -mno-sse -mno-sse2 -mno-mmx \
          -I../../Include -I../../Library -c

LIBS := -L../../Library -ldl -lgfx -lio -lwin -lwidget -ltext -lmalloc -lufs -lunet -lcohai_core

SRCS := vev.c
OBJS := vev.o

DISK_IMG := ../../disk.img

.PHONY: all deploy clean

all: vev.elf deploy

vev.elf: $(OBJS)
	$(LD) -m elf_x86_64 -pie -e main $(OBJS) $(LIBS) -o vev.elf
	@echo "[VEV] Tynn VEV.ELF-ramme er ferdig kompilert!"

vev.o: vev.c ../../Include/vev_engine.h ../../Include/user_dl.h
	$(CC) $(CFLAGS) vev.c -o vev.o

deploy: vev.elf
	@if [ -f "$(DISK_IMG)" ]; then \
		if command -v mcopy >/dev/null 2>&1; then \
			mcopy -o -i $(DISK_IMG)@@5243392 vev.elf ::/PROGRAMS/VEV.ELF; \
			echo "[VEV] SUKSESS: VEV.ELF er oppdatert live pa disk.img!"; \
		fi; \
	fi

clean:
	rm -f *.o src/*.o *.elf
