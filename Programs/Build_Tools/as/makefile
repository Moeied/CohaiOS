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

CFLAGS  = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector \
          -mno-sse -mno-sse2 -mno-mmx \
          -I. -I../../../Include -I../../../Library

LDFLAGS = -m elf_x86_64 -pie -e main -nostdlib

LIBS    = -L../../../Library -lufs -lwin -lwidget -lio -lmalloc -lcohai_core

LOCAL_LIB = libas_core.a
TARGET    = as.elf
DISK_IMG  = ../../../disk.img

.PHONY: all deploy clean

all: $(TARGET) deploy

as_core.o: as_core.c as_core.h
	$(CC) $(CFLAGS) -c as_core.c -o as_core.o

$(LOCAL_LIB): as_core.o
	$(AR) rcs $(LOCAL_LIB) as_core.o

as.o: as.c as_core.h
	$(CC) $(CFLAGS) -c as.c -o as.o

$(TARGET): as.o $(LOCAL_LIB)
	$(LD) $(LDFLAGS) as.o $(LOCAL_LIB) $(LIBS) -o $(TARGET)
	@echo "[AS] as.elf er ferdig kompilert og lenket!"

deploy: $(TARGET)
	@if [ -f "$(DISK_IMG)" ]; then \
		if command -v mcopy >/dev/null 2>&1; then \
			MTOOLS_SKIP_CHECK=1 mdel -i $(DISK_IMG)@@5243392 ::/PROGRAMS/AS.ELF 2>/dev/null || true; \
			MTOOLS_SKIP_CHECK=1 mmd -D s -i $(DISK_IMG)@@5243392 ::/PROGRAMS/TOOLS 2>/dev/null || true; \
			MTOOLS_SKIP_CHECK=1 mcopy -D o -o -i $(DISK_IMG)@@5243392 $(TARGET) ::/PROGRAMS/TOOLS/AS.ELF; \
			echo "[AS] SUKSESS: AS.ELF er oppdatert live pa disk.img!"; \
		fi; \
	fi

clean:
	rm -f as.o as_core.o $(LOCAL_LIB) $(TARGET)
