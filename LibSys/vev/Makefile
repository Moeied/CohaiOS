CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
LD = ld
else
CC = $(CROSS_BIN)x86_64-elf-gcc
LD = $(CROSS_BIN)x86_64-elf-ld
endif
LIBGCC := $(shell $(CC) -m64 -mno-red-zone -print-libgcc-file-name)

CFLAGS = -m64 -mno-red-zone -ffreestanding -O2 -Wall -Wextra -fPIC -fvisibility=hidden -fno-stack-protector -I../../Include -c

TARGETS = ../vev_net.elf ../vev_html.elf ../vev_js.elf ../vev_rend.elf ../vev_eng.elf

all: $(TARGETS)

../vev_net.elf: vev_net.o
	$(LD) -m elf_x86_64 -shared -Bsymbolic -nostdlib -e vev_net_init vev_net.o $(LIBGCC) -o ../vev_net.elf

vev_net.o: vev_net.c ../../Include/vev_engine.h
	$(CC) $(CFLAGS) vev_net.c -o vev_net.o

../vev_html.elf: vev_html.o
	$(LD) -m elf_x86_64 -shared -Bsymbolic -nostdlib -e vev_html_init vev_html.o $(LIBGCC) -o ../vev_html.elf

vev_html.o: vev_html.c ../../Include/vev_engine.h
	$(CC) $(CFLAGS) vev_html.c -o vev_html.o

../vev_js.elf: vev_js.o
	$(LD) -m elf_x86_64 -shared -Bsymbolic -nostdlib -e vev_js_init vev_js.o $(LIBGCC) -o ../vev_js.elf

vev_js.o: vev_js.c ../../Include/vev_engine.h
	$(CC) $(CFLAGS) vev_js.c -o vev_js.o

../vev_rend.elf: vev_rend.o
	$(LD) -m elf_x86_64 -shared -Bsymbolic -nostdlib -e vev_render_init vev_rend.o $(LIBGCC) -o ../vev_rend.elf

vev_rend.o: vev_render.c ../../Include/vev_engine.h
	$(CC) $(CFLAGS) vev_render.c -o vev_rend.o

../vev_eng.elf: vev_engine.o
	$(LD) -m elf_x86_64 -shared -Bsymbolic -nostdlib -e vev_engine_init vev_engine.o $(LIBGCC) -o ../vev_eng.elf

vev_engine.o: vev_engine.c ../../Include/vev_engine.h
	$(CC) $(CFLAGS) vev_engine.c -o vev_engine.o

clean:
	rm -f *.o $(TARGETS)
