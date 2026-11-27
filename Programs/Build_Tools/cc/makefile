CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
AR = ar
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
AR = $(CROSS_BIN)x86_64-elf-ar
endif

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I. -I../as -I../../../Include -I../../../Library
LDFLAGS = -m elf_x86_64 -pie -e main -nostdlib
LIBS = ../as/libas_core.a -L../../../Library -lufs -lwidget -lio -lmalloc -lcohai_core

LOCAL_LIB = libcc_core.a
TARGET = cc.elf
DISK_IMG = ../../../disk.img

.PHONY: all deploy clean

all: $(TARGET) deploy

cc_lex.o: cc_lex.c cc_core.h
	$(CC) $(CFLAGS) -c cc_lex.c -o cc_lex.o

cc_codegen.o: cc_codegen.c cc_core.h
	$(CC) $(CFLAGS) -c cc_codegen.c -o cc_codegen.o

cc_core.o: cc_core.c cc_core.h ../as/as_core.h
	$(CC) $(CFLAGS) -c cc_core.c -o cc_core.o

$(LOCAL_LIB): cc_lex.o cc_codegen.o cc_core.o
	$(AR) rcs $(LOCAL_LIB) cc_lex.o cc_codegen.o cc_core.o

cc.o: cc.c cc_core.h
	$(CC) $(CFLAGS) -c cc.c -o cc.o

$(TARGET): cc.o $(LOCAL_LIB) ../as/libas_core.a
	$(LD) $(LDFLAGS) cc.o $(LOCAL_LIB) $(LIBS) -o $(TARGET)
	@echo "[CC] cc.elf og libcc_core.a er ferdig kompilert!"

deploy: $(TARGET)
	@if [ -f "$(DISK_IMG)" ]; then if command -v mcopy >/dev/null 2>&1; then MTOOLS_SKIP_CHECK=1 mmd -D s -i $(DISK_IMG)@@5243392 ::/PROGRAMS/TOOLS 2>/dev/null || true; MTOOLS_SKIP_CHECK=1 mcopy -D o -o -i $(DISK_IMG)@@5243392 $(TARGET) ::/PROGRAMS/TOOLS/CC.ELF; echo "[CC] SUKSESS: CC.ELF er oppdatert live pa disk.img!"; fi; fi

clean:
	rm -f cc.o cc_lex.o cc_codegen.o cc_core.o $(LOCAL_LIB) $(TARGET)
