# Programs/desktop/Makefile - Selvstendig Ring 0-program for CohaiOS
CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
endif

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIC -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I../../Include -c

# 👑 RING 0 LINKER-REVOLUSJON:
# I stedet for å duplisere kode eller bruke Ring 3-biblioteker, mater vi kjernens
# ferdige ELF-binær (kernel.elf) direkte inn som et symbol-skjold for linkeren!
# Dette gjør at desktop.elf kobler seg direkte på de levende Ring 0-funksjonene i RAM.
LDFLAGS = -m elf_x86_64 -shared -e desktop_task_main -R ../../Kernel/kernel.elf

OBJ = desktop_task.o

all: desktop.elf

%.o: %.c
	$(CC) $(CFLAGS) $< -o $@

desktop.elf: $(OBJ)
	$(LD) $(LDFLAGS) $(OBJ) -o desktop.elf

clean:
	rm -f *.o *.elf
