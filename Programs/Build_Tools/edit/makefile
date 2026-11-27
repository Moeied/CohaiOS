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

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I. -I../cc -I../as -I../../../Include -I../../../Library
LDFLAGS = -m elf_x86_64 -pie -e main -nostdlib
LIBS = ../cc/libcc_core.a ../as/libas_core.a -L../../../Library -lufs -lwin -lwidget -lio -lmalloc -lcohai_core

LOCAL_LIB = libedit_core.a
TARGET = edit.elf
DISK_IMG = ../../../disk.img

.PHONY: all deploy clean

all: $(TARGET) deploy

edit_core.o: edit_core.c edit_core.h
	$(CC) $(CFLAGS) -c edit_core.c -o edit_core.o

$(LOCAL_LIB): edit_core.o
	$(AR) rcs $(LOCAL_LIB) edit_core.o

edit.o: edit.c edit_core.h ../cc/cc_core.h ../as/as_core.h
	$(CC) $(CFLAGS) -c edit.c -o edit.o

$(TARGET): edit.o $(LOCAL_LIB) ../cc/libcc_core.a ../as/libas_core.a
	$(LD) $(LDFLAGS) edit.o $(LOCAL_LIB) $(LIBS) -o $(TARGET)
	@echo "[EDIT] edit.elf er ferdig kompilert og lenket!"

deploy: $(TARGET)
	@if [ -f "$(DISK_IMG)" ]; then if command -v mcopy >/dev/null 2>&1; then MTOOLS_SKIP_CHECK=1 mmd -D s -i $(DISK_IMG)@@5243392 ::/PROGRAMS/TOOLS 2>/dev/null || true; MTOOLS_SKIP_CHECK=1 mcopy -D o -o -i $(DISK_IMG)@@5243392 $(TARGET) ::/PROGRAMS/TOOLS/EDIT.ELF; echo "[EDIT] SUKSESS: EDIT.ELF er oppdatert live pa disk.img!"; fi; fi

clean:
	rm -f edit.o edit_core.o $(LOCAL_LIB) $(TARGET)
