CROSS_BIN ?= /home/user/opt/cross64/bin/

CC := $(CROSS_BIN)x86_64-elf-gcc
LD := $(CROSS_BIN)x86_64-elf-ld

# Inkluderer Vevs egen include-mappe FØRST, deretter OS- og bibliotek-headere
CFLAGS := -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector \
          -mno-sse -mno-sse2 -mno-mmx \
          -Iinclude -I../../Include -I../../Library -c

LIBS := -L../../Library -lgfx -lio -lwin -lwidget -ltext -lmalloc -lufs -lunet -lcohai_core

# Finn alle .c-filer i rot av vev/ og i src/, samt alle .h i include/
SRCS := vev.c $(wildcard src/*.c)
OBJS := $(SRCS:.c=.o)
HDRS := $(wildcard include/*.h)

DISK_IMG := ../../disk.img

.PHONY: all deploy clean

all: vev.elf deploy

vev.elf: $(OBJS)
	$(LD) -m elf_x86_64 -pie -e main $(OBJS) $(LIBS) -o vev.elf
	@echo "[VEV] vev.elf er ferdig kompilert og lenket!"

# Kompilerer hovedfilen (avhenger av vev.c, html_parser.c og alle include/*.h)
vev.o: vev.c $(HDRS)
	$(CC) $(CFLAGS) vev.c -o vev.o

# Kompilerer alle moduler i src/ automatisk
src/%.o: src/%.c $(HDRS)
	$(CC) $(CFLAGS) $< -o $@

# Kopierer ferdig VEV.ELF direkte inn på disk.img (partisjon på offset 5243392)
deploy: vev.elf
	@if [ -f "$(DISK_IMG)" ]; then \
		if command -v mcopy >/dev/null 2>&1; then \
			mcopy -o -i $(DISK_IMG)@@5243392 vev.elf ::/PROGRAMS/VEV.ELF; \
			echo "[VEV] SUKSESS: VEV.ELF er oppdatert live pa disk.img!"; \
		else \
			echo "[VEV] ADVARSEL: mcopy ikke funnet - hopper over automatisk disk-kopiering."; \
		fi; \
	else \
		echo "[VEV] ADVARSEL: $(DISK_IMG) ikke funnet."; \
	fi

clean:
	rm -f *.o src/*.o *.elf
