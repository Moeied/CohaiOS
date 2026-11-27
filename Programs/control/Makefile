CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
endif

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I../../Include -I../../Library -c

all: control.elf

control.elf: control.o
	$(LD) -m elf_x86_64 -pie -e main control.o -L../../Library -lgfx -lio -lwin -lwidget -ltext -lmalloc -lufs -lcohai_core -o control.elf

control.o: control.c
	$(CC) $(CFLAGS) control.c -o control.o

clean:
	rm -f *.o *.elf
