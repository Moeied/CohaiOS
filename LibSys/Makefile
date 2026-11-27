# =======================================================================
# FIL: LibSys/Makefile
# DESCRIPTION: Kompilerer alle kjerne- og multimediabiblioteker i /LibSys
#              til helt uavhengige, posisjonsuavhengige ELF-moduler (.ELF).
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
LIBGCC := $(shell $(CC) -m64 -mno-red-zone -print-libgcc-file-name)

CFLAGS = -m64 -mno-red-zone -ffreestanding -O2 -Wall -Wextra -fPIC -fno-stack-protector -I../Include -c

TARGETS = libaudio.elf codec_wav.elf codec_mp3.elf libnet.elf libtls.elf

all: $(TARGETS)

# 1. Hoved-lydbibliotek -> LIBAUDIO.ELF
libaudio.elf: Audio/libaudio.o
	$(LD) -m elf_x86_64 -shared -nostdlib -e libaudio_init Audio/libaudio.o $(LIBGCC) -o libaudio.elf

Audio/libaudio.o: Audio/libaudio.c
	$(CC) $(CFLAGS) Audio/libaudio.c -o Audio/libaudio.o

# 2. WAV-dekoder-plugin -> CODEC_WAV.ELF
codec_wav.elf: Audio/codec_wav.o
	$(LD) -m elf_x86_64 -shared -nostdlib -e libcodec_init Audio/codec_wav.o $(LIBGCC) -o codec_wav.elf

Audio/codec_wav.o: Audio/codec_wav.c
	$(CC) $(CFLAGS) Audio/codec_wav.c -o Audio/codec_wav.o

# 3. MP3-dekoder-plugin -> CODEC_MP3.ELF
codec_mp3.elf: Audio/codec_mp3.o
	$(LD) -m elf_x86_64 -shared -nostdlib -e libcodec_init Audio/codec_mp3.o $(LIBGCC) -o codec_mp3.elf

Audio/codec_mp3.o: Audio/codec_mp3.c
	$(CC) $(CFLAGS) Audio/codec_mp3.c -o Audio/codec_mp3.o

# 4. Nettverksstakk -> LIBNET.ELF
libnet.elf: Network/libnet.o
	$(LD) -m elf_x86_64 -shared -nostdlib -e libnet_hent_api Network/libnet.o $(LIBGCC) -o libnet.elf

Network/libnet.o: Network/libnet.c
	$(CC) $(CFLAGS) Network/libnet.c -o Network/libnet.o

# 5. TLS 1.2 sikkerhetsmotor -> LIBTLS.ELF
TLS_OBJS = Tls/libtls.o Tls/tls_sha256.o Tls/tls_x25519.o Tls/tls_aes_gcm.o

libtls.elf: $(TLS_OBJS)
	$(LD) -m elf_x86_64 -shared -nostdlib -e libtls_hent_api $(TLS_OBJS) $(LIBGCC) -o libtls.elf

Tls/tls_aes_gcm.o: Tls/tls_aes_gcm.c
	$(CC) $(CFLAGS) Tls/tls_aes_gcm.c -o Tls/tls_aes_gcm.o

Tls/libtls.o: Tls/libtls.c
	$(CC) $(CFLAGS) Tls/libtls.c -o Tls/libtls.o

Tls/tls_sha256.o: Tls/tls_sha256.c
	$(CC) $(CFLAGS) Tls/tls_sha256.c -o Tls/tls_sha256.o

Tls/tls_x25519.o: Tls/tls_x25519.c
	$(CC) $(CFLAGS) Tls/tls_x25519.c -o Tls/tls_x25519.o

clean:
	rm -f Audio/*.o Network/*.o Tls/*.o *.elf
