# =======================================================================
# FILE: LibSys/Graphics/makefile
# DESCRIPTION: Bygger dynamisk bildebibliotek (LIBIMG.ELF) med -fPIC
# =======================================================================

CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
OBJCOPY = objcopy
AR = ar
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
OBJCOPY = $(CROSS_BIN)x86_64-elf-objcopy
AR = $(CROSS_BIN)x86_64-elf-ar
endif

# -fPIC sikrer at alle interne tabeller bruker relative oppslag
CFLAGS = -m64 -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -ffreestanding -O2 -Wall -Wextra -fPIC -fno-stack-protector -I../../Include -I. -c
LDFLAGS = -m elf_x86_64 -shared -nostdlib -e libimg_init

SRCS = libimg.c bmp_core.c jpg_core.c png_core.c ico_core.c
OBJS = $(SRCS:.c=.o)

# Plasserer ferdig bibliotek i LibSys/ så lib_loader og deploy finner det automatisk
TARGET = ../libimg.elf

all: $(TARGET)

$(TARGET): $(OBJS)
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)
