CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
endif

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I../../Include -I../../Library -c

all: flint.elf

flint.elf: flint.o
	$(LD) -m elf_x86_64 -pie -e main flint.o -L../../Library -lgfx -lio -lwin -lwidget -ltext -lmalloc -lufs -lumedia -lcohai_core -o flint.elf
	@echo "flint.elf er ferdig kompilert og lenket med libufs og libumedia!"

flint.o: flint.c
	$(CC) $(CFLAGS) flint.c -o flint.o

clean:
	rm -f *.o *.elf
