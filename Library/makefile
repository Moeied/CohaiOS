CROSS_BIN ?= /home/user/opt/cross64/bin/
ifeq ($(wildcard $(CROSS_BIN)x86_64-elf-gcc),)
CC = gcc
AR = ar
else
CC = $(CROSS_BIN)x86_64-elf-gcc
AR = $(CROSS_BIN)x86_64-elf-ar
endif

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I../Include -I../Include/libc -c

LIBC_OBJS = libc/ctype.o libc/string.o libc/stdlib.o libc/stdio.o

all: crt0.o libc.a libcohai_core.a libgfx.a libio.a libtext.a libwin.a libwidget.a libmalloc.a libunet.a libufs.a libumedia.a libdl.a

crt0.o: libc/crt0.S
	$(CC) $(CFLAGS) libc/crt0.S -o crt0.o

libc.a: $(LIBC_OBJS)
	$(AR) rcs libc.a $(LIBC_OBJS)

libc/ctype.o: libc/ctype.c
	$(CC) $(CFLAGS) libc/ctype.c -o libc/ctype.o

libc/string.o: libc/string.c
	$(CC) $(CFLAGS) libc/string.c -o libc/string.o

libc/stdlib.o: libc/stdlib.c
	$(CC) $(CFLAGS) libc/stdlib.c -o libc/stdlib.o

libc/stdio.o: libc/stdio.c
	$(CC) $(CFLAGS) libc/stdio.c -o libc/stdio.o

libcohai_core.a: libcohai_core.o
	$(AR) rcs libcohai_core.a libcohai_core.o

libcohai_core.o: libcohai_core.c
	$(CC) $(CFLAGS) libcohai_core.c -o libcohai_core.o

libgfx.a: libgfx.o
	$(AR) rcs libgfx.a libgfx.o

libgfx.o: libgfx.c
	$(CC) $(CFLAGS) libgfx.c -o libgfx.o

libio.a: libio.o
	$(AR) rcs libio.a libio.o

libio.o: libio.c
	$(CC) $(CFLAGS) libio.c -o libio.o

libtext.a: libtext.o
	$(AR) rcs libtext.a libtext.o

libtext.o: libtext.c
	$(CC) $(CFLAGS) libtext.c -o libtext.o

libwin.a: libwin.o
	$(AR) rcs libwin.a libwin.o

libwin.o: libwin.c
	$(CC) $(CFLAGS) libwin.c -o libwin.o

libwidget.a: libwidget.o
	$(AR) rcs libwidget.a libwidget.o

libwidget.o: libwidget.c
	$(CC) $(CFLAGS) libwidget.c -o libwidget.o

libmalloc.a: libmalloc.o
	$(AR) rcs libmalloc.a libmalloc.o

libmalloc.o: libmalloc.c
	$(CC) $(CFLAGS) libmalloc.c -o libmalloc.o

libunet.a: user_net.o
	$(AR) rcs libunet.a user_net.o

user_net.o: user_net.c
	$(CC) $(CFLAGS) user_net.c -o user_net.o

libufs.a: user_fs.o
	$(AR) rcs libufs.a user_fs.o

user_fs.o: user_fs.c
	$(CC) $(CFLAGS) user_fs.c -o user_fs.o

libumedia.a: user_media.o
	$(AR) rcs libumedia.a user_media.o

user_media.o: user_media.c
	$(CC) $(CFLAGS) user_media.c -o user_media.o

libdl.a: libdl.o
	$(AR) rcs libdl.a libdl.o

libdl.o: libdl.c
	$(CC) $(CFLAGS) libdl.c -o libdl.o

clean:
	rm -f *.o *.a libc/*.o
