# =======================================================================
# CohaiOS Userland Application Makefile: SHELL.ELF
# Bygger programspesifikt bibliotek (libshell_cmd.a) i samme mappe
# og lenker det inn i SHELL.ELF sammen med systemets brukerbiblioteker.
# =======================================================================

CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc -m64
AR = ar
LD = ld -m elf_x86_64
else
CC = $(CROSS_BIN)x86_64-elf-gcc
AR = $(CROSS_BIN)x86_64-elf-ar
LD = $(CROSS_BIN)x86_64-elf-ld
endif

CFLAGS  = -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector \
          -I. -I../../Include -I../../Library

LDFLAGS = -pie -e main -nostdlib

SYS_LIBS = ../../Library/libufs.a \
           ../../Library/libunet.a \
           ../../Library/libwin.a \
           ../../Library/libwidget.a \
           ../../Library/libio.a \
           ../../Library/libmalloc.a \
           ../../Library/libcohai_core.a

LOCAL_LIB = libshell_cmd.a
TARGET    = shell.elf

all: $(TARGET)

# 1. Bygg programspesifikt kommandobibliotek i samme mappe (Programs/shell/)
shell_cmd.o: shell_cmd.c shell_cmd.h
	$(CC) $(CFLAGS) -c shell_cmd.c -o shell_cmd.o

$(LOCAL_LIB): shell_cmd.o
	$(AR) rcs $(LOCAL_LIB) shell_cmd.o

# 2. Bygg hovedprogrammet og lenk mot både lokalt bibliotek og systembiblioteker
shell.o: shell.c shell_cmd.h
	$(CC) $(CFLAGS) -c shell.c -o shell.o

$(TARGET): shell.o $(LOCAL_LIB)
	$(LD) $(LDFLAGS) shell.o $(LOCAL_LIB) $(SYS_LIBS) -o $(TARGET)

clean:
	rm -f shell.o shell_cmd.o $(LOCAL_LIB) $(TARGET)
