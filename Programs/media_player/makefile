CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
endif

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I../../Include -I../../Library -c

all: media.elf

media.elf: media_player.o
	$(LD) -m elf_x86_64 -pie -e main media_player.o -L../../Library -lgfx -lio -lwin -lwidget -ltext -lmalloc -lufs -lumedia -lcohai_core -o media.elf
	@echo "media.elf er ferdig kompilert og lenket!"

media_player.o: media_player.c
	$(CC) $(CFLAGS) media_player.c -o media_player.o

clean:
	rm -f *.o *.elf
