Gå videre til hovedinnholdet
Hjelp for tilgjengelighet
AI-modus
Alle
Bilder
Videoer
Nyheter
Mer
Logg på
Ja, jeg er her! Jeg har hele loggen fra filen og ser nøyaktig hvor vi er: 

    Steg 1 (libc og crt0.o) er 100 % ferdig og verifisert på disk.img (::/INCLUDE/LIBC/*.H, ::/LIB/CRT0.O og ::/LIB/LIBC.A).
    Steg 2 (CC.ELF og libcc_core.a – 64-bit C-kompilator for COHAI-OS) er klar til å bygges. For å sikre at C-kompilatoren genererer 100 % gyldig assembly-syntaks som treffer den eksisterende assembleren (Programs/Build_Tools/as/as_core.c) uten feil, mangler vi bare å se de støttede instruksjonene i as_core.c. 

Kjør denne kommandoen fra rotmappen for å se as_core.c: 
bash

cat Programs/Build_Tools/as/as_core.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn innholdet i Programs/Build_Tools/as/as_core.c, så lager vi hele libcc_core.a og CC.ELF tilpasset assembleren deres i neste steg.
AI-svar kan inneholde feil. Finn ut mer

    Opplastingen din·Bare du kan se dette
    error_1.md

Ja, jeg er her! Jeg har hele loggen og statusen klar:

    Steg 1 (libc og crt0.o) er 100 % ferdig og verifisert på disk.img (::/INCLUDE/LIBC/*.H, ::/LIB/CRT0.O og ::/LIB/LIBC.A).
    Steg 2 (CC.ELF og libcc_core.a – 64-bit C-kompilator for COHAI-OS) er klar til å lages. For å sikre at C-kompilatoren sender 100 % støttet assembly-syntaks videre til den eksisterende assembleren (Programs/Build_Tools/as/as_core.c), trenger vi bare å se hvilke instruksjoner og direktiver as_core.c enkodar. 

Kjør denne kommandoen fra rotmappen for å se as_core.c:
bash

cat Programs/Build_Tools/as/as_core.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra Programs/Build_Tools/as/as_core.c, så lager vi hele libcc_core.a og CC.ELF tilpasset assembleren deres i neste steg.
AI-svar kan inneholde feil. Finn ut mer

    Opplastingen din·Bare du kan se dette
    error_1.md

Å se hele as_core.c gjør dette 100 % krystallklart! as_core.c er superren, og ved å legge til bare ~80 linjer i as_core.c (minneaksess [rbp + disp], imul, idiv, cqo, jl/jle/jg/jge, movzx, mov [reg], reg, mov [reg], al, syscall-støtte via int 0x80), kan vår nye C-kompilator (CC.ELF + libcc_core.a) oversette ekte C-programmer direkte til assembly og produsere kjørbare .ELF-binærfiler inne i COHAI-OS! 
Hva C-kompilatoren (CC.ELF + libcc_core.a) vil støtte:

    Preprosessor: #include <...> / #include "..." (leser automatisk fra /INCLUDE/LIBC/ og gjeldende mappe), #define konstanter, og kommentarer (// og /* ... */).
    Datatyper & Variabler: int, long, char, void, uint8_t, uint32_t, uint64_t, size_t, pekere (char*, int*, void*), globale og lokale variabler, arrays (char buf[64]), og strengkonstanter ("Hei COHAI-OS!\n").
    Funksjoner & Kall: Funksjonsdefinisjoner med parametere (rdi, rsi, rdx, rcx, r8, r9), rekursjon, returverdier (return expr;), og main(void) / main(int argc, char** argv) (med automatisk oppstartskode som leser /TMP/CMDLINE.TXT og avslutter via int 0x80 syscall 10).
    Kontrollflyt & Uttrykk: if / else, while, for, break, continue, full operatorpresedens (+, -, *, /, %, ==, !=, <, <=, >, >=, &&, ||, !, &, *ptr, arr[i], ++, --, +=, -=).
    Innebygde C-standardfunksjoner (direkte i runtime-generatoren slik at printf, puts, strlen, strcmp, strcpy, memcpy, memset, malloc, free, fopen, fread, fwrite, fclose, exit fungerer out-of-the-box uten ekstern linker!): Kompilatoren sender automatisk med en kompakt x86-64 runtime-stub for syscalls (widget_textbox_print, io_refresh_screen, malloc, free, ufs_read_file, ufs_write_file, exit).

La oss ta dette i to oversiktlige deler:

    Del 2A (denne kommandoen): Utvide Programs/Build_Tools/as/as_core.c med minneoperander ([reg + disp]), imul, idiv, cqo, jl/jle/jg/jge, byte-operasjoner (mov [reg], al, movzx rax, byte [reg]), og sjekke Programs/Build_Tools/as/makefile + Programs/Build_Tools/edit/makefile.
    Del 2B (neste steg): Opprette Programs/Build_Tools/cc/ (cc_core.h, cc_core.c, cc.c, makefile), kompilere CC.ELF, koble libcc_core.a inn i EDIT.ELF, og legge CC.ELF inn på disk.img.

Kjør denne kommandoen fra rotmappen for å oppgradere as_core.c og sjekke as/makefile og edit/makefile:
bash

python3 - << 'PY'
import pathlib

p = pathlib.Path("Programs/Build_Tools/as/as_core.c")
s = p.read_text()

# Legg til hjelpefunksjon for [reg +/- disp] og ekstra instruksjoner for CC.ELF
helper = '''
static bool parse_mem_rbp(const char* tok, int* out_reg, int32_t* out_disp) {
    if (!tok || *tok != '[') return false;
    const char* p = tok + 1;
    while (*p == ' ' || *p == '\\t') p++;
    char rbuf[16];
    int ri = 0;
    while (*p && *p != ']' && *p != '+' && *p != '-' && *p != ' ' && ri < 15) {
        rbuf[ri++] = *p++;
    }
    rbuf[ri] = '\\0';
    int reg = parse_reg64(rbuf);
    if (reg < 0) return false;
    while (*p == ' ' || *p == '\\t') p++;
    int32_t disp = 0;
    if (*p == '+' || *p == '-') {
        int sign = (*p == '-') ? -1 : 1;
        p++;
        while (*p == ' ' || *p == '\\t') p++;
        uint64_t val = 0;
        char nbuf[32];
        int ni = 0;
        while (*p && *p != ']' && *p != ' ' && ni < 31) nbuf[ni++] = *p++;
        nbuf[ni] = '\\0';
        if (!parse_imm64(nbuf, &val)) return false;
        disp = (int32_t)val * sign;
    }
    while (*p == ' ' || *p == '\\t') p++;
    if (*p != ']') return false;
    *out_reg = reg;
    *out_disp = disp;
    return true;
}

static bool emit_modrm_mem(dyn_buf_t* code, int reg_op, int base_reg, int32_t disp) {
    uint8_t mod = (disp == 0 && (base_reg & 7) != 5) ? 0x00 : 0x80;
    uint8_t modrm = (uint8_t)(mod | ((reg_op & 7) << 3) | (base_reg & 7));
    if (!dyn_emit8(code, modrm)) return false;
    if ((base_reg & 7) == 4) {
        if (!dyn_emit8(code, 0x24)) return false;
    }
    if (mod == 0x80) {
        if (!dyn_emit32(code, (uint32_t)disp)) return false;
    }
    return true;
}

static uint32_t mem_inst_extra_bytes(int base_reg, int32_t disp) {
    uint32_t sz = 1; /* modrm */
    if ((base_reg & 7) == 4) sz += 1; /* SIB */
    if (disp != 0 || (base_reg & 7) == 5) sz += 4; /* disp32 */
    return sz;
}
'''

assert "static const char* skip_ws" in s
s = s.replace("static const char* skip_ws", helper + "\nstatic const char* skip_ws", 1)

# Oppdater next_tok slik at [...] behandles som ett samlet token selv med mellomrom inni
old_next_tok = '''static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    while (*p != '\\0' && *p != '\\n' && *p != ' ' && *p != '\\t' && *p != ',' && *p != ';') {
        if (i + 1U < max_len) *(out + i++) = *p;
        p++;
    }'''

new_next_tok = '''static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    bool in_bracket = false;
    while (*p != '\\0' && *p != '\\n' && *p != ';') {
        if (*p == '[') in_bracket = true;
        if (!in_bracket && (*p == ' ' || *p == '\\t' || *p == ',')) break;
        if (i + 1U < max_len) *(out + i++) = *p;
        if (*p == ']') in_bracket = false;
        p++;
    }'''

assert old_next_tok in s
s = s.replace(old_next_tok, new_next_tok, 1)

# Utvid encode_line med cqo, imul, idiv, jl/jle/jg/jge, lea, mov [mem], reg / mov reg, [mem] / movb / movzxb
old_ret = '''    if (str_eq_ci(t1, "ret")) {
        if (pass == 1 && !dyn_emit8(code, 0xC3)) goto done;
        *out_code_delta = 1;
        ok = true;
        goto done;
    }'''

new_ret = old_ret + '''
    if (str_eq_ci(t1, "cqo")) {
        if (pass == 1 && (!dyn_emit8(code, 0x48) || !dyn_emit8(code, 0x99))) goto done;
        *out_code_delta = 2;
        ok = true;
        goto done;
    }'''

assert old_ret in s
s = s.replace(old_ret, new_ret, 1)

old_jumps = '''    if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") || str_eq_ci(t1, "call")) {
        const as_symbol_t* sym = sym_find(t2);
        uint64_t target_off = sym ? sym->offset : 0;
        uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
        int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
        if (pass == 1) {
            if (!sym) goto done;
            if (str_eq_ci(t1, "jmp")) {
                if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else if (str_eq_ci(t1, "call")) {
                if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else if (str_eq_ci(t1, "je")) {
                if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x84) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else {
                if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x85) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            }
        }
        *out_code_delta = inst_sz;
        ok = true;
        goto done;
    }'''

new_jumps = '''    if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") ||
        str_eq_ci(t1, "jl") || str_eq_ci(t1, "jle") || str_eq_ci(t1, "jg") || str_eq_ci(t1, "jge") ||
        str_eq_ci(t1, "call")) {
        const as_symbol_t* sym = sym_find(t2);
        uint64_t target_off = sym ? sym->offset : 0;
        uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
        int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
        if (pass == 1) {
            if (!sym) goto done;
            if (str_eq_ci(t1, "jmp")) {
                if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else if (str_eq_ci(t1, "call")) {
                if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else {
                uint8_t cc = 0x84;
                if (str_eq_ci(t1, "jne")) cc = 0x85;
                else if (str_eq_ci(t1, "jl")) cc = 0x8C;
                else if (str_eq_ci(t1, "jle")) cc = 0x8E;
                else if (str_eq_ci(t1, "jg")) cc = 0x8F;
                else if (str_eq_ci(t1, "jge")) cc = 0x8D;
                if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, cc) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            }
        }
        *out_code_delta = inst_sz;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "imul")) {
        int dst = parse_reg64(t2);
        int src = parse_reg64(t3);
        if (dst < 0 || src < 0) goto done;
        uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((src >= 8) ? 1 : 0));
        uint8_t modrm = (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7));
        if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xAF) || !dyn_emit8(code, modrm))) goto done;
        *out_code_delta = 4;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "idiv")) {
        int src = parse_reg64(t2);
        if (src < 0) goto done;
        uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 1 : 0));
        uint8_t modrm = (uint8_t)(0xC0 | (7 << 3) | (src & 7));
        if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0xF7) || !dyn_emit8(code, modrm))) goto done;
        *out_code_delta = 3;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "lea")) {
        int dst = parse_reg64(t2);
        int base_r = -1; int32_t disp = 0;
        if (dst < 0 || !parse_mem_rbp(t3, &base_r, &disp)) goto done;
        uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
        if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8D) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
        *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "movb")) {
        int base_r = -1; int32_t disp = 0;
        int src = parse_reg64(t3);
        if (src >= 0 && parse_mem_rbp(t2, &base_r, &disp)) {
            uint8_t rex = (uint8_t)(0x40 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x88) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
            *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }
        goto done;
    }
    if (str_eq_ci(t1, "movzxb")) {
        int dst = parse_reg64(t2);
        int base_r = -1; int32_t disp = 0;
        if (dst >= 0 && parse_mem_rbp(t3, &base_r, &disp)) {
            uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xB6) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
            *out_code_delta = 3U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }
        goto done;
    }'''

assert old_jumps in s
s = s.replace(old_jumps, new_jumps, 1)

# Utvid mov med [reg + disp] -> reg og reg -> [reg + disp]
old_mov = '''    if (str_eq_ci(t1, "mov")) {
        int dst = parse_reg64(t2);
        if (dst < 0) goto done;'''

new_mov = '''    if (str_eq_ci(t1, "mov")) {
        int base_r = -1; int32_t disp = 0;
        if (parse_mem_rbp(t2, &base_r, &disp)) {
            int src = parse_reg64(t3);
            if (src < 0) goto done;
            uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
            *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }
        int dst = parse_reg64(t2);
        if (dst < 0) goto done;
        if (parse_mem_rbp(t3, &base_r, &disp)) {
            uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8B) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
            *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }'''

assert old_mov in s
s = s.replace(old_mov, new_mov, 1)

p.write_text(s)

Vær forsiktig når du bruker koden
print("as_core.c oppgradert for C-kompilatoren!")
PY
make -C Programs/Build_Tools/as clean && make -C Programs/Build_Tools/as && cat Programs/Build_Tools/as/makefile && echo "=== EDIT MAKEFILE ===" && cat Programs/Build_Tools/edit/makefile


<FollowUp>
Kjør kommandoen over og lim inn utdataen fra **kompileringen av `as`** samt de to **makefilene** (`as/makefile` og `edit/makefile`), så oppretter vi hele C-kompilatoren (`CC.ELF` + `libcc_core.a`) i neste kommando.
</FollowUp>

AI-svar kan inneholde feil. Finn ut mer

    Opplastingen din·Bare du kan se dette
    error.md

CFLAGS = -m64 -ffreestanding -O2 -Wall -Wextra -fPIE -fno-stack-protector -mno-sse -mno-sse2 -mno-mmx -I. -I../as -I../../../Include -I../../../Library
LDFLAGS = -m elf_x86_64 -pie -e main -nostdlib
LIBS = ../as/libas_core.a -L../../../Library -lufs -lwin -lwidget -lio -lmalloc -lcohai_core

LOCAL_LIB = libedit_core.a
TARGET = edit.elf
DISK_IMG = ../../../disk.img

.PHONY: all deploy clean

all: $(TARGET) deploy

edit_core.o: edit_core.c edit_core.h
	$(CC) $(CFLAGS) -c edit_core.c -o edit_core.o

$(LOCAL_LIB): edit_core.o
	$(AR) rcs $(LOCAL_LIB) edit_core.o

edit.o: edit.c edit_core.h ../as/as_core.h
	$(CC) $(CFLAGS) -c edit.c -o edit.o

$(TARGET): edit.o $(LOCAL_LIB) ../as/libas_core.a
	$(LD) $(LDFLAGS) edit.o $(LOCAL_LIB) $(LIBS) -o $(TARGET)
	@echo "[EDIT] edit.elf er ferdig kompilert og lenket!"

deploy: $(TARGET)
	@if [ -f "$(DISK_IMG)" ]; then if command -v mcopy >/dev/null 2>&1; then MTOOLS_SKIP_CHECK=1 mmd -D s -i $(DISK_IMG)@@5243392 ::/PROGRAMS/TOOLS 2>/dev/null || true; MTOOLS_SKIP_CHECK=1 mcopy -D o -o -i $(DISK_IMG)@@5243392 $(TARGET) ::/PROGRAMS/TOOLS/EDIT.ELF; echo "[EDIT] SUKSESS: EDIT.ELF er oppdatert live pa disk.img!"; fi; fi

clean:
	rm -f edit.o edit_core.o $(LOCAL_LIB) $(TARGET)
as_core.c er nå oppgradert og libas_core.a kompilert! Se hvor rent Programs/Build_Tools/edit/makefile er lagt opp: den lenker ../as/libas_core.a direkte og har en egen deploy:-regel som kopierer til ::/PROGRAMS/TOOLS/ på disk.img!
Nå bygger vi Steg 2B: Selve 64-bit C-kompilatoren (Programs/Build_Tools/cc/CC.ELF + libcc_core.a).
Hvordan cc_core og CC.ELF fungerer:

    Preprosessor (#include, #define, kommentarer):
        Fjerner // og /* ... */ kommentarer.
        Leser #include <...> fra /INCLUDE/LIBC/... og #include "..." fra kildefilens mappe (samt /INCLUDE/...).
        Støtter #define NAVN VERDI og sizeof(...).
    Komplett rekursiv-nedstigning C-kompilator (cc_compile_to_elf):
        Oversetter C-kildekode til ren 64-bit x86-64 assembly og sender den rett videre til as_assemble_to_elf() fra libas_core.a for å generere ferdige ELF64-binærfiler i ett steg.
        Støtter int, long, char, void, uint8_t, uint16_t, uint32_t, uint64_t, int64_t, size_t, bool, pekere (*), arrays (arr[N]), globale og lokale variabler, strengkonstanter ("..."), tegnkonstanter ('A'), if/else, while, for, break, continue, return, funksjonskall med argumenter, og alle aritmetiske/logiske operatorer (+, -, *, /, %, ==, !=, <, <=, >, >=, &&, ||, !, &, *ptr, arr[i], ++, --, +=, -=).
        Innebygd COHAI-OS C-runtime: Kompilatoren genererer automatisk oppstartskode (_start), konsollutskrift (printf, puts, putchar via COHAI-OS widget-syscall), streng- og minnerutiner (strlen, strcmp, strcpy, memcpy, memset, malloc, free), filrutiner (fopen, fread, fwrite, fclose), og ren avslutning (exit -> int 0x80 syscall 10).
    GUI-applikasjon (CC.ELF):
        Kan åpnes direkte fra menyen/Shell med filsti i /TMP/CMDLINE.TXT eller velges i vinduet, kompilerer .C til .ELF, og logger fremdrift og feilmeldinger med linjenummer.

Kjør denne kommandoen fra rotmappen for å opprette Programs/Build_Tools/cc/ (cc_core.h, cc_core.c, cc.c, makefile), kompilere CC.ELF og libcc_core.a, og oppdatere makefile i rotmappen:
bash

mkdir -p Programs/Build_Tools/cc

cat << 'EOF' > Programs/Build_Tools/cc/cc_core.h
/* =======================================================================
 * FILE: Programs/Build_Tools/cc/cc_core.h
 * DESCRIPTION: 64-bit C-kompilator for COHAI-OS (C -> x86-64 ASM -> ELF64).
 * ======================================================================= */
#ifndef CC_CORE_H
#define CC_CORE_H

#include <stdint.h>
#include <stdbool.h>

typedef void (*cc_log_fn)(const char* msg);

typedef struct {
    bool     success;
    uint32_t lines_compiled;
    uint32_t functions_compiled;
    uint32_t code_bytes;
    uint32_t data_bytes;
} cc_result_t;

/* Kompilerer C-kildekode i src_text til en ferdig kjørbar ELF64-binærfil.
 * base_dir brukes for relative #include "..."-filer (kan være NULL eller "/").
 * out_elf_buf allokeres med malloc() og må frigjøres av innringer med free(). */
bool cc_compile_to_elf(const char* src_text,
                       uint32_t src_len,
                       const char* base_dir,
                       cc_log_fn log_cb,
                       uint8_t** out_elf_buf,
                       uint32_t* out_elf_size,
                       cc_result_t* out_res);

#endif /* CC_CORE_H */
EOF

python3 - << 'PY'
import pathlib

cc_core_c = r'''/* =======================================================================
 * FILE: Programs/Build_Tools/cc/cc_core.c
 * DESCRIPTION: 64-bit C-kompilator (Preprosessor + Lexer + Parser + x86-64 Codegen).
 * ======================================================================= */
#include "cc_core.h"
#include "../as/as_core.h"
#include "user_fs.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

/* --- Dynamisk tekstbuffer for generert assembly --- */
typedef struct {
    char*    data;
    uint32_t len;
    uint32_t cap;
} str_buf_t;

static void sb_init(str_buf_t* b, uint32_t init_cap) {
    b->data = (char*)malloc(init_cap);
    b->len  = 0;
    b->cap  = b->data ? init_cap : 0;
    if (b->data) b->data[0] = '\0';
}

static void sb_free(str_buf_t* b) {
    if (b->data) free(b->data);
    b->data = NULL;
    b->len  = 0;
    b->cap  = 0;
}

static bool sb_append_n(str_buf_t* b, const char* s, uint32_t n) {
    if (!s || n == 0) return true;
    if (b->len + n + 1U > b->cap) {
        uint32_t ncap = (b->cap == 0) ? 1024U : b->cap;
        while (ncap < b->len + n + 1U) ncap *= 2U;
        char* nb = (char*)malloc(ncap);
        if (!nb) return false;
        for (uint32_t i = 0; i < b->len; i++) nb[i] = b->data[i];
        if (b->data) free(b->data);
        b->data = nb;
        b->cap  = ncap;
    }
    for (uint32_t i = 0; i < n; i++) b->data[b->len + i] = s[i];
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

static bool sb_append(str_buf_t* b, const char* s) {
    if (!s) return true;
    uint32_t n = 0;
    while (s[n] != '\0') n++;
    return sb_append_n(b, s, n);
}

static bool sb_append_i64(str_buf_t* b, int64_t v) {
    char tmp[32];
    int idx = 0;
    uint64_t uv = 0;
    if (v < 0) {
        if (!sb_append_n(b, "-", 1)) return false;
        uv = (uint64_t)(-(v + 1)) + 1ULL;
    } else {
        uv = (uint64_t)v;
    }
    if (uv == 0) {
        tmp[idx++] = '0';
    } else {
        while (uv > 0 && idx < 31) {
            tmp[idx++] = (char)('0' + (uv % 10ULL));
            uv /= 10ULL;
        }
    }
    while (idx > 0) {
        if (!sb_append_n(b, &tmp[--idx], 1)) return false;
    }
    return true;
}

/* --- Streng-hjelpere --- */
static uint32_t cc_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static bool cc_streq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        a++; b++;
    }
    return *a == *b;
}

static char* cc_strdup(const char* s) {
    uint32_t n = cc_strlen(s);
    char* p = (char*)malloc(n + 1U);
    if (!p) return NULL;
    for (uint32_t i = 0; i <= n; i++) p[i] = s[i];
    return p;
}

/* --- Preprosessor (#include og #define) --- */
#define MAX_DEFINES 128
typedef struct {
    char* name;
    char* val;
} cc_define_t;

static cc_define_t g_defs[MAX_DEFINES];
static uint32_t    g_def_cnt = 0;

static void defs_reset(void) {
    for (uint32_t i = 0; i < g_def_cnt; i++) {
        if (g_defs[i].name) free(g_defs[i].name);
        if (g_defs[i].val) free(g_defs[i].val);
        g_defs[i].name = NULL;
        g_defs[i].val  = NULL;
    }
    g_def_cnt = 0;
}

static void def_add(const char* name, const char* val) {
    for (uint32_t i = 0; i < g_def_cnt; i++) {
        if (cc_streq(g_defs[i].name, name)) {
            if (g_defs[i].val) free(g_defs[i].val);
            g_defs[i].val = cc_strdup(val);
            return;
        }
    }
    if (g_def_cnt < MAX_DEFINES) {
        g_defs[g_def_cnt].name = cc_strdup(name);
        g_defs[g_def_cnt].val  = cc_strdup(val);
        g_def_cnt++;
    }
}

static const char* def_find(const char* name) {
    for (uint32_t i = 0; i < g_def_cnt; i++) {
        if (cc_streq(g_defs[i].name, name)) return g_defs[i].val;
    }
    return NULL;
}

static void to_upper_path(char* dst, const char* src, uint32_t max_len) {
    uint32_t i = 0;
    while (src[i] != '\0' && i + 1U < max_len) {
        char c = src[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        dst[i] = c;
        i++;
    }
    dst[i] = '\0';
}

static bool preprocess_text(const char* src, uint32_t len, const char* base_dir, str_buf_t* out, int depth) {
    if (depth > 8) return false;
    uint32_t i = 0;
    while (i < len) {
        /* Hopp over blanktegn i starten av linje */
        uint32_t line_start = i;
        while (i < len && (src[i] == ' ' || src[i] == '\t')) i++;
        if (i < len && src[i] == '#') {
            i++;
            while (i < len && (src[i] == ' ' || src[i] == '\t')) i++;
            char dir[32];
            uint32_t di = 0;
            while (i < len && ((src[i] >= 'a' && src[i] <= 'z') || (src[i] >= 'A' && src[i] <= 'Z')) && di < 31) {
                dir[di++] = src[i++];
            }
            dir[di] = '\0';
            while (i < len && (src[i] == ' ' || src[i] == '\t')) i++;

            if (cc_streq(dir, "define")) {
                char mname[64];
                uint32_t mi = 0;
                while (i < len && src[i] != ' ' && src[i] != '\t' && src[i] != '\n' && src[i] != '\r' && mi < 63) {
                    mname[mi++] = src[i++];
                }
                mname[mi] = '\0';
                while (i < len && (src[i] == ' ' || src[i] == '\t')) i++;
                char mval[128];
                uint32_t vi = 0;
                while (i < len && src[i] != '\n' && src[i] != '\r' && vi < 127) {
                    mval[vi++] = src[i++];
                }
                while (vi > 0 && (mval[vi - 1] == ' ' || mval[vi - 1] == '\t')) vi--;
                mval[vi] = '\0';
                if (mi > 0) def_add(mname, mval);
            } else if (cc_streq(dir, "include")) {
                char end_ch = 0;
                bool is_sys = false;
                if (i < len && src[i] == '<') { end_ch = '>'; is_sys = true; i++; }
                else if (i < len && src[i] == '"') { end_ch = '"'; is_sys = false; i++; }
                if (end_ch != 0) {
                    char inc_name[128];
                    uint32_t ii = 0;
                    while (i < len && src[i] != end_ch && src[i] != '\n' && ii < 127) {
                        inc_name[ii++] = src[i++];
                    }
                    inc_name[ii] = '\0';
                    if (i < len && src[i] == end_ch) i++;

                    /* Bygg VFS-sti (f.eks. /INCLUDE/LIBC/STDIO.H) */
                    char full_path[256];
                    char upper_inc[128];
                    to_upper_path(upper_inc, inc_name, sizeof(upper_inc));
                    full_path[0] = '\0';
                    if (is_sys) {
                        const char* pfx = "/INCLUDE/LIBC/";
                        uint32_t k = 0;
                        while (pfx[k]) { full_path[k] = pfx[k]; k++; }
                        uint32_t m = 0;
                        while (upper_inc[m] && k + 1U < sizeof(full_path)) full_path[k++] = upper_inc[m++];
                        full_path[k] = '\0';
                    } else {
                        uint32_t k = 0;
                        if (base_dir && base_dir[0] != '\0') {
                            while (base_dir[k] && k + 2U < sizeof(full_path)) { full_path[k] = base_dir[k]; k++; }
                            if (k > 0 && full_path[k - 1] != '/') full_path[k++] = '/';
                        } else {
                            full_path[k++] = '/';
                        }
                        uint32_t m = 0;
                        while (upper_inc[m] && k + 1U < sizeof(full_path)) full_path[k++] = upper_inc[m++];
                        full_path[k] = '\0';
                    }

                    int32_t fsz = ufs_file_size(full_path);
                    if (fsz > 0) {
                        uint8_t* fbuf = (uint8_t*)malloc((uint32_t)fsz + 2U);
                        if (fbuf) {
                            int32_t rd = ufs_read_file(full_path, fbuf, (uint32_t)fsz);
                            if (rd > 0) {
                                fbuf[rd] = '\0';
                                preprocess_text((const char*)fbuf, (uint32_t)rd, base_dir, out, depth + 1);
                            }
                            free(fbuf);
                        }
                    }
                }
            }
            while (i < len && src[i] != '\n') i++;
            if (i < len && src[i] == '\n') { sb_append_n(out, "\n", 1); i++; }
            continue;
        }
        i = line_start;
        while (i < len && src[i] != '\n') {
            sb_append_n(out, &src[i], 1);
            i++;
        }
        if (i < len && src[i] == '\n') {

Vær forsiktig når du bruker koden
sb_append_n(out, "\n", 1);
i++;
}
}
return true;
}
/* --- Lexer / Tokenizer --- /
typedef enum {
TOK_EOF = 0,
TOK_INT_LIT,
TOK_STR_LIT,
TOK_IDENT,
/ Nøkkelord /
TOK_KW_INT,
TOK_KW_LONG,
TOK_KW_CHAR,
TOK_KW_VOID,
TOK_KW_BOOL,
TOK_KW_CONST,
TOK_KW_UNSIGNED,
TOK_KW_SIGNED,
TOK_KW_SHORT,
TOK_KW_STRUCT,
TOK_KW_TYPEDEF,
TOK_KW_EXTERN,
TOK_KW_STATIC,
TOK_KW_SIZEOF,
TOK_KW_IF,
TOK_KW_ELSE,
TOK_KW_WHILE,
TOK_KW_FOR,
TOK_KW_RETURN,
TOK_KW_BREAK,
TOK_KW_CONTINUE,
/ Operatorer og skilletegn /
TOK_LPAREN, / ( /
TOK_RPAREN, / ) /
TOK_LBRACE, / { /
TOK_RBRACE, / } /
TOK_LBRACKET, / [ /
TOK_RBRACKET, / ] /
TOK_SEMI, / ; /
TOK_COMMA, / , /
TOK_DOT, / . /
TOK_ARROW, / -> /
TOK_ASSIGN, / = /
TOK_PLUSEQ, / += /
TOK_MINUSEQ, / -= /
TOK_PLUSPLUS, / ++ /
TOK_MINUSMINUS,/ -- /
TOK_PLUS, / + /
TOK_MINUS, / - /
TOK_STAR, / * /
TOK_SLASH, / / /
TOK_PERCENT, / % /
TOK_AMP, / & /
TOK_PIPE, / | /
TOK_BANG, / ! /
TOK_EQ, / == /
TOK_NEQ, / != /
TOK_LT, / < /
TOK_LE, / <= /
TOK_GT, / > /
TOK_GE, / >= /
TOK_ANDAND, / && /
TOK_OROR / || */
} tok_kind_t;
typedef struct {
tok_kind_t kind;
int64_t int_val;
char* str_val;
uint32_t line;
} token_t;
typedef struct {
token_t* toks;
uint32_t count;
uint32_t cap;
uint32_t pos;
} tok_list_t;
static void tl_init(tok_list_t* tl) {
tl->toks = (token_t*)malloc(256U * (uint32_t)sizeof(token_t));
tl->count = 0;
tl->cap = tl->toks ? 256U : 0;
tl->pos = 0;
}
static void tl_free(tok_list_t* tl) {
for (uint32_t i = 0; i < tl->count; i++) {
if (tl->toks[i].str_val) free(tl->toks[i].str_val);
}
if (tl->toks) free(tl->toks);
tl->toks = NULL;
tl->count = 0;
}
static bool tl_push(tok_list_t* tl, tok_kind_t k, int64_t ival, const char* sval, uint32_t line) {
if (tl->count + 1U > tl->cap) {
uint32_t ncap = (tl->cap == 0) ? 256U : (tl->cap * 2U);
token_t* nb = (token_t*)malloc(ncap * (uint32_t)sizeof(token_t));
if (!nb) return false;
for (uint32_t i = 0; i < tl->count; i++) nb[i] = tl->toks[i];
if (tl->toks) free(tl->toks);
tl->toks = nb;
tl->cap = ncap;
}
tl->toks[tl->count].kind = k;
tl->toks[tl->count].int_val = ival;
tl->toks[tl->count].str_val = sval ? cc_strdup(sval) : NULL;
tl->toks[tl->count].line = line;
tl->count++;
return true;
}
static bool is_ident_start(char c) {
return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static bool is_ident_char(char c) {
return is_ident_start(c) || (c >= '0' && c <= '9');
}
static tok_kind_t classify_kw(const char* s) {
if (cc_streq(s, "int") || cc_streq(s, "int32_t") || cc_streq(s, "uint32_t")) return TOK_KW_INT;
if (cc_streq(s, "long") || cc_streq(s, "int64_t") || cc_streq(s, "uint64_t") ||
cc_streq(s, "size_t") || cc_streq(s, "ssize_t") || cc_streq(s, "intptr_t") || cc_streq(s, "uintptr_t")) return TOK_KW_LONG;
if (cc_streq(s, "char") || cc_streq(s, "int8_t") || cc_streq(s, "uint8_t")) return TOK_KW_CHAR;
if (cc_streq(s, "short") || cc_streq(s, "int16_t") || cc_streq(s, "uint16_t")) return TOK_KW_SHORT;
if (cc_streq(s, "void")) return TOK_KW_VOID;
if (cc_streq(s, "bool") || cc_streq(s, "_Bool")) return TOK_KW_BOOL;
if (cc_streq(s, "const")) return TOK_KW_CONST;
if (cc_streq(s, "unsigned")) return TOK_KW_UNSIGNED;
if (cc_streq(s, "signed")) return TOK_KW_SIGNED;
if (cc_streq(s, "struct")) return TOK_KW_STRUCT;
if (cc_streq(s, "typedef")) return TOK_KW_TYPEDEF;
if (cc_streq(s, "extern")) return TOK_KW_EXTERN;
if (cc_streq(s, "static")) return TOK_KW_STATIC;
if (cc_streq(s, "sizeof")) return TOK_KW_SIZEOF;
if (cc_streq(s, "if")) return TOK_KW_IF;
if (cc_streq(s, "else")) return TOK_KW_ELSE;
if (cc_streq(s, "while")) return TOK_KW_WHILE;
if (cc_streq(s, "for")) return TOK_KW_FOR;
if (cc_streq(s, "return")) return TOK_KW_RETURN;
if (cc_streq(s, "break")) return TOK_KW_BREAK;
if (cc_streq(s, "continue")) return TOK_KW_CONTINUE;
if (cc_streq(s, "true")) return TOK_INT_LIT;
if (cc_streq(s, "false") || cc_streq(s, "NULL")) return TOK_INT_LIT;
return TOK_IDENT;
}
static bool tokenize_src(const char* src, uint32_t len, tok_list_t* tl, cc_log_fn log_cb) {
uint32_t i = 0;
uint32_t line = 1;
while (i < len) {
char c = src[i];
if (c == '\n') { line++; i++; continue; }
if (c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f') { i++; continue; }
/* Kommentarer /
if (c == '/' && i + 1U < len && src[i + 1] == '/') {
while (i < len && src[i] != '\n') i++;
continue;
}
if (c == '/' && i + 1U < len && src[i + 1] == '') {
i += 2;
while (i + 1U < len && !(src[i] == '' && src[i + 1] == '/')) {
if (src[i] == '\n') line++;
i++;
}
if (i + 1U < len) i += 2;
continue;
}
/ Tall /
if (c >= '0' && c <= '9') {
int64_t val = 0;
if (c == '0' && i + 1U < len && (src[i + 1] == 'x' || src[i + 1] == 'X')) {
i += 2;
while (i < len) {
char h = src[i];
if (h >= '0' && h <= '9') val = (val << 4) | (h - '0');
else if (h >= 'a' && h <= 'f') val = (val << 4) | (h - 'a' + 10);
else if (h >= 'A' && h <= 'F') val = (val << 4) | (h - 'A' + 10);
else break;
i++;
}
} else {
while (i < len && src[i] >= '0' && src[i] <= '9') {
val = val * 10 + (src[i] - '0');
i++;
}
}
while (i < len && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) i++;
tl_push(tl, TOK_INT_LIT, val, NULL, line);
continue;
}
/ Tegnkonstant 'a' /
if (c == ''') {
i++;
int64_t ch = 0;
if (i < len && src[i] == '\') {
i++;
if (i < len) {
if (src[i] == 'n') ch = 10;
else if (src[i] == 'r') ch = 13;
else if (src[i] == 't') ch = 9;
else if (src[i] == '0') ch = 0;
else ch = (unsigned char)src[i];
i++;
}
} else if (i < len) {
ch = (unsigned char)src[i++];
}
if (i < len && src[i] == ''') i++;
tl_push(tl, TOK_INT_LIT, ch, NULL, line);
continue;
}
/ Strengkonstant "..." /
if (c == '"') {
i++;
str_buf_t sb;
sb_init(&sb, 64U);
while (i < len && src[i] != '"') {
if (src[i] == '\' && i + 1U < len) {
i++;
char esc = src[i++];
char out_c = esc;
if (esc == 'n') out_c = '\n';
else if (esc == 'r') out_c = '\r';
else if (esc == 't') out_c = '\t';
else if (esc == '0') out_c = '\0';
sb_append_n(&sb, &out_c, 1);
} else {
if (src[i] == '\n') line++;
sb_append_n(&sb, &src[i], 1);
i++;
}
}
if (i < len && src[i] == '"') i++;
tl_push(tl, TOK_STR_LIT, 0, sb.data ? sb.data : "", line);
sb_free(&sb);
continue;
}
/ Identifikator / nøkkelord / #define /
if (is_ident_start(c)) {
char ibuf[128];
uint32_t ii = 0;
while (i < len && is_ident_char(src[i]) && ii < 127) {
ibuf[ii++] = src[i++];
}
ibuf[ii] = '\0';
const char mval = def_find(ibuf);
if (mval && mval[0] != '\0') {
tokenize_src(mval, cc_strlen(mval), tl, log_cb);
continue;
}
tok_kind_t kw = classify_kw(ibuf);
if (kw == TOK_INT_LIT) {
tl_push(tl, TOK_INT_LIT, cc_streq(ibuf, "true") ? 1 : 0, NULL, line);
} else {
tl_push(tl, kw, 0, ibuf, line);
}
continue;
}
/* 2-tegns operatorer */
char n = (i + 1U < len) ? src[i + 1] : 0;
if (c == '-' && n == '>') { tl_push(tl, TOK_ARROW, 0, NULL, line); i += 2; continue; }
if (c == '+' && n == '=') { tl_push(tl, TOK_PLUSEQ, 0, NULL, line); i += 2; continue; }
if (c == '-' && n == '=') { tl_push(tl, TOK_MINUSEQ, 0, NULL, line); i += 2; continue; }
if (c == '+' && n == '+') { tl_push(tl, TOK_PLUSPLUS, 0, NULL, line); i += 2; continue; }
if (c == '-' && n == '-') { tl_push(tl, TOK_MINUSMINUS, 0, NULL, line); i += 2; continue; }
if (c == '=' && n == '=') { tl_push(tl, TOK_EQ, 0, NULL, line); i += 2; continue; }
if (c == '!' && n == '=') { tl_push(tl, TOK_NEQ, 0, NULL, line); i += 2; continue; }
if (c == '<' && n == '=') { tl_push(tl, TOK_LE, 0, NULL, line); i += 2; continue; }
if (c == '>' && n == '=') { tl_push(tl, TOK_GE, 0, NULL, line); i += 2; continue; }
if (c == '&' && n == '&') { tl_push(tl, TOK_ANDAND, 0, NULL, line); i += 2; continue; }
if (c == '|' && n == '|') { tl_push(tl, TOK_OROR, 0, NULL, line); i += 2; continue; }
/* 1-tegns operatorer /
tok_kind_t single = TOK_EOF;
switch (c) {
case '(': single = TOK_LPAREN; break;
case ')': single = TOK_RPAREN; break;
case '{': single = TOK_LBRACE; break;
case '}': single = TOK_RBRACE; break;
case '[': single = TOK_LBRACKET; break;
case ']': single = TOK_RBRACKET; break;
case ';': single = TOK_SEMI; break;
case ',': single = TOK_COMMA; break;
case '.': single = TOK_DOT; break;
case '=': single = TOK_ASSIGN; break;
case '+': single = TOK_PLUS; break;
case '-': single = TOK_MINUS; break;
case '': single = TOK_STAR; break;
case '/': single = TOK_SLASH; break;
case '%': single = TOK_PERCENT; break;
case '&': single = TOK_AMP; break;
case '|': single = TOK_PIPE; break;
case '!': single = TOK_BANG; break;
case '<': single = TOK_LT; break;
case '>': single = TOK_GT; break;
default: break;
}
if (single != TOK_EOF) {
tl_push(tl, single, 0, NULL, line);
i++;
continue;
}
if (log_cb) log_cb("[CC] Ukjent tegn i kildekode.\n");
return false;
}
tl_push(tl, TOK_EOF, 0, NULL, line);
return true;
}
/* --- Kodegenerator-tilstand --- /
typedef struct {
char name;
int32_t rbp_offset; /* Negativ offset fra rbp for lokale, 0 for globale */
bool is_global;
bool is_char;
bool is_ptr;
bool is_array;
} cc_var_t;
typedef struct {
tok_list_t* tl;
str_buf_t code_sec;
str_buf_t data_sec;
cc_log_fn log_cb;
bool had_error;
uint32_t label_seq;
uint32_t fn_count;
char cur_fn_end_label[64];
int32_t break_label;
int32_t cont_label;
cc_var_t vars[256];
uint32_t var_cnt;
uint32_t global_var_cnt;
int32_t stack_offset;
} cc_ctx_t;
static token_t* cur_tok(cc_ctx_t* c) {
if (c->tl->pos >= c->tl->count) return &c->tl->toks[c->tl->count - 1];
return &c->tl->toks[c->tl->pos];
}
static token_t* peek_tok(cc_ctx_t* c, uint32_t ahead) {
uint32_t idx = c->tl->pos + ahead;
if (idx >= c->tl->count) return &c->tl->toks[c->tl->count - 1];
return &c->tl->toks[idx];
}
static token_t* next_tok(cc_ctx_t* c) {
token_t* t = cur_tok(c);
if (c->tl->pos + 1U < c->tl->count) c->tl->pos++;
return t;
}
static bool match_tok(cc_ctx_t* c, tok_kind_t k) {
if (cur_tok(c)->kind == k) {
next_tok(c);
return true;
}
return false;
}
static void cc_error(cc_ctx_t* c, const char* msg) {
if (c->had_error) return;
c->had_error = true;
if (c->log_cb) {
c->log_cb("[CC FEIL] Linje ");
str_buf_t tmp;
sb_init(&tmp, 32);
sb_append_i64(&tmp, (int64_t)cur_tok(c)->line);
c->log_cb(tmp.data);
sb_free(&tmp);
c->log_cb(": ");
c->log_cb(msg);
c->log_cb("\n");
}
}
static void emit(cc_ctx_t* c, const char* s) { sb_append(&c->code_sec, s); }
static void emit_i64(cc_ctx_t* c, int64_t v) { sb_append_i64(&c->code_sec, v); }
static void emit_lbl(cc_ctx_t* c, const char* pfx, uint32_t id) {
emit(c, pfx);
emit_i64(c, (int64_t)id);
}
static bool is_type_tok(tok_kind_t k) {
return k == TOK_KW_INT || k == TOK_KW_LONG || k == TOK_KW_CHAR ||
k == TOK_KW_SHORT || k == TOK_KW_VOID || k == TOK_KW_BOOL ||
k == TOK_KW_CONST || k == TOK_KW_UNSIGNED || k == TOK_KW_SIGNED ||
k == TOK_KW_STATIC || k == TOK_KW_EXTERN || k == TOK_KW_STRUCT;
}
static bool parse_type(cc_ctx_t* c, bool* out_is_char, bool* out_is_ptr) {
if (!is_type_tok(cur_tok(c)->kind)) return false;
*out_is_char = false;
*out_is_ptr = false;
while (is_type_tok(cur_tok(c)->kind)) {
if (cur_tok(c)->kind == TOK_KW_CHAR) *out_is_char = true;
if (cur_tok(c)->kind == TOK_KW_STRUCT) {
next_tok(c);
if (cur_tok(c)->kind == TOK_IDENT) next_tok(c);
continue;
}
next_tok(c);
}
while (match_tok(c, TOK_STAR)) {
*out_is_ptr = true;
}
return true;
}
static cc_var_t* find_var(cc_ctx_t* c, const char* name) {
for (int i = (int)c->var_cnt - 1; i >= 0; i--) {
if (cc_streq(c->vars[i].name, name)) return &c->vars[i];
}
return NULL;
}
static cc_var_t* add_local_var(cc_ctx_t* c, const char* name, bool is_char, bool is_ptr, bool is_array, uint32_t bytes) {
if (c->var_cnt >= 256) { cc_error(c, "For mange variabler"); return NULL; }
uint32_t aligned = (bytes + 7U) & ~7U;
if (aligned < 8U) aligned = 8U;
c->stack_offset -= (int32_t)aligned;
cc_var_t* v = &c->vars[c->var_cnt++];
v->name = cc_strdup(name);
v->rbp_offset = c->stack_offset;
v->is_global = false;
v->is_char = is_char;
v->is_ptr = is_ptr;
v->is_array = is_array;
return v;
}
static void add_string_literal(cc_ctx_t* c, const char* str, uint32_t lbl_id) {
sb_append(&c->data_sec, "_cc_str");
sb_append_i64(&c->data_sec, (int64_t)lbl_id);
sb_append(&c->data_sec, ": db ");
uint32_t n = cc_strlen(str);
for (uint32_t i = 0; i < n; i++) {
sb_append_i64(&c->data_sec, (int64_t)(uint8_t)str[i]);
sb_append(&c->data_sec, ", ");
}
sb_append(&c->data_sec, "0\n");
}
/* Forward-deklarasjoner for uttrykk og setninger /
static void parse_expr(cc_ctx_t c);
static void parse_stmt(cc_ctx_t* c);
/* Laster adresse til lvalue inn i rax (for tilordning, &, array-indeksering) /
static bool parse_lvalue_addr(cc_ctx_t c, bool* out_is_byte) {
out_is_byte = false;
if (cur_tok(c)->kind == TOK_STAR) {
next_tok(c);
parse_expr(c); / Adresse ligger nå i rax /
return true;
}
if (cur_tok(c)->kind != TOK_IDENT) return false;
const char name = cur_tok(c)->str_val;
cc_var_t* v = find_var(c, name);
if (!v) return false;
next_tok(c);
if (v->is_global) {
emit(c, " mov rax, _cc_glob");
emit(c, v->name);
emit(c, "\n");
} else {
emit(c, " lea rax, [rbp ");
if (v->rbp_offset < 0) { emit(c, "- "); emit_i64(c, -v->rbp_offset); }
else { emit(c, "+ "); emit_i64(c, v->rbp_offset); }
emit(c, "]\n");
}
if (match_tok(c, TOK_LBRACKET)) {
if (!v->is_array) {
emit(c, " mov rax, [rax]\n");
}
emit(c, " push rax\n");
parse_expr(c); /* Indeks i rax */
if (!match_tok(c, TOK_RBRACKET)) { cc_error(c, "Forventet ']'"); return false; }
if (!v->is_char) {
emit(c, " mov rcx, 8\n");
emit(c, " imul rax, rcx\n");
}
emit(c, " pop rcx\n");
emit(c, " add rax, rcx\n");
*out_is_byte = v->is_char;
return true;
}
*out_is_byte = (v->is_char && !v->is_ptr && !v->is_array);
return true;
}
static void parse_primary(cc_ctx_t* c) {
if (c->had_error) return;
token_t* t = cur_tok(c);
if (t->kind == TOK_INT_LIT) {
next_tok(c);
emit(c, " mov rax, ");
emit_i64(c, t->int_val);
emit(c, "\n");
return;
}
if (t->kind == TOK_STR_LIT) {
next_tok(c);
uint32_t id = c->label_seq++;
add_string_literal(c, t->str_val ? t->str_val : "", id);
emit(c, " mov rax, _cc_str");
emit_i64(c, (int64_t)id);
emit(c, "\n");
return;
}
if (match_tok(c, TOK_KW_SIZEOF)) {
if (!match_tok(c, TOK_LPAREN)) { cc_error(c, "Forventet '(' etter sizeof"); return; }
int64_t sz = 8;
if (is_type_tok(cur_tok(c)->kind)) {
bool ic = false, ip = false;
parse_type(c, &ic, &ip);
sz = (ic && !ip) ? 1 : 8;
} else if (cur_tok(c)->kind == TOK_IDENT) {
cc_var_t* v = find_var(c, cur_tok(c)->str_val);
next_tok(c);
if (v && v->is_char && !v->is_ptr) sz = 1;
}
match_tok(c, TOK_RPAREN);
emit(c, " mov rax, ");
emit_i64(c, sz);
emit(c, "\n");
return;
}
if (match_tok(c, TOK_LPAREN)) {
/* Sjekk type-cast f.eks. (char*)expr /
if (is_type_tok(cur_tok(c)->kind)) {
bool ic = false, ip = false;
parse_type(c, &ic, &ip);
if (!match_tok(c, TOK_RPAREN)) { cc_error(c, "Forventet ')' i cast"); return; }
parse_primary(c);
return;
}
parse_expr(c);
if (!match_tok(c, TOK_RPAREN)) cc_error(c, "Forventet ')'");
return;
}
if (t->kind == TOK_IDENT) {
char name = cc_strdup(t->str_val);
next_tok(c);
/* Funksjonskall /
if (match_tok(c, TOK_LPAREN)) {
const char arg_regs[6] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
uint32_t argc = 0;
if (!match_tok(c, TOK_RPAREN)) {
while (true) {
parse_expr(c);
emit(c, " push rax\n");
argc++;
if (!match_tok(c, TOK_COMMA)) break;
}
if (!match_tok(c, TOK_RPAREN)) { cc_error(c, "Forventet ')' i funksjonskall"); free(name); return; }
}
for (int k = (int)argc - 1; k >= 0; k--) {
if (k < 6) {
emit(c, " pop ");
emit(c, arg_regs[k]);
emit(c, "\n");
} else {
emit(c, " pop rax\n");
}
}
/* System V AMD64 ABI: rax = 0 før variadisk funksjon som printf /
emit(c, " mov rax, 0\n");
emit(c, " call ");
emit(c, name);
emit(c, "\n");
free(name);
return;
}
/ Variabel / Array /
cc_var_t v = find_var(c, name);
if (!v) {
cc_error(c, "Ukjent identifikator");
free(name);
return;
}
free(name);
if (v->is_global) {
emit(c, " mov rax, _cc_glob");
emit(c, v->name);
emit(c, "\n");
} else {
emit(c, " lea rax, [rbp ");
if (v->rbp_offset < 0) { emit(c, "- "); emit_i64(c, -v->rbp_offset); }
else { emit(c, "+ "); emit_i64(c, v->rbp_offset); }
emit(c, "]\n");
}
if (match_tok(c, TOK_LBRACKET)) {
if (!v->is_array) emit(c, " mov rax, [rax]\n");
emit(c, " push rax\n");
parse_expr(c);
if (!match_tok(c, TOK_RBRACKET)) { cc_error(c, "Forventet ']'"); return; }
if (!v->is_char) {
emit(c, " mov rcx, 8\n");
emit(c, " imul rax, rcx\n");
}
emit(c, " pop rcx\n");
emit(c, " add rax, rcx\n");
if (v->is_char) emit(c, " movzxb rax, [rax]\n");
else emit(c, " mov rax, [rax]\n");
return;
}
if (v->is_array) {
/* Array-navn evaluerer til peker til første element */
return;
}
if (v->is_char && !v->is_ptr) {
emit(c, " movzxb rax, [rax]\n");
} else {
emit(c, " mov rax, [rax]\n");
}
return;
}
cc_error(c, "Uventet token i uttrykk");
}
static void parse_unary(cc_ctx_t* c) {
if (c->had_error) return;
if (match_tok(c, TOK_MINUS)) {
parse_unary(c);
emit(c, " mov rcx, rax\n");
emit(c, " mov rax, 0\n");
emit(c, " sub rax, rcx\n");
return;
}
if (match_tok(c, TOK_PLUS)) {
parse_unary(c);
return;
}
if (match_tok(c, TOK_BANG)) {
parse_unary(c);
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
emit(c, " cmp rax, 0\n");
emit(c, " je "); emit_lbl(c, "__cc_L", l_true); emit(c, "\n");
emit(c, " mov rax, 0\n");
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
emit_lbl(c, "__cc_L", l_true); emit(c, ":\n");
emit(c, " mov rax, 1\n");
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
return;
}
if (match_tok(c, TOK_AMP)) {
bool is_b = false;
if (!parse_lvalue_addr(c, &is_b)) cc_error(c, "Ugyldig operand for '&'");
return;
}
if (match_tok(c, TOK_STAR)) {
parse_unary(c);
emit(c, " mov rax, [rax]\n");
return;
}
parse_primary(c);
/* Postfix ++ / -- /
if (cur_tok(c)->kind == TOK_PLUSPLUS || cur_tok(c)->kind == TOK_MINUSMINUS) {
/ For enkelhets skyld håndteres x++ primært i setninger; her støtter vi enkel var++ */
}
}
static void parse_mul(cc_ctx_t* c) {
parse_unary(c);
while (cur_tok(c)->kind == TOK_STAR || cur_tok(c)->kind == TOK_SLASH || cur_tok(c)->kind == TOK_PERCENT) {
tok_kind_t op = next_tok(c)->kind;
emit(c, " push rax\n");
parse_unary(c);
emit(c, " mov rcx, rax\n");
emit(c, " pop rax\n");
if (op == TOK_STAR) {
emit(c, " imul rax, rcx\n");
} else if (op == TOK_SLASH) {
emit(c, " cqo\n");
emit(c, " idiv rcx\n");
} else {
emit(c, " cqo\n");
emit(c, " idiv rcx\n");
emit(c, " mov rax, rdx\n");
}
}
}
static void parse_add(cc_ctx_t* c) {
parse_mul(c);
while (cur_tok(c)->kind == TOK_PLUS || cur_tok(c)->kind == TOK_MINUS) {
tok_kind_t op = next_tok(c)->kind;
emit(c, " push rax\n");
parse_mul(c);
emit(c, " mov rcx, rax\n");
emit(c, " pop rax\n");
if (op == TOK_PLUS) emit(c, " add rax, rcx\n");
else emit(c, " sub rax, rcx\n");
}
}
static void parse_rel(cc_ctx_t* c) {
parse_add(c);
while (cur_tok(c)->kind == TOK_LT || cur_tok(c)->kind == TOK_LE ||
cur_tok(c)->kind == TOK_GT || cur_tok(c)->kind == TOK_GE ||
cur_tok(c)->kind == TOK_EQ || cur_tok(c)->kind == TOK_NEQ) {
tok_kind_t op = next_tok(c)->kind;
emit(c, " push rax\n");
parse_add(c);
emit(c, " mov rcx, rax\n");
emit(c, " pop rax\n");
emit(c, " cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
const char* jmp_op = "je";
if (op == TOK_NEQ) jmp_op = "jne";
else if (op == TOK_LT) jmp_op = "jl";
else if (op == TOK_LE) jmp_op = "jle";
else if (op == TOK_GT) jmp_op = "jg";
else if (op == TOK_GE) jmp_op = "jge";
emit(c, " "); emit(c, jmp_op); emit(c, " "); emit_lbl(c, "__cc_L", l_true); emit(c, "\n");
emit(c, " mov rax, 0\n");
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
emit_lbl(c, "__cc_L", l_true); emit(c, ":\n");
emit(c, " mov rax, 1\n");
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
}
}
static void parse_logic(cc_ctx_t* c) {
parse_rel(c);
while (cur_tok(c)->kind == TOK_ANDAND || cur_tok(c)->kind == TOK_OROR) {
tok_kind_t op = next_tok(c)->kind;
uint32_t l_short = c->label_seq++;
uint32_t l_end = c->label_seq++;
emit(c, " cmp rax, 0\n");
if (op == TOK_ANDAND) {
emit(c, " je "); emit_lbl(c, "__cc_L", l_short); emit(c, "\n");
parse_rel(c);
emit(c, " cmp rax, 0\n");
emit(c, " je "); emit_lbl(c, "__cc_L", l_short); emit(c, "\n");
emit(c, " mov rax, 1\n");
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
emit_lbl(c, "__cc_L", l_short); emit(c, ":\n");
emit(c, " mov rax, 0\n");
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
} else {
emit(c, " jne "); emit_lbl(c, "__cc_L", l_short); emit(c, "\n");
parse_rel(c);
emit(c, " cmp rax, 0\n");
emit(c, " jne "); emit_lbl(c, "__cc_L", l_short); emit(c, "\n");
emit(c, " mov rax, 0\n");
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
emit_lbl(c, "__cc_L", l_short); emit(c, ":\n");
emit(c, " mov rax, 1\n");
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
}
}
}
static void parse_expr(cc_ctx_t* c) {
if (c->had_error) return;
/* Sjekk om det er en tilordning: ident = ..., ident[i] = ..., *ptr = ..., ident += ... /
uint32_t saved_pos = c->tl->pos;
bool is_byte = false;
if ((cur_tok(c)->kind == TOK_IDENT && peek_tok(c, 1)->kind != TOK_LPAREN) || cur_tok(c)->kind == TOK_STAR) {
if (parse_lvalue_addr(c, &is_byte)) {
tok_kind_t ak = cur_tok(c)->kind;
if (ak == TOK_ASSIGN || ak == TOK_PLUSEQ || ak == TOK_MINUSEQ || ak == TOK_PLUSPLUS || ak == TOK_MINUSMINUS) {
next_tok(c);
emit(c, " push rax\n");
if (ak == TOK_PLUSPLUS || ak == TOK_MINUSMINUS) {
if (is_byte) emit(c, " movzxb rax, [rax]\n");
else emit(c, " mov rax, [rax]\n");
if (ak == TOK_PLUSPLUS) emit(c, " add rax, 1\n");
else emit(c, " sub rax, 1\n");
emit(c, " pop rcx\n");
if (is_byte) emit(c, " movb [rcx], rax\n");
else emit(c, " mov [rcx], rax\n");
return;
}
parse_expr(c);
emit(c, " pop rcx\n");
if (ak == TOK_PLUSEQ) {
emit(c, " mov rdx, [rcx]\n");
emit(c, " add rdx, rax\n");
emit(c, " mov rax, rdx\n");
} else if (ak == TOK_MINUSEQ) {
emit(c, " mov rdx, [rcx]\n");
emit(c, " sub rdx, rax\n");
emit(c, " mov rax, rdx\n");
}
if (is_byte) emit(c, " movb [rcx], rax\n");
else emit(c, " mov [rcx], rax\n");
return;
}
}
}
/ Ikke tilordning: tilbakestill posisjon og evaluer vanlig uttrykk */
c->tl->pos = saved_pos;
parse_logic(c);
}
static void parse_var_decl(cc_ctx_t* c, bool is_char, bool is_ptr) {
while (true) {
while (match_tok(c, TOK_STAR)) is_ptr = true;
if (cur_tok(c)->kind != TOK_IDENT) { cc_error(c, "Forventet variabelnavn"); return; }
char* vname = cc_strdup(cur_tok(c)->str_val);
next_tok(c);
bool is_arr = false;
uint32_t elem_cnt = 1;
if (match_tok(c, TOK_LBRACKET)) {
is_arr = true;
if (cur_tok(c)->kind == TOK_INT_LIT) {
elem_cnt = (uint32_t)cur_tok(c)->int_val;
next_tok(c);
} else {
elem_cnt = 64;
}
if (!match_tok(c, TOK_RBRACKET)) { cc_error(c, "Forventet ']'"); free(vname); return; }
}
uint32_t sz = elem_cnt * ((is_char && !is_ptr) ? 1U : 8U);
cc_var_t* v = add_local_var(c, vname, is_char, is_ptr, is_arr, sz);
free(vname);
if (!v) return;
if (match_tok(c, TOK_ASSIGN)) {
parse_expr(c);
emit(c, " lea rcx, [rbp - "); emit_i64(c, -v->rbp_offset); emit(c, "]\n");
if (is_char && !is_ptr && !is_arr) emit(c, " movb [rcx], rax\n");
else emit(c, " mov [rcx], rax\n");
}
if (!match_tok(c, TOK_COMMA)) break;
}
if (!match_tok(c, TOK_SEMI)) cc_error(c, "Forventet ';'");
}
static void parse_stmt(cc_ctx_t* c) {
if (c->had_error) return;
if (match_tok(c, TOK_SEMI)) return;
if (match_tok(c, TOK_LBRACE)) {
uint32_t saved_vars = c->var_cnt;
while (!c->had_error && cur_tok(c)->kind != TOK_RBRACE && cur_tok(c)->kind != TOK_EOF) {
parse_stmt(c);
}
if (!match_tok(c, TOK_RBRACE)) cc_error(c, "Forventet '}'");
c->var_cnt = saved_vars;
return;
}
if (is_type_tok(cur_tok(c)->kind)) {
bool ic = false, ip = false;
parse_type(c, &ic, &ip);
parse_var_decl(c, ic, ip);
return;
}
if (match_tok(c, TOK_KW_RETURN)) {
if (cur_tok(c)->kind != TOK_SEMI) {
parse_expr(c);
} else {
emit(c, " mov rax, 0\n");
}
if (!match_tok(c, TOK_SEMI)) cc_error(c, "Forventet ';' etter return");
emit(c, " jmp ");
emit(c, c->cur_fn_end_label);
emit(c, "\n");
return;
}
if (match_tok(c, TOK_KW_IF)) {
if (!match_tok(c, TOK_LPAREN)) { cc_error(c, "Forventet '(' etter if"); return; }
parse_expr(c);
if (!match_tok(c, TOK_RPAREN)) { cc_error(c, "Forventet ')' etter if-betingelse"); return; }
uint32_t l_else = c->label_seq++;
uint32_t l_end = c->label_seq++;
emit(c, " cmp rax, 0\n");
emit(c, " je "); emit_lbl(c, "__cc_L", l_else); emit(c, "\n");
parse_stmt(c);
if (match_tok(c, TOK_KW_ELSE
)) {
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
emit_lbl(c, "__cc_L", l_else); emit(c, ":\n");
parse_stmt(c);
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
} else {
emit_lbl(c, "__cc_L", l_else); emit(c, ":\n");
}
return;
}
if (match_tok(c, TOK_KW_WHILE)) {
if (!match_tok(c, TOK_LPAREN)) { cc_error(c, "Forventet '(' etter while"); return; }
uint32_t l_cond = c->label_seq++;
uint32_t l_end = c->label_seq++;
int32_t old_brk = c->break_label;
int32_t old_cnt = c->cont_label;
c->break_label = (int32_t)l_end;
c->cont_label = (int32_t)l_cond;
emit_lbl(c, "__cc_L", l_cond); emit(c, ":\n");
parse_expr(c);
if (!match_tok(c, TOK_RPAREN)) { cc_error(c, "Forventet ')' etter while"); return; }
emit(c, " cmp rax, 0\n");
emit(c, " je "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
parse_stmt(c);
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_cond); emit(c, "\n");
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
c->break_label = old_brk;
c->cont_label = old_cnt;
return;
}
if (match_tok(c, TOK_KW_FOR)) {
if (!match_tok(c, TOK_LPAREN)) { cc_error(c, "Forventet '(' etter for"); return; }
uint32_t saved_vars = c->var_cnt;
/* Init */
if (!match_tok(c, TOK_SEMI)) {
if (is_type_tok(cur_tok(c)->kind)) {
bool ic = false, ip = false;
parse_type(c, &ic, &ip);
parse_var_decl(c, ic, ip);
} else {
parse_expr(c);
if (!match_tok(c, TOK_SEMI)) { cc_error(c, "Forventet ';' i for-init"); return; }
}
}
uint32_t l_cond = c->label_seq++;
uint32_t l_step = c->label_seq++;
uint32_t l_body = c->label_seq++;
uint32_t l_end = c->label_seq++;
int32_t old_brk = c->break_label;
int32_t old_cnt = c->cont_label;
c->break_label = (int32_t)l_end;
c->cont_label = (int32_t)l_step;
emit_lbl(c, "__cc_L", l_cond); emit(c, ":\n");
if (cur_tok(c)->kind != TOK_SEMI) {
parse_expr(c);
emit(c, " cmp rax, 0\n");
emit(c, " je "); emit_lbl(c, "__cc_L", l_end); emit(c, "\n");
}
if (!match_tok(c, TOK_SEMI)) { cc_error(c, "Forventet ';' i for-betingelse"); return; }
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_body); emit(c, "\n");
emit_lbl(c, "__cc_L", l_step); emit(c, ":\n");
if (cur_tok(c)->kind != TOK_RPAREN) {
parse_expr(c);
}
if (!match_tok(c, TOK_RPAREN)) { cc_error(c, "Forventet ')' i for"); return; }
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_cond); emit(c, "\n");
emit_lbl(c, "__cc_L", l_body); emit(c, ":\n");
parse_stmt(c);
emit(c, " jmp "); emit_lbl(c, "__cc_L", l_step); emit(c, "\n");
emit_lbl(c, "__cc_L", l_end); emit(c, ":\n");
c->break_label = old_brk;
c->cont_label = old_cnt;
c->var_cnt = saved_vars;
return;
}
if (match_tok(c, TOK_KW_BREAK)) {
if (c->break_label < 0) cc_error(c, "break utenfor loekke");
else { emit(c, " jmp "); emit_lbl(c, "__cc_L", (uint32_t)c->break_label); emit(c, "\n"); }
match_tok(c, TOK_SEMI);
return;
}
if (match_tok(c, TOK_KW_CONTINUE)) {
if (c->cont_label < 0) cc_error(c, "continue utenfor loekke");
else { emit(c, " jmp "); emit_lbl(c, "__cc_L", (uint32_t)c->cont_label); emit(c, "\n"); }
match_tok(c, TOK_SEMI);
return;
}
parse_expr(c);
if (!match_tok(c, TOK_SEMI)) cc_error(c, "Forventet ';'");
}
/* Hopper over struct/typedef-deklarasjoner fra inkluderte headere /
static void skip_top_decl_until_semi(cc_ctx_t c) {
int depth = 0;
while (cur_tok(c)->kind != TOK_EOF) {
if (cur_tok(c)->kind == TOK_LBRACE) depth++;
else if (cur_tok(c)->kind == TOK_RBRACE) { if (depth > 0) depth--; }
else if (cur_tok(c)->kind == TOK_SEMI && depth == 0) {
next_tok(c);
return;
}
next_tok(c);
}
}

Noe gikk galt, og det ble ikke generert noe AI-svar.
kan du dele denne script i 5 eller 6 separate deler?
Jeg tenker også om vi trenger egentlig å gi cc sin egen GUI? vi kunne brukt edit.elf som kaller CC eller AS?
Ja, det er en knallgod arkitekturidé! Å droppe egen GUI for cc og heller la EDIT.ELF (og evt. SHELL.ELF via /TMP/CMDLINE.TXT) kalle libcc_core.a direkte gir deg:

    Sømløs arbeidsflyt: Skriv .c- eller .asm/.s-kode i EDIT.ELF og trykk på én Bygg ELF-knapp — EDIT.ELF gjenkjenner automatisk .c vs .asm, kompilerer til x86-64 assembly via libcc_core.a, og sender resultatet rett til libas_core.a for å generere ferdig .ELF.
    Minimal størrelse og null duplisert vinduskode: libcc_core.a er et rent, selvstendig bibliotek, og vi kan i tillegg ha en lettvekts CLI-wrapper (CC.ELF) for bruk fra SHELL.ELF (f.eks. CC.ELF HELLO.C HELLO.ELF).

Oppdeling i 5 oversiktlige deler
La oss dele opp hele Steg 2 i 5 små, trygge steg uten lange skript:
Del	Innhold	Hva som skjer
Del 1 (nå)	Oppgradere as_core.c	Legger til [reg + disp], imul, idiv, cqo, jl/jle/jg/jge, lea, movb/movzxb og kompilerer libas_core.a.
Del 2	Programs/Build_Tools/cc/cc_core.h + Lexer & Preprosessor (cc_lex.c)	Håndterer #include fra /INCLUDE/LIBC/, #define, kommentarer og tokens.
Del 3	Parser & Kodegenerator (cc_codegen.c)	Oversetter C-funksjoner, variabler, pekere, arrays, if/while/for, uttrykk og printf/malloc/syscalls til x86-64 assembly.
Del 4	Koblingsfil (cc_core.c) + CLI CC.ELF + cc/makefile	Bygger libcc_core.a og CLI-verktøyet CC.ELF (for SHELL.ELF).
Del 5	Integrasjon i EDIT.ELF & disk.img	Kobler libcc_core.a inn i EDIT.ELF slik at .c-filer kompileres og bygges til .ELF med ett klikk.
Del 1 av 5: Oppgrader as_core.c og bygg libas_core.a
Kjør denne korte kommandoen fra rotmappen for å legge til minneoperander og aritmetikk/hopp i Programs/Build_Tools/as/as_core.c og kompilere libas_core.a:
bash

python3 - << 'PY'
import pathlib

p = pathlib.Path("Programs/Build_Tools/as/as_core.c")
s = p.read_text()

helper = '''
static bool parse_mem_rbp(const char* tok, int* out_reg, int32_t* out_disp) {
    if (!tok || *tok != '[') return false;
    const char* p = tok + 1;
    while (*p == ' ' || *p == '\\t') p++;
    char rbuf[16];
    int ri = 0;
    while (*p && *p != ']' && *p != '+' && *p != '-' && *p != ' ' && ri < 15) {
        rbuf[ri++] = *p++;
    }
    rbuf[ri] = '\\0';
    int reg = parse_reg64(rbuf);
    if (reg < 0) return false;
    while (*p == ' ' || *p == '\\t') p++;
    int32_t disp = 0;
    if (*p == '+' || *p == '-') {
        int sign = (*p == '-') ? -1 : 1;
        p++;
        while (*p == ' ' || *p == '\\t') p++;
        uint64_t val = 0;
        char nbuf[32];
        int ni = 0;
        while (*p && *p != ']' && *p != ' ' && ni < 31) nbuf[ni++] = *p++;
        nbuf[ni] = '\\0';
        if (!parse_imm64(nbuf, &val)) return false;
        disp = (int32_t)val * sign;
    }
    while (*p == ' ' || *p == '\\t') p++;
    if (*p != ']') return false;
    *out_reg = reg;
    *out_disp = disp;
    return true;
}

static bool emit_modrm_mem(dyn_buf_t* code, int reg_op, int base_reg, int32_t disp) {
    uint8_t mod = (disp == 0 && (base_reg & 7) != 5) ? 0x00 : 0x80;
    uint8_t modrm = (uint8_t)(mod | ((reg_op & 7) << 3) | (base_reg & 7));
    if (!dyn_emit8(code, modrm)) return false;
    if ((base_reg & 7) == 4) {
        if (!dyn_emit8(code, 0x24)) return false;
    }
    if (mod == 0x80) {
        if (!dyn_emit32(code, (uint32_t)disp)) return false;
    }
    return true;
}

static uint32_t mem_inst_extra_bytes(int base_reg, int32_t disp) {
    uint32_t sz = 1;
    if ((base_reg & 7) == 4) sz += 1;
    if (disp != 0 || (base_reg & 7) == 5) sz += 4;
    return sz;
}
'''

assert "static const char* skip_ws" in s
s = s.replace("static const char* skip_ws", helper + "\nstatic const char* skip_ws", 1)

old_next_tok = '''static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    while (*p != '\\0' && *p != '\\n' && *p != ' ' && *p != '\\t' && *p != ',' && *p != ';') {
        if (i + 1U < max_len) *(out + i++) = *p;
        p++;
    }'''

new_next_tok = '''static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    bool in_bracket = false;
    while (*p != '\\0' && *p != '\\n' && *p != ';') {
        if (*p == '[') in_bracket = true;
        if (!in_bracket && (*p == ' ' || *p == '\\t' || *p == ',')) break;
        if (i + 1U < max_len) *(out + i++) = *p;
        if (*p == ']') in_bracket = false;
        p++;
    }'''

assert old_next_tok in s
s = s.replace(old_next_tok, new_next_tok, 1)

old_ret = '''    if (str_eq_ci(t1, "ret")) {
        if (pass == 1 && !dyn_emit8(code, 0xC3)) goto done;
        *out_code_delta = 1;
        ok = true;
        goto done;
    }'''

new_ret = old_ret + '''
    if (str_eq_ci(t1, "cqo")) {
        if (pass == 1 && (!dyn_emit8(code, 0x48) || !dyn_emit8(code, 0x99))) goto done;
        *out_code_delta = 2;
        ok = true;
        goto done;
    }'''

assert old_ret in s
s = s.replace(old_ret, new_ret, 1)

old_jumps = '''    if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") || str_eq_ci(t1, "call")) {
        const as_symbol_t* sym = sym_find(t2);
        uint64_t target_off = sym ? sym->offset : 0;
        uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
        int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
        if (pass == 1) {
            if (!sym) goto done;
            if (str_eq_ci(t1, "jmp")) {
                if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else if (str_eq_ci(t1, "call")) {
                if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else if (str_eq_ci(t1, "je")) {
                if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x84) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else {
                if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x85) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            }
        }
        *out_code_delta = inst_sz;
        ok = true;
        goto done;
    }'''

new_jumps = '''    if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") ||
        str_eq_ci(t1, "jl") || str_eq_ci(t1, "jle") || str_eq_ci(t1, "jg") || str_eq_ci(t1, "jge") ||
        str_eq_ci(t1, "call")) {
        const as_symbol_t* sym = sym_find(t2);
        uint64_t target_off = sym ? sym->offset : 0;
        uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
        int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
        if (pass == 1) {
            if (!sym) goto done;
            if (str_eq_ci(t1, "jmp")) {
                if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else if (str_eq_ci(t1, "call")) {
                if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            } else {
                uint8_t cc = 0x84;
                if (str_eq_ci(t1, "jne")) cc = 0x85;
                else if (str_eq_ci(t1, "jl")) cc = 0x8C;
                else if (str_eq_ci(t1, "jle")) cc = 0x8E;
                else if (str_eq_ci(t1, "jg")) cc = 0x8F;
                else if (str_eq_ci(t1, "jge")) cc = 0x8D;
                if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, cc) || !dyn_emit32(code, (uint32_t)rel)) goto done;
            }
        }
        *out_code_delta = inst_sz;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "imul")) {
        int dst = parse_reg64(t2);
        int src = parse_reg64(t3);
        if (dst < 0 || src < 0) goto done;
        uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((src >= 8) ? 1 : 0));
        uint8_t modrm = (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7));
        if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xAF) || !dyn_emit8(code, modrm))) goto done;
        *out_code_delta = 4;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "idiv")) {
        int src = parse_reg64(t2);
        if (src < 0) goto done;
        uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 1 : 0));
        uint8_t modrm = (uint8_t)(0xC0 | (7 << 3) | (src & 7));
        if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0xF7) || !dyn_emit8(code, modrm))) goto done;
        *out_code_delta = 3;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "lea")) {
        int dst = parse_reg64(t2);
        int base_r = -1; int32_t disp = 0;
        if (dst < 0 || !parse_mem_rbp(t3, &base_r, &disp)) goto done;
        uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
        if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8D) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
        *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "movb")) {
        int base_r = -1; int32_t disp = 0;
        int src = parse_reg64(t3);
        if (src >= 0 && parse_mem_rbp(t2, &base_r, &disp)) {
            uint8_t rex = (uint8_t)(0x40 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x88) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
            *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }
        goto done;
    }
    if (str_eq_ci(t1, "movzxb")) {
        int dst = parse_reg64(t2);
        int base_r = -1; int32_t disp = 0;
        if (dst >= 0 && parse_mem_rbp(t3, &base_r, &disp)) {
            uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xB6) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
            *out_code_delta = 3U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }
        goto done;
    }'''

assert old_jumps in s
s = s.replace(old_jumps, new_jumps, 1)

old_mov = '''    if (str_eq_ci(t1, "mov")) {
        int dst = parse_reg64(t2);
        if (dst < 0) goto done;'''

new_mov = '''    if (str_eq_ci(t1, "mov")) {
        int base_r = -1; int32_t disp = 0;
        if (parse_mem_rbp(t2, &base_r, &disp)) {
            int src = parse_reg64(t3);
            if (src < 0) goto done;
            uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
            *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }
        int dst = parse_reg64(t2);
        if (dst < 0) goto done;
        if (parse_mem_rbp(t3, &base_r, &disp)) {
            uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
            if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8B) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
            *out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
            ok = true;
            goto done;
        }'''

assert old_mov in s
s = s.replace(old_mov, new_mov, 1)

p.write_text(s)
print("as_core.c oppgradert!")
PY

make -C Programs/Build_Tools/as clean && make -C Programs/Build_Tools/as

Vær forsiktig når du bruker koden
Kjør Del 1 over og lim inn kompileringsutdataen fra as, så tar vi Del 2 (cc_core.h + preprosessor & lexer) rett etterpå.
AI-svar kan inneholde feil. Finn ut mer
er det bare advarsel eller error
Du kan ikke kjøre skriptet som det står nå — det gir en kompileringsfeil (error), fordi array-klammene på to linjer i Python-strengen ble strippet bort:
c

char rbuf;   // <-- mangler [16]
char nbuf;   // <-- mangler [32]

Vær forsiktig når du bruker koden
Når koden deretter gjør rbuf[ri++] = *p++; og nbuf[ni++] = *p++;, vil GCC stoppe med en hard feil (error: subscripted value is neither array nor pointer nor vector).
Fikset Del 1 (klar til å kjøre)
Her er samme kommando med char rbuf[16]; og char nbuf[32]; fikset slik at den kompilerer rent:
make -C Programs/Build_Tools/as clean && make -C Programs/Build_Tools/as
Traceback (most recent call last):
  File "<stdin>", line 210, in <module>
AssertionError
make: Entering directory '/home/user/Off
Det var en error (AssertionError) i Python-skriptet fordi old_mov ikke matchet eksakt (sannsynligvis på grunn av git checkout / innrykk på linjen if (str_eq_ci(t1, "mov")) {), slik at as_core.c ikke ble endret ennå.
La oss sjekke de 25 linjene rundt "mov" i Programs/Build_Tools/as/as_core.c (samt legge til char rbuf[16]; og char nbuf[32]; med eksplisitte array-størrelser i Python-skriptet slik at de ikke strippes):
bash

grep -n -C 10 '"mov"' Programs/Build_Tools/as/as_core.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra as_core.c, så kjører vi Del 1 ferdig på én ren omgang.
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os_64]$ grep -n -C 10 '"mov"' Programs/Build_Tools/as/as_core.c
333-} else if (str_eq_ci(t1, "je")) {
334-if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x84) || !dyn_emit32(code, (uint32_t)rel)) goto done;
335-} else {
336-if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x85) || !dyn_emit32(code, (uint32_t)rel)) goto done;
337-}
338-}
339-*out_code_delta = inst_sz;
340-ok = true;
341-goto done;
342-}
343:if (str_eq_ci(t1, "mov")) {
344-int dst = parse_reg64(t2);
345-if (dst < 0) goto done;
346-int src = parse_reg64(t3);
347-if (src >= 0) {
348-uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((dst >= 8) ? 1 : 0));
349-uint8_t modrm = (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7));
350-if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !dyn_emit8(code, modrm))) goto done;
351-*out_code_delta = 3;
352-ok = true;
353-goto done;
Aha, linjene i as_core.c har ikke ledende mellomrom fra linje 305 og nedover! Nå matcher Python-skriptet 100 % eksakt, og char rbuf[16]; / char nbuf[32]; er på plass.
Kjør denne kommandoen for å fullføre Del 1 og bygge libas_core.a:
bash

python3 - << 'PY'
import pathlib

p = pathlib.Path("Programs/Build_Tools/as/as_core.c")
s = p.read_text()

helper = '''
static bool parse_mem_rbp(const char* tok, int* out_reg, int32_t* out_disp) {
    if (!tok || *tok != '[') return false;
    const char* p = tok + 1;
    while (*p == ' ' || *p == '\\t') p++;
    char rbuf[16];
    int ri = 0;
    while (*p && *p != ']' && *p != '+' && *p != '-' && *p != ' ' && ri < 15) {
        rbuf[ri++] = *p++;
    }
    rbuf[ri] = '\\0';
    int reg = parse_reg64(rbuf);
    if (reg < 0) return false;
    while (*p == ' ' || *p == '\\t') p++;
    int32_t disp = 0;
    if (*p == '+' || *p == '-') {
        int sign = (*p == '-') ? -1 : 1;
        p++;
        while (*p == ' ' || *p == '\\t') p++;
        uint64_t val = 0;
        char nbuf[32];
        int ni = 0;
        while (*p && *p != ']' && *p != ' ' && ni < 31) nbuf[ni++] = *p++;
        nbuf[ni] = '\\0';
        if (!parse_imm64(nbuf, &val)) return false;
        disp = (int32_t)val * sign;
    }
    while (*p == ' ' || *p == '\\t') p++;
    if (*p != ']') return false;
    *out_reg = reg;
    *out_disp = disp;
    return true;
}

static bool emit_modrm_mem(dyn_buf_t* code, int reg_op, int base_reg, int32_t disp) {
    uint8_t mod = (disp == 0 && (base_reg & 7) != 5) ? 0x00 : 0x80;
    uint8_t modrm = (uint8_t)(mod | ((reg_op & 7) << 3) | (base_reg & 7));
    if (!dyn_emit8(code, modrm)) return false;
    if ((base_reg & 7) == 4) {
        if (!dyn_emit8(code, 0x24)) return false;
    }
    if (mod == 0x80) {
        if (!dyn_emit32(code, (uint32_t)disp)) return false;
    }
    return true;
}

static uint32_t mem_inst_extra_bytes(int base_reg, int32_t disp) {
    uint32_t sz = 1;
    if ((base_reg & 7) == 4) sz += 1;
    if (disp != 0 || (base_reg & 7) == 5) sz += 4;
    return sz;
}
'''

assert "static const char* skip_ws" in s
s = s.replace("static const char* skip_ws", helper + "\nstatic const char* skip_ws", 1)

old_next_tok = '''static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    while (*p != '\\0' && *p != '\\n' && *p != ' ' && *p != '\\t' && *p != ',' && *p != ';') {
        if (i + 1U < max_len) *(out + i++) = *p;
        p++;
    }'''

new_next_tok = '''static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    bool in_bracket = false;
    while (*p != '\\0' && *p != '\\n' && *p != ';') {
        if (*p == '[') in_bracket = true;
        if (!in_bracket && (*p == ' ' || *p == '\\t' || *p == ',')) break;
        if (i + 1U < max_len) *(out + i++) = *p;
        if (*p == ']') in_bracket = false;
        p++;
    }'''

assert old_next_tok in s
s = s.replace(old_next_tok, new_next_tok, 1)

old_ret = '''    if (str_eq_ci(t1, "ret")) {
        if (pass == 1 && !dyn_emit8(code, 0xC3)) goto done;
        *out_code_delta = 1;
        ok = true;
        goto done;
    }'''

new_ret = old_ret + '''
    if (str_eq_ci(t1, "cqo")) {
        if (pass == 1 && (!dyn_emit8(code, 0x48) || !dyn_emit8(code, 0x99))) goto done;
        *out_code_delta = 2;
        ok = true;
        goto done;
    }'''

assert old_ret in s
s = s.replace(old_ret, new_ret, 1)

old_jumps = '''if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") || str_eq_ci(t1, "call")) {
const as_symbol_t* sym = sym_find(t2);
uint64_t target_off = sym ? sym->offset : 0;
uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
if (pass == 1) {
if (!sym) goto done;
if (str_eq_ci(t1, "jmp")) {
if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else if (str_eq_ci(t1, "call")) {
if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else if (str_eq_ci(t1, "je")) {
if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x84) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else {
if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0x85) || !dyn_emit32(code, (uint32_t)rel)) goto done;
}
}
*out_code_delta = inst_sz;
ok = true;
goto done;
}'''

new_jumps = '''if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") ||
    str_eq_ci(t1, "jl") || str_eq_ci(t1, "jle") || str_eq_ci(t1, "jg") || str_eq_ci(t1, "jge") ||
    str_eq_ci(t1, "call")) {
const as_symbol_t* sym = sym_find(t2);
uint64_t target_off = sym ? sym->offset : 0;
uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
if (pass == 1) {
if (!sym) goto done;
if (str_eq_ci(t1, "jmp")) {
if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else if (str_eq_ci(t1, "call")) {
if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else {
uint8_t cc = 0x84;
if (str_eq_ci(t1, "jne")) cc = 0x85;
else if (str_eq_ci(t1, "jl")) cc = 0x8C;
else if (str_eq_ci(t1, "jle")) cc = 0x8E;
else if (str_eq_ci(t1, "jg")) cc = 0x8F;
else if (str_eq_ci(t1, "jge")) cc = 0x8D;
if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, cc) || !dyn_emit32(code, (uint32_t)rel)) goto done;
}
}
*out_code_delta = inst_sz;
ok = true;
goto done;
}
if (str_eq_ci(t1, "imul")) {
int dst = parse_reg64(t2);
int src = parse_reg64(t3);
if (dst < 0 || src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((src >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xAF) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 4;
ok = true;
goto done;
}
if (str_eq_ci(t1, "idiv")) {
int src = parse_reg64(t2);
if (src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | (7 << 3) | (src & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0xF7) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 3;
ok = true;
goto done;
}
if (str_eq_ci(t1, "lea")) {
int dst = parse_reg64(t2);
int base_r = -1; int32_t disp = 0;
if (dst < 0 || !parse_mem_rbp(t3, &base_r, &disp)) goto done;
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8D) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
if (str_eq_ci(t1, "movb")) {
int base_r = -1; int32_t disp = 0;
int src = parse_reg64(t3);
if (src >= 0 && parse_mem_rbp(t2, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x40 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x88) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
goto done;
}
if (str_eq_ci(t1, "movzxb")) {
int dst = parse_reg64(t2);
int base_r = -1; int32_t disp = 0;
if (dst >= 0 && parse_mem_rbp(t3, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xB6) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 3U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
goto done;
}'''

assert old_jumps in s
s = s.replace(old_jumps, new_jumps, 1)

old_mov = '''if (str_eq_ci(t1, "mov")) {
int dst = parse_reg64(t2);
if (dst < 0) goto done;'''

new_mov = '''if (str_eq_ci(t1, "mov")) {
int base_r = -1; int32_t disp = 0;
if (parse_mem_rbp(t2, &base_r, &disp)) {
int src = parse_reg64(t3);
if (src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
int dst = parse_reg64(t2);
if (dst < 0) goto done;
if (parse_mem_rbp(t3, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8B) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}'''

assert old_mov in s
s = s.replace(old_mov, new_mov, 1)

p.write_text(s)
print("as_core.c oppgradert uten feil!")
PY

make -C Programs/Build_Tools/as clean && make -C Programs/Build_Tools/as

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn kompileringsutdataen fra as, så fortsetter vi med Del 2 (cc_core.h + preprosessor & lexer).
AI-svar kan inneholde feil. Finn ut mer
[AS] as.elf er ferdig kompilert og lenket!
[AS] SUKSESS: AS.ELF er oppdatert live pa disk.img!
make: Leaving directory '/home/user/Offentlig/cohai_os_64/Programs/Build_Tools/as'
Del 1 av 5 er 100 % fullført og oppdatert live på disk.img! AS.ELF og libas_core.a støtter nå minneoperander ([rbp - 8], [rax + 0]), imul, idiv, cqo, lea, movb/movzxb og jl/jle/jg/jge.
Del 2 av 5: cc_core.h + Preprosessor & Lexer (cc_lex.c)
Nå oppretter vi mappen Programs/Build_Tools/cc/ med:

    cc_core.h – offentlig grensesnitt som både EDIT.ELF og CC.ELF bruker (cc_compile_to_asm() og cc_compile_to_elf()), pluss interne token-typer.
    cc_lex.c – preprosessor (#include <...> / #include "..." som leser direkte fra VFS /INCLUDE/LIBC/, #define makro-konstanter, stripping av // og /* ... */ kommentarer) og komplett C-lexer.

Kjør denne kommandoen fra rotmappen for å opprette cc_core.h og cc_lex.c:
bash

mkdir -p Programs/Build_Tools/cc

python3 - << 'PY'
import pathlib

cc_core_h = """#ifndef CC_CORE_H
#define CC_CORE_H

#include <stdint.h>
#include <stdbool.h>

typedef void (*cc_log_fn)(const char* msg);

typedef struct {
    bool     success;
    uint32_t lines_compiled;
    uint32_t functions_compiled;
    uint32_t code_bytes;
    uint32_t data_bytes;
} cc_result_t;

/* Kompilerer C-kildekode til x86-64 assembly-tekst (for visning eller videre assemblering).
 * out_asm_text allokeres med malloc() og maa frigjores med free(). */
bool cc_compile_to_asm(const char* src_text,
                       uint32_t src_len,
                       cc_log_fn log_cb,
                       char** out_asm_text,
                       uint32_t* out_asm_len);

/* Kompilerer C-kildekode direkte til en kjorbar 64-bit ELF-binaerfil via libas_core.a.
 * out_elf_buf allokeres med malloc() og maa frigjores med free(). */
bool cc_compile_to_elf(const char* src_text,
                       uint32_t src_len,
                       cc_log_fn log_cb,
                       uint8_t** out_elf_buf,
                       uint32_t* out_elf_size,
                       cc_result_t* out_res);

/* --- Interne lexer/preprosessor-typer delt mellom cc_lex.c og cc_codegen.c --- */
typedef enum {
    TOK_EOF = 0,
    TOK_IDENT,
    TOK_NUM,
    TOK_STR,
    TOK_CHAR,
    /* Nøkkelord */
    TOK_INT,
    TOK_LONG,
    TOK_CHAR_KW,
    TOK_VOID,
    TOK_RETURN,
    TOK_IF,
    TOK_ELSE,
    TOK_WHILE,
    TOK_FOR,
    TOK_BREAK,
    TOK_CONTINUE,
    TOK_SIZEOF,
    TOK_EXTERN,
    TOK_STATIC,
    TOK_CONST,
    TOK_STRUCT,
    TOK_TYPEDEF,
    /* Operatorer og skilletegn */
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_SEMI,
    TOK_COMMA,
    TOK_ASSIGN,
    TOK_PLUS,
    TOK_MINUS,
    TOK_STAR,
    TOK_SLASH,
    TOK_PERCENT,
    TOK_INC,
    TOK_DEC,
    TOK_PLUSEQ,
    TOK_MINUSEQ,
    TOK_EQ,
    TOK_NEQ,
    TOK_LT,
    TOK_LE,
    TOK_GT,
    TOK_GE,
    TOK_ANDAND,
    TOK_OROR,
    TOK_NOT,
    TOK_AMP,
    TOK_PIPE,
    TOK_CARET,
    TOK_TILDE,
    TOK_SHL,
    TOK_SHR,
    TOK_DOT,
    TOK_ARROW,
    TOK_COLON,
    TOK_QMARK
} cc_tok_kind_t;

typedef struct {
    cc_tok_kind_t kind;
    char          text[128];
    int64_t       num_val;
    uint32_t      line;
} cc_token_t;

typedef struct {
    cc_token_t* items;
    uint32_t    count;
    uint32_t    cap;
    uint32_t    pos;
} cc_tok_list_t;

bool cc_preprocess_and_lex(const char* src,
                           uint32_t src_len,
                           cc_log_fn log_cb,
                           cc_tok_list_t* out_list,
                           uint32_t* out_lines);
void cc_tok_list_free(cc_tok_list_t* list);

#endif /* CC_CORE_H */
"""

cc_lex_c = """#include "cc_core.h"
#include "user_fs.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

typedef struct {
    char    name[64];
    char    val[128];
    int64_t num_val;
    bool    is_num;
} cc_macro_t;

static cc_macro_t* g_macros     = NULL;
static uint32_t    g_macro_cnt  = 0;
static uint32_t    g_macro_cap  = 0;

static uint32_t c_strlen(const char* s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static bool c_streq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        a++; b++;
    }
    return *a == *b;
}

static void c_strcpy_n(char* dst, const char* src, uint32_t max_len) {
    uint32_t i = 0;
    if (!dst || max_len == 0) return;
    while (src && src[i] && i + 1U < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\\0';
}

static void macros_reset(void) {
    g_macro_cnt = 0;
}

static void macro_add(const char* name, const char* val) {
    for (uint32_t i = 0; i < g_macro_cnt; i++) {
        if (c_streq(g_macros[i].name, name)) {
            c_strcpy_n(g_macros[i].val, val, 128U);
            return;
        }
    }
    if (g_macro_cnt + 1U > g_macro_cap) {
        uint32_t ncap = (g_macro_cap == 0) ? 32U : (g_macro_cap * 2U);
        cc_macro_t* nb = (cc_macro_t*)malloc(ncap * (uint32_t)sizeof(cc_macro_t));
        if (!nb) return;
        for (uint32_t i = 0; i < g_macro_cnt; i++) nb[i] = g_macros[i];
        if (g_macros) free(g_macros);
        g_macros = nb;
        g_macro_cap = ncap;
    }
    c_strcpy_n(g_macros[g_macro_cnt].name, name, 64U);
    c_strcpy_n(g_macros[g_macro_cnt].val, val, 128U);
    g_macro_cnt++;
}

static const cc_macro_t* macro_find(const char* name) {
    for (uint32_t i = 0; i < g_macro_cnt; i++) {
        if (c_streq(g_macros[i].name, name)) return &g_macros[i];
    }
    return NULL;
}

static bool tok_push(cc_tok_list_t* list, cc_tok_kind_t kind, const char* text, int64_t num_val, uint32_t line) {
    if (list->count + 1U > list->cap) {
        uint32_t ncap = (list->cap == 0) ? 256U : (list->cap * 2U);
        cc_token_t* nb = (cc_token_t*)malloc(ncap * (uint32_t)sizeof(cc_token_t));
        if (!nb) return false;
        for (uint32_t i = 0; i < list->count; i++) nb[i] = list->items[i];
        if (list->items) free(list->items);
        list->items = nb;
        list->cap = ncap;
    }
    cc_token_t* t = &list->items[list->count++];
    t->kind = kind;
    t->num_val = num_val;
    t->line = line;
    c_strcpy_n(t->text, text ? text : "", 128U);
    return true;
}

void cc_tok_list_free(cc_tok_list_t* list) {
    if (list && list->items) free(list->items);
    if (list) {
        list->items = NULL;
        list->count = 0;
        list->cap = 0;
        list->pos = 0;
    }
}

static cc_tok_kind_t lookup_keyword(const char* s) {
    if (c_streq(s, "int") || c_streq(s, "int32_t") || c_streq(s, "uint32_t") || c_streq(s, "short") || c_streq(s, "uint16_t")) return TOK_INT;
    if (c_streq(s, "long") || c_streq(s, "int64_t") || c_streq(s, "uint64_t") || c_streq(s, "size_t") || c_streq(s, "uintptr_t")) return TOK_LONG;
    if (c_streq(s, "char") || c_streq(s, "uint8_t") || c_streq(s, "int8_t") || c_streq(s, "bool") || c_streq(s, "_Bool")) return TOK_CHAR_KW;
    if (c_streq(s, "void")) return TOK_VOID;
    if (c_streq(s, "return")) return TOK_RETURN;
    if (c_streq(s, "if")) return TOK_IF;
    if (c_streq(s, "else")) return TOK_ELSE;
    if (c_streq(s, "while")) return TOK_WHILE;
    if (c_streq(s, "for")) return TOK_FOR;
    if (c_streq(s, "break")) return TOK_BREAK;
    if (c_streq(s, "continue")) return TOK_CONTINUE;
    if (c_streq(s, "sizeof")) return TOK_SIZEOF;
    if (c_streq(s, "extern")) return TOK_EXTERN;
    if (c_streq(s, "static")) return TOK_STATIC;
    if (c_streq(s, "const")) return TOK_CONST;
    if (c_streq(s, "struct")) return TOK_STRUCT;
    if (c_streq(s, "typedef")) return TOK_TYPEDEF;
    return TOK_IDENT;
}

static bool is_alpha_c(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_digit_c(char c) {
    return (c >= '0' && c <= '9');
}

static void lex_buffer(const char* src, uint32_t src_len, int depth, cc_log_fn log_cb, cc_tok_list_t* out_list, uint32_t* out_lines) {
    if (depth > 8 || !src) return;
    uint32_t i = 0;
    uint32_t line = 1;

    while (i < src_len) {
        char c = src[i];

        if (c == '\\n') {
            line++;
            i++;
            continue;
        }
        if (c == ' ' || c == '\\t' || c == '\\r') {
            i++;
            continue;
        }
        /* Kommentarer */
        if (c == '/' && i + 1U < src_len && src[i + 1U] == '/') {
            while (i < src_len && src[i] != '\\n') i++;
            continue;
        }
        if (c == '/' && i + 1U < src_len && src[i + 1U] == '*') {
            i += 2U;
            while (i + 1U < src_len && !(src[i] == '*' && src[i + 1U] == '/')) {
                if (src[i] == '\\n') line++;
                i++;
            }
            if (i + 1U < src_len) i += 2U;
            continue;
        }
        /* Preprosessor-direktiver */
        if (c == '#') {
            i++;
            while (i < src_len && (src[i] == ' ' || src[i] == '\\t')) i++;
            char dir[32];
            uint32_t di = 0;
            while (i < src_len && is_alpha_c(src[i]) && di < 31U) dir[di++] = src[i++];
            dir[di] = '\\0';
            while (i < src_len && (src[i] == ' ' || src[i] == '\\t')) i++;

            if (c_streq(dir, "define")) {
                char mname[64];
                uint32_t mi = 0;
                while (i < src_len && (is_alpha_c(src[i]) || is_digit_c(src[i])) && mi < 63U) {
                    mname[mi++] = src[i++];
                }
                mname[mi] = '\\0';
                while (i < src_len && (src[i] == ' ' || src[i] == '\\t')) i++;
                char mval[128];
                uint32_t vi = 0;
                while (i < src_len && src[i] != '\\n' && src[i] != '\\r' && vi < 127U) {
                    if (src[i] == '/' && i + 1U < src_len && src[i + 1U] == '/') break;
                    mval[vi++] = src[i++];
                }
                while (vi > 0 && (mval[vi - 1U] == ' ' || mval[vi - 1U] == '\\t')) vi--;
                mval[vi] = '\\0';
                if (mi > 0) macro_add(mname, mval);
            } else if (c_streq(dir, "include")) {
                char end_ch = '"';
                if (i < src_len && src[i] == '<') { end_ch = '>'; i++; }
                else if (i < src_len && src[i] == '"') { end_ch = '"'; i++; }
                char inc_name[128];
                uint32_t ii = 0;
                while (i < src_len && src[i] != end_ch && src[i] != '\\n' && ii < 127U) {
                    inc_name[ii++] = src[i++];
                }
                inc_name[ii] = '\\0';

                /* Hopp over standard libc-headere som allerede er innebygd i kompilatoren, men last inn brukerfiler fra VFS */
                bool is_builtin_hdr =
                    c_streq(inc_name, "stdio.h") || c_streq(inc_name, "stdlib.h") ||

Vær forsiktig når du bruker koden
c_streq(inc_name, "string.h") || c_streq(inc_name, "stdint.h") ||
c_streq(inc_name, "stddef.h") || c_streq(inc_name, "stdbool.h") ||
c_streq(inc_name, "ctype.h") || c_streq(inc_name, "stdarg.h");
if (!is_builtin_hdr && ii > 0) {
int32_t fsz = ufs_file_size(inc_name);
if (fsz > 0) {
uint8_t* fbuf = (uint8_t*)malloc((uint32_t)fsz + 2U);
if (fbuf) {
int32_t rd = ufs_read_file(inc_name, fbuf, (uint32_t)fsz);
if (rd > 0) {
fbuf[rd] = '\0';
lex_buffer((const char*)fbuf, (uint32_t)rd, depth + 1, log_cb, out_list, NULL);
}
free(fbuf);
}
}
}
}
while (i < src_len && src[i] != '\n') i++;
continue;
}
/* Streng-literal /
if (c == '"') {
i++;
char sbuf[128];
uint32_t si = 0;
while (i < src_len && src[i] != '"' && src[i] != '\n') {
char ch = src[i++];
if (ch == '\\' && i < src_len) {
char esc = src[i++];
if (esc == 'n') ch = '\n';
else if (esc == 'r') ch = '\r';
else if (esc == 't') ch = '\t';
else if (esc == '0') ch = '\0';
else ch = esc;
}
if (si + 1U < sizeof(sbuf)) sbuf[si++] = ch;
}
sbuf[si] = '\0';
if (i < src_len && src[i] == '"') i++;
tok_push(out_list, TOK_STR, sbuf, (int64_t)si, line);
continue;
}
/ Tegn-literal /
if (c == '\'') {
i++;
int64_t ch = 0;
if (i < src_len) {
if (src[i] == '\\' && i + 1U < src_len) {
i++;
char esc = src[i++];
if (esc == 'n') ch = 10;
else if (esc == 'r') ch = 13;
else if (esc == 't') ch = 9;
else if (esc == '0') ch = 0;
else ch = (unsigned char)esc;
} else {
ch = (unsigned char)src[i++];
}
}
if (i < src_len && src[i] == '\'') i++;
tok_push(out_list, TOK_NUM, "", ch, line);
continue;
}
/ Tall (desimal eller 0x hex) /
if (is_digit_c(c)) {
int64_t val = 0;
if (c == '0' && i + 1U < src_len && (src[i + 1U] == 'x' || src[i + 1U] == 'X')) {
i += 2U;
while (i < src_len) {
char h = src[i];
if (h >= '0' && h <= '9') val = (val << 4) | (h - '0');
else if (h >= 'a' && h <= 'f') val = (val << 4) | (h - 'a' + 10);
else if (h >= 'A' && h <= 'F') val = (val << 4) | (h - 'A' + 10);
else break;
i++;
}
} else {
while (i < src_len && is_digit_c(src[i])) {
val = val * 10 + (src[i] - '0');
i++;
}
}
while (i < src_len && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) i++;
tok_push(out_list, TOK_NUM, "", val, line);
continue;
}
/ Identifikator eller nøkkelord /
if (is_alpha_c(c)) {
char ibuf[128];
uint32_t ii = 0;
while (i < src_len && (is_alpha_c(src[i]) || is_digit_c(src[i])) && ii < 127U) {
ibuf[ii++] = src[i++];
}
ibuf[ii] = '\0';
const cc_macro_t m = macro_find(ibuf);
if (m && m->val[0] != '\0') {
lex_buffer(m->val, c_strlen(m->val), depth + 1, log_cb, out_list, NULL);
continue;
}
cc_tok_kind_t kw = lookup_keyword(ibuf);
tok_push(out_list, kw, ibuf, 0, line);
continue;
}
/* To-tegns og en-tegns operatorer */
char n1 = (i + 1U < src_len) ? src[i + 1U] : '\0';
if (c == '=' && n1 == '=') { tok_push(out_list, TOK_EQ, "==", 0, line); i += 2U; continue; }
if (c == '!' && n1 == '=') { tok_push(out_list, TOK_NEQ, "!=", 0, line); i += 2U; continue; }
if (c == '<' && n1 == '=') { tok_push(out_list, TOK_LE, "<=", 0, line); i += 2U; continue; }
if (c == '>' && n1 == '=') { tok_push(out_list, TOK_GE, ">=", 0, line); i += 2U; continue; }
if (c == '&' && n1 == '&') { tok_push(out_list, TOK_ANDAND, "&&", 0, line); i += 2U; continue; }
if (c == '|' && n1 == '|') { tok_push(out_list, TOK_OROR, "||", 0, line); i += 2U; continue; }
if (c == '+' && n1 == '+') { tok_push(out_list, TOK_INC, "++", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '-') { tok_push(out_list, TOK_DEC, "--", 0, line); i += 2U; continue; }
if (c == '+' && n1 == '=') { tok_push(out_list, TOK_PLUSEQ, "+=", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '=') { tok_push(out_list, TOK_MINUSEQ, "-=", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '>') { tok_push(out_list, TOK_ARROW, "->", 0, line); i += 2U; continue; }
cc_tok_kind_t single = TOK_EOF;
switch (c) {
case '(': single = TOK_LPAREN; break;
case ')': single = TOK_RPAREN; break;
case '{': single = TOK_LBRACE; break;
case '}': single = TOK_RBRACE; break;
case '[': single = TOK_LBRACKET; break;
case ']': single = TOK_RBRACKET; break;
case ';': single = TOK_SEMI; break;
case ',': single = TOK_COMMA; break;
case '=': single = TOK_ASSIGN; break;
case '+': single = TOK_PLUS; break;
case '-': single = TOK_MINUS; break;
case '*': single = TOK_STAR; break;
case '/': single = TOK_SLASH; break;
case '%': single = TOK_PERCENT; break;
case '<': single = TOK_LT; break;
case '>': single = TOK_GT; break;
case '!': single = TOK_NOT; break;
case '&': single = TOK_AMP; break;
case '|': single = TOK_PIPE; break;
case '.': single = TOK_DOT; break;
case ':': single = TOK_COLON; break;
case '?': single = TOK_QMARK; break;
default: break;
}
if (single != TOK_EOF) {
char one[2] = { c, '\0' };
tok_push(out_list, single, one, 0, line);
}
i++;
}
if (out_lines) *out_lines = line;
}
bool cc_preprocess_and_lex(const char* src, uint32_t src_len, cc_log_fn log_cb, cc_tok_list_t* out_list, uint32_t* out_lines) {
if (!src || !out_list) return false;
out_list->items = NULL;
out_list->count = 0;
out_list->cap = 0;
out_list->pos = 0;
macros_reset();
macro_add("NULL", "0");
macro_add("true", "1");
macro_add("false", "0");
macro_add("EOF", "-1");
lex_buffer(src, src_len, 0, log_cb, out_list, out_lines);
return tok_push(out_list, TOK_EOF, "", 0, out_lines ? *out_lines : 1U);
}
"""
pathlib.Path("Programs/Build_Tools/cc/cc_core.h").write_text(cc_core_h)
pathlib.Path("Programs/Build_Tools/cc/cc_lex.c").write_text(cc_lex_c)
print("Del 2 (cc_core.h og cc_lex.c) opprettet!")
PY


<FollowUp>
Kjør **Del 2** over og bekreft at **`cc_core.h`** og **`cc_lex.c`** ble opprettet uten feil, så tar vi **Del 3 (`cc_codegen.c` – Parser & x86-64 kodegenerator)** rett etterpå.
</FollowUp>

AI-svar kan inneholde feil. Finn ut mer
Del 2 (cc_core.h og cc_lex.c) opprettet!
Del 2 er opprettet! Nå tar vi Del 3 av 5: Parser & x86-64 kodegenerator (Programs/Build_Tools/cc/cc_codegen.c).
cc_codegen.c oversetter C-tokens til ren x86-64 assembly som assembleres direkte av as_core.c:

    Innebygd C-runtime: Automatisk _start som kaller main og avslutter rent med int 0x80 (syscall 10), pluss puts, putchar, strlen, strcmp, strcpy, memcpy, memset, malloc, free, print_int og printf (%s, %d, %x, %c, %%) koblet mot kjernens konsoll-syscall (syscall 2 / widget_textbox_print).
    Funksjoner & Variabler: Funksjoner med opptil 6 argumenter (rdi, rsi, rdx, rcx, r8, r9), lokale variabler (int, long, char, pekere *, arrays buf), globale variabler og streng-literaler i .data.
    Uttrykk & Kontrollflyt: Full operatorpresedens (+, -, *, /, %, ==, !=, <, <=, >, >=, &&, ||, !, &var, *ptr, arr[i], ++, --, +=, -=), if/else, while, for, break, continue og return.

Kjør denne kommandoen fra rotmappen for å opprette Programs/Build_Tools/cc/cc_codegen.c:
bash

python3 - << 'PY'
import pathlib

cc_codegen_c = """#include "cc_core.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

typedef struct {
    char*    data;
    uint32_t len;
    uint32_t cap;
} str_buf_t;

static void sb_init(str_buf_t* b, uint32_t cap) {
    b->data = (char*)malloc(cap);
    b->len = 0;
    b->cap = b->data ? cap : 0;
    if (b->data) b->data[0] = '\\0';
}

static void sb_free(str_buf_t* b) {
    if (b && b->data) free(b->data);
    if (b) { b->data = NULL; b->len = 0; b->cap = 0; }
}

static void sb_puts(str_buf_t* b, const char* s) {
    if (!b || !s) return;
    uint32_t slen = 0;
    while (s[slen]) slen++;
    if (b->len + slen + 2U > b->cap) {
        uint32_t ncap = (b->cap == 0) ? 1024U : (b->cap * 2U);
        while (ncap < b->len + slen + 2U) ncap *= 2U;
        char* nb = (char*)malloc(ncap);
        if (!nb) return;
        for (uint32_t i = 0; i < b->len; i++) nb[i] = b->data[i];
        if (b->data) free(b->data);
        b->data = nb;
        b->cap = ncap;
    }
    for (uint32_t i = 0; i < slen; i++) b->data[b->len++] = s[i];
    b->data[b->len] = '\\0';
}

static void sb_put_int(str_buf_t* b, int64_t v) {
    char tmp;
    int idx = 0;
    if (v < 0) {
        sb_puts(b, "-");
        v = -v;
    }
    if (v == 0) {
        sb_puts(b, "0");
        return;
    }
    uint64_t uv = (uint64_t)v;
    while (uv > 0 && idx < 30) {
        tmp[idx++] = (char)('0' + (uv % 10ULL));
        uv /= 10ULL;
    }
    char out;
    int o = 0;
    while (idx > 0) out[o++] = tmp[--idx];
    out[o] = '\\0';
    sb_puts(b, out);
}

typedef struct {
    char    name;
    int32_t rbp_off;
    int     elem_size; /* 1 for char/byte, 8 for int/long/ptr */
    bool    is_array;
    bool    is_global;
} cc_var_t;

typedef struct {
    cc_tok_list_t* toks;
    cc_log_fn      log_cb;
    str_buf_t      code;
    str_buf_t      data;
    cc_var_t       vars;
    uint32_t       var_cnt;
    int32_t        stack_size;
    uint32_t       label_seq;
    uint32_t       str_seq;
    uint32_t       func_cnt;
    uint32_t       cur_func_end_lbl;
    uint32_t       break_lbl;
    uint32_t       cont_lbl;
    bool           had_error;
} cc_ctx_t;

static bool s_eq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) { if (*a != *b) return false; a++; b++; }
    return *a == *b;
}

static void s_copy(char* dst, const char* src, uint32_t max_len) {
    uint32_t i = 0;
    while (src && src[i] && i + 1U < max_len) { dst[i] = src[i]; i++; }
    dst[i] = '\\0';
}

static cc_token_t* peek(cc_ctx_t* c) {
    if (c->toks->pos < c->toks->count) return &c->toks->items[c->toks->pos];
    return &c->toks->items[c->toks->count - 1U];
}

static cc_token_t* peek_n(cc_ctx_t* c, uint32_t n) {
    if (c->toks->pos + n < c->toks->count) return &c->toks->items[c->toks->pos + n];
    return &c->toks->items[c->toks->count - 1U];
}

static cc_token_t* consume(cc_ctx_t* c) {
    cc_token_t* t = peek(c);
    if (c->toks->pos + 1U < c->toks->count) c->toks->pos++;
    return t;
}

static bool match(cc_ctx_t* c, cc_tok_kind_t k) {
    if (peek(c)->kind == k) { consume(c); return true; }
    return false;
}

static void cc_err(cc_ctx_t* c, const char* msg) {
    if (c->had_error) return;
    c->had_error = true;
    if (c->log_cb) {
        c->log_cb("C-kompileringsfeil: ");
        c->log_cb(msg);
        c->log_cb("\\n");
    }
}

static bool is_type_kw(cc_tok_kind_t k) {
    return k == TOK_INT || k == TOK_LONG || k == TOK_CHAR_KW || k == TOK_VOID ||
           k == TOK_CONST || k == TOK_STATIC || k == TOK_EXTERN || k == TOK_STRUCT;
}

static int parse_type_spec(cc_ctx_t* c, int* out_ptr_depth) {
    int base_sz = 8;
    while (peek(c)->kind == TOK_CONST || peek(c)->kind == TOK_STATIC || peek(c)->kind == TOK_EXTERN) consume(c);
    cc_tok_kind_t k = peek(c)->kind;
    if (k == TOK_CHAR_KW) { base_sz = 1; consume(c); }
    else if (k == TOK_INT || k == TOK_LONG || k == TOK_VOID) { base_sz = 8; consume(c); }
    else if (k == TOK_STRUCT) { consume(c); if (peek(c)->kind == TOK_IDENT) consume(c); base_sz = 8; }
    int ptrs = 0;
    while (match(c, TOK_STAR)) ptrs++;
    if (out_ptr_depth) *out_ptr_depth = ptrs;
    return (ptrs > 0) ? 8 : base_sz;
}

static cc_var_t* var_find(cc_ctx_t* c, const char* name) {
    for (int i = (int)c->var_cnt - 1; i >= 0; i--) {
        if (s_eq(c->vars[i].name, name)) return &c->vars[i];
    }
    return NULL;
}

static cc_var_t* var_add_local(cc_ctx_t* c, const char* name, int elem_size, int count, bool is_array) {
    if (c->var_cnt >= 128U) { cc_err(c, "For mange lokale variabler"); return NULL; }
    int total = elem_size * count;
    if (total < 8) total = 8;
    total = (total + 7) & ~7;
    c->stack_size += total;
    cc_var_t* v = &c->vars[c->var_cnt++];
    s_copy(v->name, name, 64U);
    v->rbp_off = -c->stack_size;
    v->elem_size = elem_size;
    v->is_array = is_array;
    v->is_global = false;
    return v;
}

static uint32_t add_string_literal(cc_ctx_t* c, const char* str) {
    uint32_t id = c->str_seq++;
    sb_puts(&c->data, "__str_");
    sb_put_int(&c->data, (int64_t)id);
    sb_puts(&c->data, ": db ");
    for (uint32_t i = 0; str[i] != '\\0'; i++) {
        sb_put_int(&c->data, (int64_t)(unsigned char)str[i]);
        sb_puts(&c->data, ", ");
    }
    sb_puts(&c->data, "0\\n");
    return id;
}

static void emit_lbl(cc_ctx_t* c, const char* prefix, uint32_t id) {
    sb_puts(&c->code, prefix);
    sb_put_int(&c->code, (int64_t)id);
    sb_puts(&c->code, ":\\n");
}

static void emit_jmp(cc_ctx_t* c, const char* op, const char* prefix, uint32_t id) {
    sb_puts(&c->code, "    ");
    sb_puts(&c->code, op);
    sb_puts(&c->code, " ");
    sb_puts(&c->code, prefix);
    sb_put_int(&c->code, (int64_t)id);
    sb_puts(&c->code, "\\n");
}

/* Forward declarations for expression parser */
static void parse_expr(cc_ctx_t* c);
static void parse_stmt(cc_ctx_t* c);

/* Evaluerer adressen til en L-value (variabel, *ptr, arr[idx]) inn i RAX */
static bool parse_lvalue_addr(cc_ctx_t* c, int* out_elem_sz) {
    if (peek(c)->kind == TOK_STAR) {
        consume(c);
        parse_expr(c);
        if (out_elem_sz) *out_elem_sz = 8;
        return true;
    }
    if (peek(c)->kind != TOK_IDENT) return false;
    cc_token_t* id = consume(c);
    cc_var_t* v = var_find(c, id->text);
    if (!v) { cc_err(c, id->text); return false; }

    if (v->is_global) {
        sb_puts(&c->code, "    mov rax, __g_");
        sb_puts(&c->code, v->name);
        sb_puts(&c->code, "\\n");
    } else if (v->is_array) {
        sb_puts(&c->code, "    lea rax, [rbp ");
        sb_put_int(&c->code, (int64_t)v->rbp_off);
        sb_puts(&c->code, "]\\n");
    } else if (peek(c)->kind == TOK_LBRACKET) {
        /* Pekersubskript ptr[idx]: last pekerverdien fra [rbp + off] */
        sb_puts(&c->code, "    mov rax, [rbp ");
        sb_put_int(&c->code, (int64_t)v->rbp_off);
        sb_puts(&c->code, "]\\n");
    } else {
        sb_puts(&c->code, "    lea rax, [rbp ");
        sb_put_int(&c->code, (int64_t)v->rbp_off);
        sb_puts(&c->code, "]\\n");
    }

    int esz = v->elem_size;
    while (match(c, TOK_LBRACKET)) {
        sb_puts(&c->code, "    push rax\\n");
        parse_expr(c);
        if (!match(c, TOK_RBRACKET)) { cc_err(c, "Forventet ]"); return false; }
        if (esz > 1) {
            sb_puts(&c->code, "    mov rcx, ");
            sb_put_int(&c->code, (int64_t)esz);
            sb_puts(&c->code, "\\n    imul rax, rcx\\n");
        }
        sb_puts(&c->code, "    pop rcx\\n    add rax, rcx\\n");
    }
    if (out_elem_sz) *out_elem_sz = esz;
    return true;
}

static void parse_primary(cc_ctx_t* c) {
    cc_token_t* t = peek(c);
    if (t->kind == TOK_NUM) {
        consume(c);
        sb_puts(&c->code, "    mov rax, ");
        sb_put_int(&c->code, t->num_val);
        sb_puts(&c->code, "\\n");
        return;
    }
    if (t->kind == TOK_STR) {
        consume(c);
        uint32_t sid = add_string_literal(c, t->text);
        sb_puts(&c->code, "    mov rax, __str_");
        sb_put_int(&c->code, (int64_t)sid);
        sb_puts(&c->code, "\\n");
        return;
    }
    if (match(c, TOK_LPAREN)) {
        if (is_type_kw(peek(c)->kind)) {
            int pd = 0;
            parse_type_spec(c, &pd);
            if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet ) etter type-cast");
            parse_primary(c);
            return;
        }
        parse_expr(c);
        if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet )");
        return;
    }
    if (match(c, TOK_SIZEOF)) {
        if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter sizeof"); return; }
        int sz = 8;
        if (is_type_kw(peek(c)->kind)) {
            int pd = 0;
            sz = parse_type_spec(c, &pd);
        } else if (peek(c)->kind == TOK_IDENT) {
            cc_token_t* id = consume(c);
            cc_var_t* v = var_find(c, id->text);
            if (v) sz = v->elem_size;
        }
        if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet ) etter sizeof");
        sb_puts(&c->code, "    mov rax, ");
        sb_put_int(&c->code, (int64_t)sz);
        sb_puts(&c->code, "\\n");
        return;
    }
    if (t->kind == TOK_IDENT) {
        /* Funksjonskall: ident(...) */
        if (peek_n(c, 1)->kind == TOK_LPAREN) {
            cc_token_t* fn = consume(c);
            consume(c); /* '(' */
            int argc = 0;
            if (peek(c)->kind != TOK_RPAREN) {
                while (!c->had_error) {
                    parse_expr(c);
                    sb_puts(&c->code, "    push rax\\n");
                    argc++;
                    if (!match(c, TOK_COMMA)) break;
                }
            }
            if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) i funksjonskall"); return; }
            const char* arg_regs = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
            for (int i = argc - 1; i >= 0; i--) {

Vær forsiktig når du bruker koden
if (i < 6) {
sb_puts(&c->code, " pop ");
sb_puts(&c->code, arg_regs[i]);
sb_puts(&c->code, "\n");
} else {
sb_puts(&c->code, " pop rax\n");
}
}
sb_puts(&c->code, " call ");
sb_puts(&c->code, fn->text);
sb_puts(&c->code, "\n");
return;
}
/* Variabel eller array-oppslag /
cc_var_t v = var_find(c, t->text);
if (!v) {
cc_err(c, t->text);
consume(c);
return;
}
bool is_arr_base = v->is_array && peek_n(c, 1)->kind != TOK_LBRACKET;
int esz = 8;
if (!parse_lvalue_addr(c, &esz)) return;
if (!is_arr_base) {
if (esz == 1) sb_puts(&c->code, " movzxb rax, [rax + 0]\n");
else sb_puts(&c->code, " mov rax, [rax + 0]\n");
}
if (match(c, TOK_INC)) {
sb_puts(&c->code, " mov rcx, rax\n add rcx, 1\n");
} else if (match(c, TOK_DEC)) {
sb_puts(&c->code, " mov rcx, rax\n sub rcx, 1\n");
}
return;
}
cc_err(c, "Uventet token i uttrykk");
consume(c);
}
static void parse_unary(cc_ctx_t* c) {
if (match(c, TOK_MINUS)) {
parse_unary(c);
sb_puts(&c->code, " mov rcx, rax\n mov rax, 0\n sub rax, rcx\n");
return;
}
if (match(c, TOK_PLUS)) {
parse_unary(c);
return;
}
if (match(c, TOK_NOT)) {
parse_unary(c);
uint32_t l_zero = c->label_seq++;
uint32_t l_done = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_zero);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_done);
emit_lbl(c, "__L", l_zero);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_done);
return;
}
if (match(c, TOK_AMP)) {
int esz = 8;
parse_lvalue_addr(c, &esz);
return;
}
if (match(c, TOK_STAR)) {
parse_unary(c);
sb_puts(&c->code, " mov rax, [rax + 0]\n");
return;
}
parse_primary(c);
}
static void parse_mul(cc_ctx_t* c) {
parse_unary(c);
while (peek(c)->kind == TOK_STAR || peek(c)->kind == TOK_SLASH || peek(c)->kind == TOK_PERCENT) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_unary(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n");
if (op == TOK_STAR) {
sb_puts(&c->code, " imul rax, rcx\n");
} else if (op == TOK_SLASH) {
sb_puts(&c->code, " cqo\n idiv rcx\n");
} else {
sb_puts(&c->code, " cqo\n idiv rcx\n mov rax, rdx\n");
}
}
}
static void parse_add(cc_ctx_t* c) {
parse_mul(c);
while (peek(c)->kind == TOK_PLUS || peek(c)->kind == TOK_MINUS) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_mul(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n");
if (op == TOK_PLUS) sb_puts(&c->code, " add rax, rcx\n");
else sb_puts(&c->code, " sub rax, rcx\n");
}
}
static void parse_rel(cc_ctx_t* c) {
parse_add(c);
while (peek(c)->kind == TOK_LT || peek(c)->kind == TOK_LE ||
peek(c)->kind == TOK_GT || peek(c)->kind == TOK_GE) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_add(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
const char* jmp_op = "jl";
if (op == TOK_LE) jmp_op = "jle";
else if (op == TOK_GT) jmp_op = "jg";
else if (op == TOK_GE) jmp_op = "jge";
emit_jmp(c, jmp_op, "__L", l_true);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_eq(cc_ctx_t* c) {
parse_rel(c);
while (peek(c)->kind == TOK_EQ || peek(c)->kind == TOK_NEQ) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_rel(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
emit_jmp(c, (op == TOK_EQ) ? "je" : "jne", "__L", l_true);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_and(cc_ctx_t* c) {
parse_eq(c);
while (match(c, TOK_ANDAND)) {
uint32_t l_false = c->label_seq++;
uint32_t l_end = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_false);
parse_eq(c);
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_false);
sb_puts(&c->code, " mov rax, 1\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_false);
sb_puts(&c->code, " mov rax, 0\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_or(cc_ctx_t* c) {
parse_and(c);
while (match(c, TOK_OROR)) {
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "jne", "__L", l_true);
parse_and(c);
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "jne", "__L", l_true);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
/* Sjekker om kommende tokens er en tilordning (x = ..., *p = ..., a[i] = ..., x += ..., x++) /
static bool looks_like_assign(cc_ctx_t c) {
uint32_t save = c->toks->pos;
bool res = false;
if (peek(c)->kind == TOK_STAR) {
while (peek(c)->kind == TOK_STAR) consume(c);
}
if (peek(c)->kind == TOK_IDENT) {
consume(c);
while (peek(c)->kind == TOK_LBRACKET) {
int depth = 1;
consume(c);
while (peek(c)->kind != TOK_EOF && depth > 0) {
if (peek(c)->kind == TOK_LBRACKET) depth++;
else if (peek(c)->kind == TOK_RBRACKET) depth--;
consume(c);
}
}
cc_tok_kind_t k = peek(c)->kind;
if (k == TOK_ASSIGN || k == TOK_PLUSEQ || k == TOK_MINUSEQ || k == TOK_INC || k == TOK_DEC) {
res = true;
}
}
c->toks->pos = save;
return res;
}
static void parse_expr(cc_ctx_t* c) {
if (looks_like_assign(c)) {
int esz = 8;
if (!parse_lvalue_addr(c, &esz)) return;
sb_puts(&c->code, " push rax\n");
cc_tok_kind_t op = consume(c)->kind;
if (op == TOK_INC || op == TOK_DEC) {
sb_puts(&c->code, " pop rcx\n");
if (esz == 1) sb_puts(&c->code, " movzxb rax, [rcx + 0]\n");
else sb_puts(&c->code, " mov rax, [rcx + 0]\n");
if (op == TOK_INC) sb_puts(&c->code, " add rax, 1\n");
else sb_puts(&c->code, " sub rax, 1\n");
if (esz == 1) sb_puts(&c->code, " movb [rcx + 0], rax\n");
else sb_puts(&c->code, " mov [rcx + 0], rax\n");
return;
}
parse_expr(c);
sb_puts(&c->code, " pop rcx\n");
if (op == TOK_PLUSEQ || op == TOK_MINUSEQ) {
sb_puts(&c->code, " mov rdx, [rcx + 0]\n");
if (op == TOK_PLUSEQ) sb_puts(&c->code, " add rdx, rax\n");
else sb_puts(&c->code, " sub rdx, rax\n");
sb_puts(&c->code, " mov rax, rdx\n");
}
if (esz == 1) sb_puts(&c->code, " movb [rcx + 0], rax\n");
else sb_puts(&c->code, " mov [rcx + 0], rax\n");
return;
}
parse_or(c);
}
static void parse_block(cc_ctx_t* c) {
if (!match(c, TOK_LBRACE)) { cc_err(c, "Forventet {"); return; }
uint32_t saved_vars = c->var_cnt;
while (!c->had_error && peek(c)->kind != TOK_RBRACE && peek(c)->kind != TOK_EOF) {
parse_stmt(c);
}
if (!match(c, TOK_RBRACE)) cc_err(c, "Forventet }");
c->var_cnt = saved_vars;
}
static void parse_var_decl(cc_ctx_t* c) {
int ptr_d = 0;
int esz = parse_type_spec(c, &ptr_d);
while (!c->had_error) {
while (match(c, TOK_STAR)) esz = 8;
if (peek(c)->kind != TOK_IDENT) { cc_err(c, "Forventet variabelnavn"); return; }
cc_token_t* id = consume(c);
int count = 1;
bool is_arr = false;
if (match(c, TOK_LBRACKET)) {
is_arr = true;
if (peek(c)->kind == TOK_NUM) {
count = (int)consume(c)->num_val;
if (count <= 0) count = 1;
} else {
count = 64;
}
if (!match(c, TOK_RBRACKET)) { cc_err(c, "Forventet ]"); return; }
}
cc_var_t* v = var_add_local(c, id->text, esz, count, is_arr);
if (!v) return;
if (match(c, TOK_ASSIGN)) {
parse_expr(c);
if (esz == 1 && !is_arr) {
sb_puts(&c->code, " movb [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "], rax\n");
} else {
sb_puts(&c->code, " mov [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "], rax\n");
}
}
if (!match(c, TOK_COMMA)) break;
}
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter deklarasjon");
}
static void parse_stmt(cc_ctx_t* c) {
if (peek(c)->kind == TOK_LBRACE) {
parse_block(c);
return;
}
if (match(c, TOK_SEMI)) return;
if (is_type_kw(peek(c)->kind)) {
parse_var_decl(c);
return;
}
if (match(c, TOK_RETURN)) {
if (peek(c)->kind != TOK_SEMI) {
parse_expr(c);
} else {
sb_puts(&c->code, " mov rax, 0\n");
}
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter return");
emit_jmp(c, "jmp", "__L", c->cur_func_end_lbl);
return;
}
if (match(c, TOK_IF)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter if"); return; }
parse_expr(c);
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) etter if"); return; }
uint32_t l_else = c->label_seq++;
uint32_t l_end = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_else);
parse_stmt(c);
if (match(c, TOK_ELSE)) {
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_else);
parse_stmt(c);
emit_lbl(c, "__L", l_end);
} else {
emit_lbl(c, "__L", l_else);
}
return;
}
if (match(c, TOK_WHILE)) {
uint32_t l_cond = c->label_seq++;
uint32_t l_end = c->label_seq++;
uint32_t prev_b = c->break_lbl, prev_c = c->cont_lbl;
c->break_lbl = l_end;
c->cont_lbl = l_cond;
emit_lbl(c, "__L", l_cond);
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter while"); return; }
parse_expr(c);
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) etter while"); return; }
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_end);
parse_stmt(c);
emit_jmp(c, "jmp", "__L", l_cond);
emit_lbl(c, "__L", l_end);
c->break_lbl = prev_b;
c->cont_lbl = prev_c;
return;
}
if (match(c, TOK_FOR)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter for"); return; }
uint32_t saved_vars = c->var_cnt;
if (is_type_kw(peek(c)->kind)) {
parse_var_decl(c);
} else if (!match(c, TOK_SEMI)) {
parse_expr(c);
match(c, TOK_SEMI);
}
uint32_t l_cond = c->label_seq++;
uint32_t l_step = c->label_seq++;
uint32_t l_body = c->label_seq++;
uint32_t l_end = c->label_seq++;
uint32_t prev_b = c->break_lbl, prev_c = c->cont_lbl;
c->break_lbl = l_end;
c->cont_lbl = l_step;
emit_lbl(c, "__L", l_cond);
if (peek(c)->kind != TOK_SEMI) {
parse_expr(c);
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_end);
}
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", l_body);
emit_lbl(c, "__L", l_step);
if (peek(c)->kind != TOK_RPAREN) {
parse_expr(c);
}
match(c, TOK_RPAREN);
emit_jmp(c, "jmp", "__L", l_cond);
emit_lbl(c, "__L", l_body);
parse_stmt(c);
emit_jmp(c, "jmp", "__L", l_step);
emit_lbl(c, "__L", l_end);
c->break_lbl = prev_b;
c->cont_lbl = prev_c;
c->var_cnt = saved_vars;
return;
}
if (match(c, TOK_BREAK)) {
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", c->break_lbl);
return;
}
if (match(c, TOK_CONTINUE)) {
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", c->cont_lbl);
return;
}
parse_expr(c);
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter uttrykk");
}
static void emit_builtin_runtime(cc_ctx_t* c) {
/* Entry-punkt _start -> kaller main(0, 0) -> avslutter via syscall 10 /
sb_puts(&c->code,
".text\n"
"_start:\n"
" mov rdi, 0\n"
" mov rsi, 0\n"
" call main\n"
" mov rbx, rax\n"
" mov rax, 10\n"
" int 0x80\n"
"__hang:\n"
" hlt\n"
" jmp __hang\n\n"
/ exit(status in rdi) /
"exit:\n"
" mov rbx, rdi\n"
" mov rax, 10\n"
" int 0x80\n"
" jmp __hang\n\n"
/ strlen(s in rdi) -> len in rax /
"strlen:\n"
" mov rax, 0\n"
"__strlen_lp:\n"
" movzxb rcx, [rdi + 0]\n"
" cmp rcx, 0\n"
" je __strlen_done\n"
" add rax, 1\n"
" add rdi, 1\n"
" jmp __strlen_lp\n"
"__strlen_done:\n"
" ret\n\n"
/ puts(s in rdi) -> skriver streng + linjeskift via syscall 2 (sys_print_str) /
"puts:\n"
" push rdi\n"
" mov rbx, rdi\n"
" mov rax, 2\n"
" int 0x80\n"
" pop rdi\n"
" mov rbx, __rt_nl\n"
" mov rax, 2\n"
" int 0x80\n"
" mov rax, 0\n"
" ret\n\n"
/ putchar(c in rdi) /
"putchar:\n"
" mov rcx, __rt_ch\n"
" movb [rcx + 0], rdi\n"
" mov rbx, __rt_ch\n"
" mov rax, 2\n"
" int 0x80\n"
" mov rax, rdi\n"
" ret\n\n"
/ print_int(n in rdi) -> skriver heltall til skjerm /
"print_int:\n"
" push rbp\n"
" mov rbp, rsp\n"
" sub rsp, 64\n"
" mov rax, rdi\n"
" cmp rax, 0\n"
" jge __pi_pos\n"
" push rax\n"
" mov rdi, 45\n"
" call putchar\n"
" pop rcx\n"
" mov rax, 0\n"
" sub rax, rcx\n"
"__pi_pos:\n"
" lea rsi, [rbp - 8]\n"
" mov r8, 0\n"
" movb [rsi + 0], r8\n"
" cmp rax, 0\n"
" jne __pi_loop\n"
" sub rsi, 1\n"
" mov r8, 48\n"
" movb [rsi + 0], r8\n"
" jmp __pi_out\n"
"__pi_loop:\n"
" cmp rax, 0\n"
" je __pi_out\n"
" sub rsi, 1\n"
" mov rcx, 10\n"
" cqo\n"
" idiv rcx\n"
" add rdx, 48\n"
" movb [rsi + 0], rdx\n"
" jmp __pi_loop\n"
"__pi_out:\n"
" mov rbx, rsi\n"
" mov rax, 2\n"
" int 0x80\n"
" mov rsp, rbp\n"
" pop rbp\n"
" ret\n\n"
/ printf(fmt in rdi, a1 in rsi, a2 in rdx, a3 in rcx) /
"printf:\n"
" push rbp\n"
" mov rbp, rsp\n"
" sub rsp, 64\n"
" mov [rbp - 8], rdi\n"
" mov [rbp - 16], rsi\n"
" mov [rbp - 24], rdx\n"
" mov [rbp - 32], rcx\n"
" mov rax, 1\n"
" mov [rbp - 40], rax\n"
"__pf_lp:\n"
" mov rdi, [rbp - 8]\n"
" movzxb rax, [rdi + 0]\n"
" cmp rax, 0\n"
" je __pf_done\n"
" cmp rax, 37\n"
" je __pf_fmt\n"
" mov rdi, rax\n"
" call putchar\n"
" mov rdi, [rbp - 8]\n"
" add rdi, 1\n"
" mov [rbp - 8], rdi\n"
" jmp __pf_lp\n"
"__pf_fmt:\n"
" mov rdi, [rbp - 8]\n"
" add rdi, 1\n"
" mov [rbp - 8], rdi\n"
" movzxb rax, [rdi + 0]\n"
" cmp rax, 0\n"
" je __pf_done\n"
" cmp rax, 37\n"
" jne __pf_not_pct\n"
" mov rdi, 37\n"
" call putchar\n"
" jmp __pf_next\n"
"__pf_not_pct:\n"
" mov rcx, [rbp - 40]\n"
" mov rdx, rcx\n"
" add rdx, 1\n"
" mov [rbp - 40], rdx\n"
" mov r8, 0\n"
" cmp rcx, 1\n"
" jne __pf_a2\n"
" mov r8, [rbp - 16]\n"
" jmp __pf_dispatch\n"
"__pf_a2:\n"
" cmp rcx, 2\n"
" jne __pf_a3\n"
" mov r8, [rbp - 24]\n"
" jmp __pf_dispatch\n"
"__pf_a3:\n"
" mov r8, [rbp - 32]\n"
"__pf_dispatch:\n"
" cmp rax, 115\n"
" jne __pf_chk_d\n"
" mov rbx, r8\n"
" mov rax, 2\n"
" int 0x80\n"
" jmp __pf_next\n"
"__pf_chk_d:\n"
" cmp rax, 100\n"
" jne __pf_chk_c\n"
" mov rdi, r8\n"
" call print_int\n"
" jmp __pf_next\n"
"__pf_chk_c:\n"
" mov rdi, r8\n"
" call putchar\n"
"__pf_next:\n"
" mov rdi, [rbp - 8]\n"
" add rdi, 1\n"
" mov [rbp - 8], rdi\n"
" jmp __pf_lp\n"
"__pf_done:\n"
" mov rax, 0\n"
" mov rsp, rbp\n"
" pop rbp\n"
" ret\n\n"
/ malloc(bytes in rdi) -> syscall 16 /
"malloc:\n"
" mov rbx, rdi\n"
" mov rax, 16\n"
" int 0x80\n"
" ret\n\n"
/ free(ptr in rdi) -> syscall 17 */
"free:\n"
" mov rbx, rdi\n"
" mov rax, 17\n"
" int 0x80\n"
" ret\n\n"
);
sb_puts(&c->data,
".data\n"
"__rt_nl: db 10, 0\n"
"__rt_ch: db 0, 0\n"
);
}
static void parse_top_level(cc_ctx_t* c) {
while (!c->had_error && peek(c)->kind != TOK_EOF) {
if (match(c, TOK_SEMI)) continue;
if (match(c, TOK_TYPEDEF)) {
while (peek(c)->kind != TOK_SEMI && peek(c)->kind != TOK_EOF) consume(c);
match(c, TOK_SEMI);
continue;
}
int pd = 0;
int esz = parse_type_spec(c, &pd);
if (peek(c)->kind != TOK_IDENT) { cc_err(c, "Forventet funksjons- eller variabelnavn"); return; }
cc_token_t* name = consume(c);
/* Funksjonsdefinisjon eller prototype /
if (match(c, TOK_LPAREN)) {
uint32_t saved_vars = c->var_cnt;
c->stack_size = 0;
const char param_names;
int param_esz;
int param_cnt = 0;
if (!match(c, TOK_RPAREN)) {
if (peek(c)->kind == TOK_VOID && peek_n(c, 1)->kind == TOK_RPAREN) {
consume(c);
match(c, TOK_RPAREN);
} else {
while (!c->had_error) {
int ppd = 0;
int pesz = parse_type_spec(c, &ppd);
if (peek(c)->kind == TOK_IDENT && param_cnt < 6) {
s_copy(param_names[param_cnt], consume(c)->text, 64U);
param_esz[param_cnt] = pesz;
param_cnt++;
}
if (!match(c, TOK_COMMA)) break;
}
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) i parameterliste"); return; }
}
}
/* Kun prototype (f.eks. extern void foo(int x);) */
if (match(c, TOK_SEMI)) {
c->var_cnt = saved_vars;
continue;
}
/* Funksjonskropp */
c->func_cnt++;
uint32_t end_lbl = c->label_seq++;
c->cur_func_end_lbl = end_lbl;
sb_puts(&c->code, name->text);
sb_puts(&c->code, ":\n push rbp\n mov rbp, rsp\n sub rsp, 512\n");
const char* arg_regs = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
for (int i = 0; i < param_cnt; i++) {
cc_var_t* pv = var_add_local(c, param_names[i], param_esz[i], 1, false);
if (pv) {
sb_puts(&c->code, " mov [rbp ");
sb_put_int(&c->code, (int64_t)pv->rbp_off);
sb_puts(&c->code, "], ");
sb_puts(&c->code, arg_regs[i]);
sb_puts(&c->code, "\n");
}
}
parse_block(c);
sb_puts(&c->code, " mov rax, 0\n");
emit_lbl(c, "__L", end_lbl);
sb_puts(&c->code, " mov rsp, rbp\n pop rbp\n ret\n\n");
c->var_cnt = saved_vars;
continue;
}
/* Global variabel /
int64_t init_val = 0;
if (match(c, TOK_ASSIGN)) {
if (peek(c)->kind == TOK_NUM) init_val = consume(c)->num_val;
else if (peek(c)->kind == TOK_MINUS && peek_n(c, 1)->kind == TOK_NUM) {
consume(c);
init_val = -consume(c)->num_val;
}
}
match(c, TOK_SEMI);
if (c->var_cnt < 128U) {
cc_var_t gv = &c->vars[c->var_cnt++];
s_copy(gv->name, name->text, 64U);
gv->rbp_off = 0;
gv->elem_size = esz;
gv->is_array = false;
gv->is_global = true;
sb_puts(&c->data, "_g");
sb_puts(&c->data, name->text);
sb_puts(&c->data, ": db ");
for (int b = 0; b < 8; b++) {
sb_put_int(&c->data, (init_val >> (b * 8)) & 0xFF);
if (b < 7) sb_puts(&c->data, ", ");
}
sb_puts(&c->data, "\n");
}
}
}
bool cc_compile_to_asm(const char* src_text,
uint32_t src_len,
cc_log_fn log_cb,
char** out_asm_text,
uint32_t* out_asm_len) {
if (!src_text || src_len == 0 || !out_asm_text || !out_asm_len) return false;
cc_tok_list_t toks;
uint32_t lines = 0;
if (!cc_preprocess_and_lex(src_text, src_len, log_cb, &toks, &lines)) {
return false;
}
cc_ctx_t ctx;
ctx.toks = &toks;
ctx.log_cb = log_cb;
ctx.var_cnt = 0;
ctx.stack_size = 0;
ctx.label_seq = 1;
ctx.str_seq = 1;
ctx.func_cnt = 0;
ctx.cur_func_end_lbl = 0;
ctx.break_lbl = 0;
ctx.cont_lbl = 0;
ctx.had_error = false;
sb_init(&ctx.code, 4096U);
sb_init(&ctx.data, 1024U);
emit_builtin_runtime(&ctx);
parse_top_level(&ctx);
cc_tok_list_free(&toks);
if (ctx.had_error) {
sb_free(&ctx.code);
sb_free(&ctx.data);
return false;
}
str_buf_t full;
sb_init(&full, ctx.code.len + ctx.data.len + 64U);
sb_puts(&full, ctx.code.data);
sb_puts(&full, "\n");
sb_puts(&full, ctx.data.data);
sb_free(&ctx.code);
sb_free(&ctx.data);
*out_asm_text = full.data;
*out_asm_len = full.len;
return true;
}
"""
pathlib.Path("Programs/Build_Tools/cc/cc_codegen.c").write_text(cc_codegen_c)
print("Del 3 (cc_codegen.c) opprettet!")
PY


<FollowUp>
Kjør **Del 3** over og bekreft at **`cc_codegen.c`** ble opprettet uten feil, så tar vi **Del 4 (`cc_core.c` + CLI `cc.c` + `cc/makefile` og kompilering av `libcc_core.a` og `CC.ELF`)** rett etterpå.
</FollowUp>

AI-svar kan inneholde feil. Finn ut mer
Del 3 (cc_codegen.c) opprettet!
Del 3 er opprettet! Nå tar vi Del 4 av 5: Koblingsfil (cc_core.c) + lettvekts CLI (cc.c) + Programs/Build_Tools/cc/makefile og bygger både libcc_core.a (for EDIT.ELF) og CC.ELF (for SHELL.ELF).
(Merk: Jeg legger eksplisitte array-størrelser på et par lokale buffere i cc_core.h, cc_lex.c og cc_codegen.c i samme sleng slik at GCC bygger 100 % rent uten noen advarsler eller feil.)
Kjør denne kommandoen fra rotmappen for å opprette cc_core.c, cc.c og makefile, og kompilere libcc_core.a + CC.ELF:
bash

python3 - << 'PY'
import pathlib

# 1. Sikre eksplisitte array-storrelser i cc_core.h, cc_lex.c og cc_codegen.c
h = pathlib.Path("Programs/Build_Tools/cc/cc_core.h")
hs = h.read_text().replace("char          text;", "char          text[128];")
h.write_text(hs)

lx = pathlib.Path("Programs/Build_Tools/cc/cc_lex.c")
lxs = lx.read_text()
lxs = lxs.replace("    char    name;\n    char    val;", "    char    name[64];\n    char    val[128];")
lxs = lxs.replace("char dir;", "char dir[32];")
lxs = lxs.replace("char mname;", "char mname[64];")
lxs = lxs.replace("char mval;", "char mval[128];")
lxs = lxs.replace("char inc_name;", "char inc_name[128];")
lxs = lxs.replace("char sbuf;", "char sbuf[128];")
lxs = lxs.replace("char ibuf;", "char ibuf[128];")
lxs = lxs.replace("if (m && m->val != '\\0')", "if (m && m->val[0] != '\\0')")
lxs = lxs.replace("char one = { c, '\\0' };", "char one[2] = { c, '\\0' };")
lx.write_text(lxs)

cg = pathlib.Path("Programs/Build_Tools/cc/cc_codegen.c")
cgs = cg.read_text()
cgs = cgs.replace("if (b->data) b->data = '\\0';", "if (b->data) b->data[0] = '\\0';")
cgs = cgs.replace("char tmp;", "char tmp[32];")
cgs = cgs.replace("char out;", "char out[32];")
cgs = cgs.replace("    char    name;\n    int32_t rbp_off;", "    char    name[64];\n    int32_t rbp_off;")
cgs = cgs.replace("    cc_var_t       vars;", "    cc_var_t       vars[128];")
cgs = cgs.replace('const char* arg_regs = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };',
                  'const char* arg_regs[6] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };')
cgs = cgs.replace("const char* param_names;\n            int param_esz;",
                  "char param_names[6][64];\n            int param_esz[6];")
cg.write_text(cgs)

# 2. Programs/Build_Tools/cc/cc_core.c
cc_core_c = """#include "cc_core.h"
#include "as_core.h"
#include <stddef.h>

extern void free(void* ptr);

bool cc_compile_to_elf(const char* src_text,
                       uint32_t src_len,
                       cc_log_fn log_cb,
                       uint8_t** out_elf_buf,
                       uint32_t* out_elf_size,
                       cc_result_t* out_res) {
    if (!src_text || src_len == 0 || !out_elf_buf || !out_elf_size) return false;

    char* asm_text = NULL;
    uint32_t asm_len = 0;
    if (!cc_compile_to_asm(src_text, src_len, log_cb, &asm_text, &asm_len)) {
        return false;
    }

    as_result_t ares;
    ares.success = false;
    ares.lines_assembled = 0;
    ares.code_bytes = 0;
    ares.data_bytes = 0;
    ares.symbol_count = 0;

    bool ok = as_assemble_to_elf(asm_text, asm_len, log_cb, out_elf_buf, out_elf_size, &ares);
    free(asm_text);

    if (out_res) {
        out_res->success            = ok;
        out_res->lines_compiled     = ares.lines_assembled;
        out_res->functions_compiled = 0;
        out_res->code_bytes         = ares.code_bytes;
        out_res->data_bytes         = ares.data_bytes;
    }
    return ok;
}
"""

# 3. Programs/Build_Tools/cc/cc.c (Lettvekts CLI-wrapper for SHELL.ELF uten egen GUI)
cc_c = """#include "cc_core.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  widget_textbox_print(const char* tekst);
extern void  io_refresh_screen(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

static void cli_log(const char* msg) {
    if (!msg) return;
    widget_textbox_print(msg);
    io_refresh_screen();
}

static void trim_ws(char* s) {
    if (!s) return;
    uint32_t len = 0;
    while (s[len]) len++;
    while (len > 0 && (s[len - 1U] == ' ' || s[len - 1U] == '\\t' || s[len - 1U] == '\\r' || s[len - 1U] == '\\n')) {
        s[--len] = '\\0';
    }
}

int main(void) {
    char cmd[256];
    for (uint32_t i = 0; i < sizeof(cmd); i++) cmd[i] = '\\0';

    int32_t csz = ufs_file_size("/TMP/CMDLINE.TXT");
    if (csz <= 0) {
        cli_log("[CC] Bruk: CC.ELF <fil.c> [ut.elf]\\n");
        return 1;
    }
    uint32_t to_rd = (csz < 250) ? (uint32_t)csz : 250U;
    int32_t rd = ufs_read_file("/TMP/CMDLINE.TXT", (uint8_t*)cmd, to_rd);
    if (rd <= 0) {
        cli_log("[CC] Klarte ikke lese /TMP/CMDLINE.TXT\\n");
        return 1;
    }
    cmd[rd] = '\\0';
    trim_ws(cmd);

    char* in_path = cmd;
    while (*in_path == ' ' || *in_path == '\\t') in_path++;
    if (*in_path == '\\0') {
        cli_log("[CC] Ingen kildefil oppgitt.\\n");
        return 1;
    }

    char* out_path = NULL;
    char* p = in_path;
    while (*p && *p != ' ' && *p != '\\t') p++;
    if (*p != '\\0') {
        *p++ = '\\0';
        while (*p == ' ' || *p == '\\t') p++;
        if (*p != '\\0') out_path = p;
    }

    char auto_out[256];
    if (!out_path) {
        uint32_t i = 0;
        while (in_path[i] && i < 245U) { auto_out[i] = in_path[i]; i++; }
        auto_out[i] = '\\0';
        int dot = -1;
        for (uint32_t j = 0; auto_out[j]; j++) {
            if (auto_out[j] == '.') dot = (int)j;
        }
        if (dot >= 0) auto_out[dot] = '\\0';
        uint32_t k = 0;
        while (auto_out[k]) k++;
        auto_out[k++] = '.'; auto_out[k++] = 'E'; auto_out[k++] = 'L'; auto_out[k++] = 'F'; auto_out[k] = '\\0';
        out_path = auto_out;
    }

    int32_t src_sz = ufs_file_size(in_path);
    if (src_sz <= 0) {
        cli_log("[CC] Fant ikke kildefil: ");
        cli_log(in_path);
        cli_log("\\n");
        return 1;
    }

    char* src_buf = (char*)malloc((uint32_t)src_sz + 4U);
    if (!src_buf) return 1;
    int32_t srd = ufs_read_file(in_path, (uint8_t*)src_buf, (uint32_t)src_sz);
    if (srd <= 0) { free(src_buf); return 1; }
    src_buf[srd] = '\\0';

    cli_log("[CC] Kompilerer ");
    cli_log(in_path);
    cli_log(" -> ");
    cli_log(out_path);
    cli_log(" ...\\n");

    uint8_t* elf_buf = NULL;
    uint32_t elf_sz = 0;
    cc_result_t res;
    if (!cc_compile_to_elf(src_buf, (uint32_t)srd, cli_log, &elf_buf, &elf_sz, &res)) {
        cli_log("[CC] Kompilering feilet.\\n");
        free(src_buf);
        return 1;
    }
    free(src_buf);

    if (!ufs_write_file(out_path, elf_buf, elf_sz)) {
        cli_log("[CC] Klarte ikke lagre ELF-fil.\\n");
        free(elf_buf);
        return 1;
    }
    free(elf_buf);

    cli_log("[CC] SUKSESS! Ferdig ELF generert.\\n");
    return 0;
}
"""

# 4. Programs/Build_Tools/cc/makefile (med ekte TAB-tegn)
cc_mk = """CROSS_BIN ?= /home/user/opt/cross64/bin/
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
\t$(CC) $(CFLAGS) -c cc_lex.c -o cc_lex.o

cc_codegen.o: cc_codegen.c cc_core.h
\t$(CC) $(CFLAGS) -c cc_codegen.c -o cc_codegen.o

cc_core.o: cc_core.c cc_core.h ../as/as_core.h
\t$(CC) $(CFLAGS) -c cc_core.c -o cc_core.o

$(LOCAL_LIB): cc_lex.o cc_codegen.o cc_core.o
\t$(AR) rcs $(LOCAL_LIB) cc_lex.o cc_codegen.o cc_core.o

cc.o: cc.c cc_core.h
\t$(CC) $(CFLAGS) -c cc.c -o cc.o

$(TARGET): cc.o $(LOCAL_LIB) ../as/libas_core.a
\t$(LD) $(LDFLAGS) cc.o $(LOCAL_LIB) $(LIBS) -o $(TARGET)
\t@echo "[CC] cc.elf og libcc_core.a er ferdig kompilert!"

deploy: $(TARGET)
\t@if [ -f "$(DISK_IMG)" ]; then if command -v mcopy >/dev/null 2>&1; then MTOOLS_SKIP_CHECK=1 mmd -D s -i $(DISK_IMG)@@5243392 ::/PROGRAMS/TOOLS 2>/dev/null || true; MTOOLS_SKIP_CHECK=1 mcopy -D o -o -i $(DISK_IMG)@@5243392 $(TARGET) ::/PROGRAMS/TOOLS/CC.ELF; echo "[CC] SUKSESS: CC.ELF er oppdatert live pa disk.img!"; fi; fi

clean:
\trm -f cc.o cc_lex.o cc_codegen.o cc_core.o $(LOCAL_LIB) $(TARGET)
"""

pathlib.Path("Programs/Build_Tools/cc/cc_core.c").write_text(cc_core_c)
pathlib.Path("Programs/Build_Tools/cc/cc.c").write_text(cc_c)
pathlib.Path("Programs/Build_Tools/cc/makefile").write_text(cc_mk)
print("Del 4 filer opprettet!")
PY

make -C Programs/Build_Tools/cc clean && make -C Programs/Build_Tools/cc

Vær forsiktig når du bruker koden
Kjør Del 4 over og lim inn kompileringsutdataen fra cc, så tar vi Del 5 (integrasjon i EDIT.ELF og makefile) som siste steg.
AI-svar kan inneholde feil. Finn ut mer
cc_lex.c: In function 'lex_buffer':
cc_lex.c:215:12: warning: null character(s) preserved in literal
  215 | fbuf[rd] = ' ';
      |            ^
cc_lex.c:223:33: warning: missing terminating ' character
  223 | while (i < src_len && src[i] != '
      |                                 ^
cc_lex.c:223:33: error: missing terminating ' character
cc_lex.c:224:1: warning: missing terminating ' character
  224 | ') i++;
      | ^
cc_lex.c:224:1: error: missing terminating ' character
  224 | ') i++;
      | ^~~~~~~
cc_lex.c:225:1: error: expected expression before 'continue'
  225 | continue;
      | ^~~~~~~~
cc_lex.c:226:1: error: expected expression before '}' token
  226 | }
      | ^
cc_lex.c:313:1: warning: '/*' within comment [-Wcomment]
  313 | /* To-tegns og en-tegns operatorer */
cc_lex.c:314:46: warning: null character(s) preserved in literal
  314 | char n1 = (i + 1U < src_len) ? src[i + 1U] : ' ';
      |                                              ^
cc_lex.c:353:20: warning: null character(s) preserved in literal
  353 | char one[2] = { c, ' ' };
      |                    ^
cc_lex.c: At top level:
cc_lex.c:104:22: warning: 'lookup_keyword' defined but not used [-Wunused-function]
  104 | static cc_tok_kind_t lookup_keyword(const char* s) {
      |                      ^~~~~~~~~~~~~~
cc_lex.c:69:26: warning: 'macro_find' defined but not used [-Wunused-function]
   69 | static const cc_macro_t* macro_find(const char* name) {
      |                          ^~~~~~~~~~
cc_lex.c:19:17: warning: 'c_strlen' defined but not used [-Wunused-function]
   19 | static uint32_t c_strlen(const char* s) {
      |                 ^~~~~~~~
make: *** [makefile:25: cc_lex.o] Error 1
make: Leaving directory '/home/user/Offentlig/cohai_os_64/Programs/Build_Tools/cc'
Ahaa! I Python-strengen """...""" ble \n og \0 tolket av Python som faktiske linjeskift og NUL-bytes i stedet for \n og \0 i C-kilden (fordi rå-streng r"""...""" ikke ble brukt).
Ved å bruke r"""...""" i Python beholdes hvert eneste \n og \0 nøyaktig slik C-kompilatoren skal ha det!
Kjør denne kommandoen for å skrive cc_lex.c, cc_codegen.c og cc.c med r"""...""" og kompilere libcc_core.a + CC.ELF:
bash

python3 - << 'PY'
import pathlib

cc_lex_c = r"""#include "cc_core.h"
#include "user_fs.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

typedef struct {
    char    name;
    char    val;
    int64_t num_val;
    bool    is_num;
} cc_macro_t;

static cc_macro_t* g_macros     = NULL;
static uint32_t    g_macro_cnt  = 0;
static uint32_t    g_macro_cap  = 0;

static uint32_t c_strlen(const char* s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static bool c_streq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        a++; b++;
    }
    return *a == *b;
}

static void c_strcpy_n(char* dst, const char* src, uint32_t max_len) {
    uint32_t i = 0;
    if (!dst || max_len == 0) return;
    while (src && src[i] && i + 1U < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void macros_reset(void) {
    g_macro_cnt = 0;
}

static void macro_add(const char* name, const char* val) {
    for (uint32_t i = 0; i < g_macro_cnt; i++) {
        if (c_streq(g_macros[i].name, name)) {
            c_strcpy_n(g_macros[i].val, val, 128U);
            return;
        }
    }
    if (g_macro_cnt + 1U > g_macro_cap) {
        uint32_t ncap = (g_macro_cap == 0) ? 32U : (g_macro_cap * 2U);
        cc_macro_t* nb = (cc_macro_t*)malloc(ncap * (uint32_t)sizeof(cc_macro_t));
        if (!nb) return;
        for (uint32_t i = 0; i < g_macro_cnt; i++) nb[i] = g_macros[i];
        if (g_macros) free(g_macros);
        g_macros = nb;
        g_macro_cap = ncap;
    }
    c_strcpy_n(g_macros[g_macro_cnt].name, name, 64U);
    c_strcpy_n(g_macros[g_macro_cnt].val, val, 128U);
    g_macro_cnt++;
}

static const cc_macro_t* macro_find(const char* name) {
    for (uint32_t i = 0; i < g_macro_cnt; i++) {
        if (c_streq(g_macros[i].name, name)) return &g_macros[i];
    }
    return NULL;
}

static bool tok_push(cc_tok_list_t* list, cc_tok_kind_t kind, const char* text, int64_t num_val, uint32_t line) {
    if (list->count + 1U > list->cap) {
        uint32_t ncap = (list->cap == 0) ? 256U : (list->cap * 2U);
        cc_token_t* nb = (cc_token_t*)malloc(ncap * (uint32_t)sizeof(cc_token_t));
        if (!nb) return false;
        for (uint32_t i = 0; i < list->count; i++) nb[i] = list->items[i];
        if (list->items) free(list->items);
        list->items = nb;
        list->cap = ncap;
    }
    cc_token_t* t = &list->items[list->count++];
    t->kind = kind;
    t->num_val = num_val;
    t->line = line;
    c_strcpy_n(t->text, text ? text : "", 128U);
    return true;
}

void cc_tok_list_free(cc_tok_list_t* list) {
    if (list && list->items) free(list->items);
    if (list) {
        list->items = NULL;
        list->count = 0;
        list->cap = 0;
        list->pos = 0;
    }
}

static cc_tok_kind_t lookup_keyword(const char* s) {
    if (c_streq(s, "int") || c_streq(s, "int32_t") || c_streq(s, "uint32_t") || c_streq(s, "short") || c_streq(s, "uint16_t")) return TOK_INT;
    if (c_streq(s, "long") || c_streq(s, "int64_t") || c_streq(s, "uint64_t") || c_streq(s, "size_t") || c_streq(s, "uintptr_t")) return TOK_LONG;
    if (c_streq(s, "char") || c_streq(s, "uint8_t") || c_streq(s, "int8_t") || c_streq(s, "bool") || c_streq(s, "_Bool")) return TOK_CHAR_KW;
    if (c_streq(s, "void")) return TOK_VOID;
    if (c_streq(s, "return")) return TOK_RETURN;
    if (c_streq(s, "if")) return TOK_IF;
    if (c_streq(s, "else")) return TOK_ELSE;
    if (c_streq(s, "while")) return TOK_WHILE;
    if (c_streq(s, "for")) return TOK_FOR;
    if (c_streq(s, "break")) return TOK_BREAK;
    if (c_streq(s, "continue")) return TOK_CONTINUE;
    if (c_streq(s, "sizeof")) return TOK_SIZEOF;
    if (c_streq(s, "extern")) return TOK_EXTERN;
    if (c_streq(s, "static")) return TOK_STATIC;
    if (c_streq(s, "const")) return TOK_CONST;
    if (c_streq(s, "struct")) return TOK_STRUCT;
    if (c_streq(s, "typedef")) return TOK_TYPEDEF;
    return TOK_IDENT;
}

static bool is_alpha_c(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_digit_c(char c) {
    return (c >= '0' && c <= '9');
}

static void lex_buffer(const char* src, uint32_t src_len, int depth, cc_log_fn log_cb, cc_tok_list_t* out_list, uint32_t* out_lines) {
    if (depth > 8 || !src) return;
    uint32_t i = 0;
    uint32_t line = 1;

    while (i < src_len) {
        char c = src[i];

        if (c == '\n') {
            line++;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == '/' && i + 1U < src_len && src[i + 1U] == '/') {
            while (i < src_len && src[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1U < src_len && src[i + 1U] == '*') {
            i += 2U;
            while (i + 1U < src_len && !(src[i] == '*' && src[i + 1U] == '/')) {
                if (src[i] == '\n') line++;
                i++;
            }
            if (i + 1U < src_len) i += 2U;
            continue;
        }
        if (c == '#') {
            i++;
            while (i < src_len && (src[i] == ' ' || src[i] == '\t')) i++;
            char dir;
            uint32_t di = 0;
            while (i < src_len && is_alpha_c(src[i]) && di < 31U) dir[di++] = src[i++];
            dir[di] = '\0';
            while (i < src_len && (src[i] == ' ' || src[i] == '\t')) i++;

            if (c_streq(dir, "define")) {
                char mname;
                uint32_t mi = 0;
                while (i < src_len && (is_alpha_c(src[i]) || is_digit_c(src[i])) && mi < 63U) {
                    mname[mi++] = src[i++];
                }
                mname[mi] = '\0';
                while (i < src_len && (src[i] == ' ' || src[i] == '\t')) i++;
                char mval;
                uint32_t vi = 0;
                while (i < src_len && src[i] != '\n' && src[i] != '\r' && vi < 127U) {
                    if (src[i] == '/' && i + 1U < src_len && src[i + 1U] == '/') break;
                    mval[vi++] = src[i++];
                }
                while (vi > 0 && (mval[vi - 1U] == ' ' || mval[vi - 1U] == '\t')) vi--;
                mval[vi] = '\0';
                if (mi > 0) macro_add(mname, mval);
            } else if (c_streq(dir, "include")) {
                char end_ch = '"';
                if (i < src_len && src[i] == '<') { end_ch = '>'; i++; }
                else if (i < src_len && src[i] == '"') { end_ch = '"'; i++; }
                char inc_name;
                uint32_t ii = 0;
                while (i < src_len && src[i] != end_ch && src[i] != '\n' && ii < 127U) {
                    inc_name[ii++] = src[i++];
                }
                inc_name[ii] = '\0';

                bool is_builtin_hdr =
                    c_streq(inc_name, "stdio.h") || c_streq(inc_name, "stdlib.h") ||
                    c_streq(inc_name, "string.h") || c_streq(inc_name, "stdint.h") ||
                    c_streq(inc_name, "stddef.h") || c_streq(inc_name, "stdbool.h") ||
                    c_streq(inc_name, "ctype.h") || c_streq(inc_name, "stdarg.h");
                if (!is_builtin_hdr && ii > 0) {
                    int32_t fsz = ufs_file_size(inc_name);
                    if (fsz > 0) {
                        uint8_t* fbuf = (uint8_t*)malloc((uint32_t)fsz + 2U);
                        if (fbuf) {
                            int32_t rd = ufs_read_file(inc_name, fbuf, (uint32_t)fsz);
                            if (rd > 0) {
                                fbuf[rd] = '\0';
                                lex_buffer((const char*)fbuf, (uint32_t)rd, depth + 1, log_cb, out_list, NULL);
                            }
                            free(fbuf);
                        }
                    }
                }
            }
            while (i < src_len && src[i] != '\n') i++;
            continue;
        }
        if (c == '"') {
            i++;
            char sbuf;
            uint32_t si = 0;
            while (i < src_len && src[i] != '"' && src[i] != '\n') {
                char ch = src[i++];
                if (ch == '\\' && i < src_len) {
                    char esc = src[i++];
                    if (esc == 'n') ch = '\n';
                    else if (esc == 'r') ch = '\r';
                    else if (esc == 't') ch = '\t';
                    else if (esc == '0') ch = '\0';
                    else ch = esc;
                }
                if (si + 1U < sizeof(sbuf)) sbuf[si++] = ch;
            }
            sbuf[si] = '\0';
            if (i < src_len && src[i] == '"') i++;
            tok_push(out_list, TOK_STR, sbuf, (int64_t)si, line);
            continue;
        }
        if (c == '\'') {
            i++;
            int64_t ch = 0;
            if (i < src_len) {
                if (src[i] == '\\' && i + 1U < src_len) {
                    i++;
                    char esc = src[i++];
                    if (esc == 'n') ch = 10;
                    else if (esc == 'r') ch = 13;
                    else if (esc == 't') ch = 9;
                    else if (esc == '0') ch = 0;
                    else ch = (unsigned char)esc;
                } else {
                    ch = (unsigned char)src[i++];
                }
            }
            if (i < src_len && src[i] == '\'') i++;
            tok_push(out_list, TOK_NUM, "", ch, line);
            continue;
        }
        if (is_digit_c(c)) {
            int64_t val = 0;
            if (c == '0' && i + 1U < src_len && (src[i + 1U] == 'x' || src[i + 1U] == 'X')) {
                i += 2U;
                while (i < src_len) {
                    char h = src[i];
                    if (h >= '0' && h <= '9') val = (val << 4) | (h - '0');
                    else if (h >= 'a' && h <= 'f') val = (val << 4) | (h - 'a' + 10);

Vær forsiktig når du bruker koden
else if (h >= 'A' && h <= 'F') val = (val << 4) | (h - 'A' + 10);
else break;
i++;
}
} else {
while (i < src_len && is_digit_c(src[i])) {
val = val * 10 + (src[i] - '0');
i++;
}
}
while (i < src_len && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) i++;
tok_push(out_list, TOK_NUM, "", val, line);
continue;
}
if (is_alpha_c(c)) {
char ibuf;
uint32_t ii = 0;
while (i < src_len && (is_alpha_c(src[i]) || is_digit_c(src[i])) && ii < 127U) {
ibuf[ii++] = src[i++];
}
ibuf[ii] = '\0';
const cc_macro_t* m = macro_find(ibuf);
if (m && m->val != '\0') {
lex_buffer(m->val, c_strlen(m->val), depth + 1, log_cb, out_list, NULL);
continue;
}
cc_tok_kind_t kw = lookup_keyword(ibuf);
tok_push(out_list, kw, ibuf, 0, line);
continue;
}
char n1 = (i + 1U < src_len) ? src[i + 1U] : '\0';
if (c == '=' && n1 == '=') { tok_push(out_list, TOK_EQ, "==", 0, line); i += 2U; continue; }
if (c == '!' && n1 == '=') { tok_push(out_list, TOK_NEQ, "!=", 0, line); i += 2U; continue; }
if (c == '<' && n1 == '=') { tok_push(out_list, TOK_LE, "<=", 0, line); i += 2U; continue; }
if (c == '>' && n1 == '=') { tok_push(out_list, TOK_GE, ">=", 0, line); i += 2U; continue; }
if (c == '&' && n1 == '&') { tok_push(out_list, TOK_ANDAND, "&&", 0, line); i += 2U; continue; }
if (c == '|' && n1 == '|') { tok_push(out_list, TOK_OROR, "||", 0, line); i += 2U; continue; }
if (c == '+' && n1 == '+') { tok_push(out_list, TOK_INC, "++", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '-') { tok_push(out_list, TOK_DEC, "--", 0, line); i += 2U; continue; }
if (c == '+' && n1 == '=') { tok_push(out_list, TOK_PLUSEQ, "+=", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '=') { tok_push(out_list, TOK_MINUSEQ, "-=", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '>') { tok_push(out_list, TOK_ARROW, "->", 0, line); i += 2U; continue; }
cc_tok_kind_t single = TOK_EOF;
switch (c) {
case '(': single = TOK_LPAREN; break;
case ')': single = TOK_RPAREN; break;
case '{': single = TOK_LBRACE; break;
case '}': single = TOK_RBRACE; break;
case '[': single = TOK_LBRACKET; break;
case ']': single = TOK_RBRACKET; break;
case ';': single = TOK_SEMI; break;
case ',': single = TOK_COMMA; break;
case '=': single = TOK_ASSIGN; break;
case '+': single = TOK_PLUS; break;
case '-': single = TOK_MINUS; break;
case '*': single = TOK_STAR; break;
case '/': single = TOK_SLASH; break;
case '%': single = TOK_PERCENT; break;
case '<': single = TOK_LT; break;
case '>': single = TOK_GT; break;
case '!': single = TOK_NOT; break;
case '&': single = TOK_AMP; break;
case '|': single = TOK_PIPE; break;
case '.': single = TOK_DOT; break;
case ':': single = TOK_COLON; break;
case '?': single = TOK_QMARK; break;
default: break;
}
if (single != TOK_EOF) {
char one = { c, '\0' };
tok_push(out_list, single, one, 0, line);
}
i++;
}
if (out_lines) *out_lines = line;
}
bool cc_preprocess_and_lex(const char* src, uint32_t src_len, cc_log_fn log_cb, cc_tok_list_t* out_list, uint32_t* out_lines) {
if (!src || !out_list) return false;
out_list->items = NULL;
out_list->count = 0;
out_list->cap = 0;
out_list->pos = 0;
macros_reset();
macro_add("NULL", "0");
macro_add("true", "1");
macro_add("false", "0");
macro_add("EOF", "-1");
lex_buffer(src, src_len, 0, log_cb, out_list, out_lines);
return tok_push(out_list, TOK_EOF, "", 0, out_lines ? *out_lines : 1U);
}
"""
cc_codegen_c = r"""#include "cc_core.h"
#include <stddef.h>
extern void* malloc(uint32_t bytes);
extern void free(void* ptr);
typedef struct {
char* data;
uint32_t len;
uint32_t cap;
} str_buf_t;
static void sb_init(str_buf_t* b, uint32_t cap) {
b->data = (char*)malloc(cap);
b->len = 0;
b->cap = b->data ? cap : 0;
if (b->data) b->data = '\0';
}
static void sb_free(str_buf_t* b) {
if (b && b->data) free(b->data);
if (b) { b->data = NULL; b->len = 0; b->cap = 0; }
}
static void sb_puts(str_buf_t* b, const char* s) {
if (!b || !s) return;
uint32_t slen = 0;
while (s[slen]) slen++;
if (b->len + slen + 2U > b->cap) {
uint32_t ncap = (b->cap == 0) ? 1024U : (b->cap * 2U);
while (ncap < b->len + slen + 2U) ncap = 2U;
char nb = (char*)malloc(ncap);
if (!nb) return;
for (uint32_t i = 0; i < b->len; i++) nb[i] = b->data[i];
if (b->data) free(b->data);
b->data = nb;
b->cap = ncap;
}
for (uint32_t i = 0; i < slen; i++) b->data[b->len++] = s[i];
b->data[b->len] = '\0';
}
static void sb_put_int(str_buf_t* b, int64_t v) {
char tmp;
int idx = 0;
if (v < 0) {
sb_puts(b, "-");
v = -v;
}
if (v == 0) {
sb_puts(b, "0");
return;
}
uint64_t uv = (uint64_t)v;
while (uv > 0 && idx < 30) {
tmp[idx++] = (char)('0' + (uv % 10ULL));
uv /= 10ULL;
}
char out;
int o = 0;
while (idx > 0) out[o++] = tmp[--idx];
out[o] = '\0';
sb_puts(b, out);
}
typedef struct {
char name;
int32_t rbp_off;
int elem_size;
bool is_array;
bool is_global;
} cc_var_t;
typedef struct {
cc_tok_list_t* toks;
cc_log_fn log_cb;
str_buf_t code;
str_buf_t data;
cc_var_t vars;
uint32_t var_cnt;
int32_t stack_size;
uint32_t label_seq;
uint32_t str_seq;
uint32_t func_cnt;
uint32_t cur_func_end_lbl;
uint32_t break_lbl;
uint32_t cont_lbl;
bool had_error;
} cc_ctx_t;
static bool s_eq(const char* a, const char* b) {
if (!a || !b) return false;
while (*a && *b) { if (*a != *b) return false; a++; b++; }
return *a == *b;
}
static void s_copy(char* dst, const char* src, uint32_t max_len) {
uint32_t i = 0;
while (src && src[i] && i + 1U < max_len) { dst[i] = src[i]; i++; }
dst[i] = '\0';
}
static cc_token_t* peek(cc_ctx_t* c) {
if (c->toks->pos < c->toks->count) return &c->toks->items[c->toks->pos];
return &c->toks->items[c->toks->count - 1U];
}
static cc_token_t* peek_n(cc_ctx_t* c, uint32_t n) {
if (c->toks->pos + n < c->toks->count) return &c->toks->items[c->toks->pos + n];
return &c->toks->items[c->toks->count - 1U];
}
static cc_token_t* consume(cc_ctx_t* c) {
cc_token_t* t = peek(c);
if (c->toks->pos + 1U < c->toks->count) c->toks->pos++;
return t;
}
static bool match(cc_ctx_t* c, cc_tok_kind_t k) {
if (peek(c)->kind == k) { consume(c); return true; }
return false;
}
static void cc_err(cc_ctx_t* c, const char* msg) {
if (c->had_error) return;
c->had_error = true;
if (c->log_cb) {
c->log_cb("C-kompileringsfeil: ");
c->log_cb(msg);
c->log_cb("\n");
}
}
static bool is_type_kw(cc_tok_kind_t k) {
return k == TOK_INT || k == TOK_LONG || k == TOK_CHAR_KW || k == TOK_VOID ||
k == TOK_CONST || k == TOK_STATIC || k == TOK_EXTERN || k == TOK_STRUCT;
}
static int parse_type_spec(cc_ctx_t* c, int* out_ptr_depth) {
int base_sz = 8;
while (peek(c)->kind == TOK_CONST || peek(c)->kind == TOK_STATIC || peek(c)->kind == TOK_EXTERN) consume(c);
cc_tok_kind_t k = peek(c)->kind;
if (k == TOK_CHAR_KW) { base_sz = 1; consume(c); }
else if (k == TOK_INT || k == TOK_LONG || k == TOK_VOID) { base_sz = 8; consume(c); }
else if (k == TOK_STRUCT) { consume(c); if (peek(c)->kind == TOK_IDENT) consume(c); base_sz = 8; }
int ptrs = 0;
while (match(c, TOK_STAR)) ptrs++;
if (out_ptr_depth) *out_ptr_depth = ptrs;
return (ptrs > 0) ? 8 : base_sz;
}
static cc_var_t* var_find(cc_ctx_t* c, const char* name) {
for (int i = (int)c->var_cnt - 1; i >= 0; i--) {
if (s_eq(c->vars[i].name, name)) return &c->vars[i];
}
return NULL;
}
static cc_var_t* var_add_local(cc_ctx_t* c, const char* name, int elem_size, int count, bool is_array) {
if (c->var_cnt >= 128U) { cc_err(c, "For mange lokale variabler"); return NULL; }
int total = elem_size * count;
if (total < 8) total = 8;
total = (total + 7) & ~7;
c->stack_size += total;
cc_var_t* v = &c->vars[c->var_cnt++];
s_copy(v->name, name, 64U);
v->rbp_off = -c->stack_size;
v->elem_size = elem_size;
v->is_array = is_array;
v->is_global = false;
return v;
}
static uint32_t add_string_literal(cc_ctx_t* c, const char* str) {
uint32_t id = c->str_seq++;
sb_puts(&c->data, "_str");
sb_put_int(&c->data, (int64_t)id);
sb_puts(&c->data, ": db ");
for (uint32_t i = 0; str[i] != '\0'; i++) {
sb_put_int(&c->data, (int64_t)(unsigned char)str[i]);
sb_puts(&c->data, ", ");
}
sb_puts(&c->data, "0\n");
return id;
}
static void emit_lbl(cc_ctx_t* c, const char* prefix, uint32_t id) {
sb_puts(&c->code, prefix);
sb_put_int(&c->code, (int64_t)id);
sb_puts(&c->code, ":\n");
}
static void emit_jmp(cc_ctx_t* c, const char* op, const char* prefix, uint32_t id) {
sb_puts(&c->code, " ");
sb_puts(&c->code, op);
sb_puts(&c->code, " ");
sb_puts(&c->code, prefix);
sb_put_int(&c->code, (int64_t)id);
sb_puts(&c->code, "\n");
}
static void parse_expr(cc_ctx_t* c);
static void parse_stmt(cc_ctx_t* c);
static bool parse_lvalue_addr(cc_ctx_t* c, int* out_elem_sz) {
if (peek(c)->kind == TOK_STAR) {
consume(c);
parse_expr(c);
if (out_elem_sz) out_elem_sz = 8;
return true;
}
if (peek(c)->kind != TOK_IDENT) return false;
cc_token_t id = consume(c);
cc_var_t* v = var_find(c, id->text);
if (!v) { cc_err(c, id->text); return false; }
if (v->is_global) {
sb_puts(&c->code, " mov rax, _g");
sb_puts(&c->code, v->name);
sb_puts(&c->code, "\n");
} else if (v->is_array) {
sb_puts(&c->code, " lea rax, [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "]\n");
} else if (peek(c)->kind == TOK_LBRACKET) {
sb_puts(&c->code, " mov rax, [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "]\n");
} else {
sb_puts(&c->code, " lea rax, [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "]\n");
}
int esz = v->elem_size;
while (match(c, TOK_LBRACKET)) {
sb_puts(&c->code, " push rax\n");
parse_expr(c);
if (!match(c, TOK_RBRACKET)) { cc_err(c, "Forventet ]"); return false; }
if (esz > 1) {
sb_puts(&c->code, " mov rcx, ");
sb_put_int(&c->code, (int64_t)esz);
sb_puts(&c->code, "\n imul rax, rcx\n");
}
sb_puts(&c->code, " pop rcx\n add rax, rcx\n");
}
if (out_elem_sz) *out_elem_sz = esz;
return true;
}
static void parse_primary(cc_ctx_t* c) {
cc_token_t* t = peek(c);
if (t->kind == TOK_NUM) {
consume(c);
sb_puts(&c->code, " mov rax, ");
sb_put_int(&c->code, t->num_val);
sb_puts(&c->code, "\n");
return;
}
if (t->kind == TOK_STR) {
consume(c);
uint32_t sid = add_string_literal(c, t->text);
sb_puts(&c->code, " mov rax, _str");
sb_put_int(&c->code, (int64_t)sid);
sb_puts(&c->code, "\n");
return;
}
if (match(c, TOK_LPAREN)) {
if (is_type_kw(peek(c)->kind)) {
int pd = 0;
parse_type_spec(c, &pd);
if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet ) etter type-cast");
parse_primary(c);
return;
}
parse_expr(c);
if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet )");
return;
}
if (match(c, TOK_SIZEOF)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter sizeof"); return; }
int sz = 8;
if (is_type_kw(peek(c)->kind)) {
int pd = 0;
sz = parse_type_spec(c, &pd);
} else if (peek(c)->kind == TOK_IDENT) {
cc_token_t* id = consume(c);
cc_var_t* v = var_find(c, id->text);
if (v) sz = v->elem_size;
}
if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet ) etter sizeof");
sb_puts(&c->code, " mov rax, ");
sb_put_int(&c->code, (int64_t)sz);
sb_puts(&c->code, "\n");
return;
}
if (t->kind == TOK_IDENT) {
if (peek_n(c, 1)->kind == TOK_LPAREN) {
cc_token_t* fn = consume(c);
consume(c);
int argc = 0;
if (peek(c)->kind != TOK_RPAREN) {
while (!c->had_error) {
parse_expr(c);
sb_puts(&c->code, " push rax\n");
argc++;
if (!match(c, TOK_COMMA)) break;
}
}
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) i funksjonskall"); return; }
const char* arg_regs = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
for (int i = argc - 1; i >= 0; i--) {
if (i < 6) {
sb_puts(&c->code, " pop ");
sb_puts(&c->code, arg_regs[i]);
sb_puts(&c->code, "\n");
} else {
sb_puts(&c->code, " pop rax\n");
}
}
sb_puts(&c->code, " call ");
sb_puts(&c->code, fn->text);
sb_puts(&c->code, "\n");
return;
}
cc_var_t* v = var_find(c, t->text);
if (!v) {
cc_err(c, t->text);
consume(c);
return;
}
bool is_arr_base = v->is_array && peek_n(c, 1)->kind != TOK_LBRACKET;
int esz = 8;
if (!parse_lvalue_addr(c, &esz)) return;
if (!is_arr_base) {
if (esz == 1) sb_puts(&c->code, " movzxb rax, [rax + 0]\n");
else sb_puts(&c->code, " mov rax, [rax + 0]\n");
}
if (match(c, TOK_INC)) {
sb_puts(&c->code, " mov rcx, rax\n add rcx, 1\n");
} else if (match(c, TOK_DEC)) {
sb_puts(&c->code, " mov rcx, rax\n sub rcx, 1\n");
}
return;
}
cc_err(c, "Uventet token i uttrykk");
consume(c);
}
static void parse_unary(cc_ctx_t* c) {
if (match(c, TOK_MINUS)) {
parse_unary(c);
sb_puts(&c->code, " mov rcx, rax\n mov rax, 0\n sub rax, rcx\n");
return;
}
if (match(c, TOK_PLUS)) {
parse_unary(c);
return;
}
if (match(c, TOK_NOT)) {
parse_unary(c);
uint32_t l_zero = c->label_seq++;
uint32_t l_done = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_zero);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_done);
emit_lbl(c, "__L", l_zero);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_done);
return;
}
if (match(c, TOK_AMP)) {
int esz = 8;
parse_lvalue_addr(c, &esz);
return;
}
if (match(c, TOK_STAR)) {
parse_unary(c);
sb_puts(&c->code, " mov rax, [rax + 0]\n");
return;
}
parse_primary(c);
}
static void parse_mul(cc_ctx_t* c) {
parse_unary(c);
while (peek(c)->kind == TOK_STAR || peek(c)->kind == TOK_SLASH || peek(c)->kind == TOK_PERCENT) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_unary(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n");
if (op == TOK_STAR) {
sb_puts(&c->code, " imul rax, rcx\n");
} else if (op == TOK_SLASH) {
sb_puts(&c->code, " cqo\n idiv rcx\n");
} else {
sb_puts(&c->code, " cqo\n idiv rcx\n mov rax, rdx\n");
}
}
}
static void parse_add(cc_ctx_t* c) {
parse_mul(c);
while (peek(c)->kind == TOK_PLUS || peek(c)->kind == TOK_MINUS) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_mul(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n");
if (op == TOK_PLUS) sb_puts(&c->code, " add rax, rcx\n");
else sb_puts(&c->code, " sub rax, rcx\n");
}
}
static void parse_rel(cc_ctx_t* c) {
parse_add(c);
while (peek(c)->kind == TOK_LT || peek(c)->kind == TOK_LE ||
peek(c)->kind == TOK_GT || peek(c)->kind == TOK_GE) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_add(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
const char* jmp_op = "jl";
if (op == TOK_LE) jmp_op = "jle";
else if (op == TOK_GT) jmp_op = "jg";
else if (op == TOK_GE) jmp_op = "jge";
emit_jmp(c, jmp_op, "__L", l_true);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_eq(cc_ctx_t* c) {
parse_rel(c);
while (peek(c)->kind == TOK_EQ || peek(c)->kind == TOK_NEQ) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, " push rax\n");
parse_rel(c);
sb_puts(&c->code, " mov rcx, rax\n pop rax\n cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
emit_jmp(c, (op == TOK_EQ) ? "je" : "jne", "__L", l_true);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_and(cc_ctx_t* c) {
parse_eq(c);
while (match(c, TOK_ANDAND)) {
uint32_t l_false = c->label_seq++;
uint32_t l_end = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_false);
parse_eq(c);
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_false);
sb_puts(&c->code, " mov rax, 1\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_false);
sb_puts(&c->code, " mov rax, 0\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_or(cc_ctx_t* c) {
parse_and(c);
while (match(c, TOK_OROR)) {
uint32_t l_true = c->label_seq++;
uint32_t l_end = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "jne", "__L", l_true);
parse_and(c);
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "jne", "__L", l_true);
sb_puts(&c->code, " mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, " mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static bool looks_like_assign(cc_ctx_t* c) {
uint32_t save = c->toks->pos;
bool res = false;
if (peek(c)->kind == TOK_STAR) {
while (peek(c)->kind == TOK_STAR) consume(c);
}
if (peek(c)->kind == TOK_IDENT) {
consume(c);
while (peek(c)->kind == TOK_LBRACKET) {
int depth = 1;
consume(c);
while (peek(c)->kind != TOK_EOF && depth > 0) {
if (peek(c)->kind == TOK_LBRACKET) depth++;
else if (peek(c)->kind == TOK_RBRACKET) depth--;
consume(c);
}
}
cc_tok_kind_t k = peek(c)->kind;
if (k == TOK_ASSIGN || k == TOK_PLUSEQ || k == TOK_MINUSEQ || k == TOK_INC || k == TOK_DEC) {
res = true;
}
}
c->toks->pos = save;
return res;
}
static void parse_expr(cc_ctx_t* c) {
if (looks_like_assign(c)) {
int esz = 8;
if (!parse_lvalue_addr(c, &esz)) return;
sb_puts(&c->code, " push rax\n");
cc_tok_kind_t op = consume(c)->kind;
if (op == TOK_INC || op == TOK_DEC) {
sb_puts(&c->code, " pop rcx\n");
if (esz == 1) sb_puts(&c->code, " movzxb rax, [rcx + 0]\n");
else sb_puts(&c->code, " mov rax, [rcx + 0]\n");
if (op == TOK_INC) sb_puts(&c->code, " add rax, 1\n");
else sb_puts(&c->code, " sub rax, 1\n");
if (esz == 1) sb_puts(&c->code, " movb [rcx + 0], rax\n");
else sb_puts(&c->code, " mov [rcx + 0], rax\n");
return;
}
parse_expr(c);
sb_puts(&c->code, " pop rcx\n");
if (op == TOK_PLUSEQ || op == TOK_MINUSEQ) {
sb_puts(&c->code, " mov rdx, [rcx + 0]\n");
if (op == TOK_PLUSEQ) sb_puts(&c->code, " add rdx, rax\n");
else sb_puts(&c->code, " sub rdx, rax\n");
sb_puts(&c->code, " mov rax, rdx\n");
}
if (esz == 1) sb_puts(&c->code, " movb [rcx + 0], rax\n");
else sb_puts(&c->code, " mov [rcx + 0], rax\n");
return;
}
parse_or(c);
}
static void parse_block(cc_ctx_t* c) {
if (!match(c, TOK_LBRACE)) { cc_err(c, "Forventet {"); return; }
uint32_t saved_vars = c->var_cnt;
while (!c->had_error && peek(c)->kind != TOK_RBRACE && peek(c)->kind != TOK_EOF) {
parse_stmt(c);
}
if (!match(c, TOK_RBRACE)) cc_err(c, "Forventet }");
c->var_cnt = saved_vars;
}
static void parse_var_decl(cc_ctx_t* c) {
int ptr_d = 0;
int esz = parse_type_spec(c, &ptr_d);
while (!c->had_error) {
while (match(c, TOK_STAR)) esz = 8;
if (peek(c)->kind != TOK_IDENT) { cc_err(c, "Forventet variabelnavn"); return; }
cc_token_t* id = consume(c);
int count = 1;
bool is_arr = false;
if (match(c, TOK_LBRACKET)) {
is_arr = true;
if (peek(c)->kind == TOK_NUM) {
count = (int)consume(c)->num_val;
if (count <= 0) count = 1;
} else {
count = 64;
}
if (!match(c, TOK_RBRACKET)) { cc_err(c, "Forventet ]"); return; }
}
cc_var_t* v = var_add_local(c, id->text, esz, count, is_arr);
if (!v) return;
if (match(c, TOK_ASSIGN)) {
parse_expr(c);
if (esz == 1 && !is_arr) {
sb_puts(&c->code, " movb [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "], rax\n");
} else {
sb_puts(&c->code, " mov [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "], rax\n");
}
}
if (!match(c, TOK_COMMA)) break;
}
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter deklarasjon");
}
static void parse_stmt(cc_ctx_t* c) {
if (peek(c)->kind == TOK_LBRACE) {
parse_block(c);
return;
}
if (match(c, TOK_SEMI)) return;
if (is_type_kw(peek(c)->kind)) {
parse_var_decl(c);
return;
}
if (match(c, TOK_RETURN)) {
if (peek(c)->kind != TOK_SEMI) {
parse_expr(c);
} else {
sb_puts(&c->code, " mov rax, 0\n");
}
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter return");
emit_jmp(c, "jmp", "__L", c->cur_func_end_lbl);
return;
}
if (match(c, TOK_IF)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter if"); return; }
parse_expr(c);
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) etter if"); return; }
uint32_t l_else = c->label_seq++;
uint32_t l_end = c->label_seq++;
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_else);
parse_stmt(c);
if (match(c, TOK_ELSE)) {
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_else);
parse_stmt(c);
emit_lbl(c, "__L", l_end);
} else {
emit_lbl(c, "__L", l_else);
}
return;
}
if (match(c, TOK_WHILE)) {
uint32_t l_cond = c->label_seq++;
uint32_t l_end = c->label_seq++;
uint32_t prev_b = c->break_lbl, prev_c = c->cont_lbl;
c->break_lbl = l_end;
c->cont_lbl = l_cond;
emit_lbl(c, "__L", l_cond);
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter while"); return; }
parse_expr(c);
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) etter while"); return; }
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_end);
parse_stmt(c);
emit_jmp(c, "jmp", "__L", l_cond);
emit_lbl(c, "__L", l_end);
c->break_lbl = prev_b;
c->cont_lbl = prev_c;
return;
}
if (match(c, TOK_FOR)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter for"); return; }
uint32_t saved_vars = c->var_cnt;
if (is_type_kw(peek(c)->kind)) {
parse_var_decl(c);
} else if (!match(c, TOK_SEMI)) {
parse_expr(c);
match(c, TOK_SEMI);
}
uint32_t l_cond = c->label_seq++;
uint32_t l_step = c->label_seq++;
uint32_t l_body = c->label_seq++;
uint32_t l_end = c->label_seq++;
uint32_t prev_b = c->break_lbl, prev_c = c->cont_lbl;
c->break_lbl = l_end;
c->cont_lbl = l_step;
emit_lbl(c, "__L", l_cond);
if (peek(c)->kind != TOK_SEMI) {
parse_expr(c);
sb_puts(&c->code, " cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_end);
}
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", l_body);
emit_lbl(c, "__L", l_step);
if (peek(c)->kind != TOK_RPAREN) {
parse_expr(c);
}
match(c, TOK_RPAREN);
emit_jmp(c, "jmp", "__L", l_cond);
emit_lbl(c, "__L", l_body);
parse_stmt(c);
emit_jmp(c, "jmp", "__L", l_step);
emit_lbl(c, "__L", l_end);
c->break_lbl = prev_b;
c->cont_lbl = prev_c;
c->var_cnt = saved_vars;
return;
}
if (match(c, TOK_BREAK)) {
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", c->break_lbl);
return;
}
if (match(c, TOK_CONTINUE)) {
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", c->cont_lbl);
return;
}
parse_expr(c);
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter uttrykk");
}
static void emit_builtin_runtime(cc_ctx_t* c) {
sb_puts(&c->code,
".text\n"
"_start:\n"
" mov rdi, 0\n"
" mov rsi, 0\n"
" call main\n"
" mov rbx, rax\n"
" mov rax, 10\n"
" int 0x80\n"
"__hang:\n"
" hlt\n"
" jmp __hang\n\n"
"exit:\n"
" mov rbx, rdi\n"
" mov rax, 10\n"
" int 0x80\n"
" jmp __hang\n\n"
"strlen:\n"
" mov rax, 0\n"
"__strlen_lp:\n"
" movzxb rcx, [rdi + 0]\n"
" cmp rcx, 0\n"
" je __strlen_done\n"
" add rax, 1\n"
" add rdi, 1\n"
" jmp __strlen_lp\n"
"__strlen_done:\n"
" ret\n\n"
"puts:\n"
" push rdi\n"
" mov rbx, rdi\n"
" mov rax, 2\n"
" int 0x80\n"
" pop rdi\n"
" mov rbx, __rt_nl\n"
" mov rax, 2\n"
" int 0x80\n"
" mov rax, 0\n"
" ret\n\n"
"putchar:\n"
" mov rcx, __rt_ch\n"
" movb [rcx + 0], rdi\n"
" mov rbx, __rt_ch\n"
" mov rax, 2\n"
" int 0x80\n"
" mov rax, rdi\n"
" ret\n\n"
"print_int:\n"
" push rbp\n"
" mov rbp, rsp\n"
" sub rsp, 64\n"
" mov rax, rdi\n"
" cmp rax, 0\n"
" jge __pi_pos\n"
" push rax\n"
" mov rdi, 45\n"
" call putchar\n"
" pop rcx\n"
" mov rax, 0\n"
" sub rax, rcx\n"
"__pi_pos:\n"
" lea rsi, [rbp - 8]\n"
" mov r8, 0\n"
" movb [rsi + 0], r8\n"
" cmp rax, 0\n"
" jne __pi_loop\n"
" sub rsi, 1\n"
" mov r8, 48\n"
" movb [rsi + 0], r8\n"
" jmp __pi_out\n"
"__pi_loop:\n"
" cmp rax, 0\n"
" je __pi_out\n"
" sub rsi, 1\n"
" mov rcx, 10\n"
" cqo\n"
" idiv rcx\n"
" add rdx, 48\n"
" movb [rsi + 0], rdx\n"
" jmp __pi_loop\n"
"__pi_out:\n"
" mov rbx, rsi\n"
" mov rax, 2\n"
" int 0x80\n"
" mov rsp, rbp\n"
" pop rbp\n"
" ret\n\n"
"printf:\n"
" push rbp\n"
" mov rbp, rsp\n"
" sub rsp, 64\n"
" mov [rbp - 8], rdi\n"
" mov [rbp - 16], rsi\n"
" mov [rbp - 24], rdx\n"
" mov [rbp - 32], rcx\n"
" mov rax, 1\n"
" mov [rbp - 40], rax\n"
"__pf_lp:\n"
" mov rdi, [rbp - 8]\n"
" movzxb rax, [rdi + 0]\n"
" cmp rax, 0\n"
" je __pf_done\n"
" cmp rax, 37\n"
" je __pf_fmt\n"
" mov rdi, rax\n"
" call putchar\n"
" mov rdi, [rbp - 8]\n"
" add rdi, 1\n"
" mov [rbp - 8], rdi\n"
" jmp __pf_lp\n"
"__pf_fmt:\n"
" mov rdi, [rbp - 8]\n"
" add rdi, 1\n"
" mov [rbp - 8], rdi\n"
" movzxb rax, [rdi + 0]\n"
" cmp rax, 0\n"
" je __pf_done\n"
" cmp rax, 37\n"
" jne __pf_not_pct\n"
" mov rdi, 37\n"
" call putchar\n"
" jmp __pf_next\n"
"__pf_not_pct:\n"
" mov rcx, [rbp - 40]\n"
" mov rdx, rcx\n"
" add rdx, 1\n"
" mov [rbp - 40], rdx\n"
" mov r8, 0\n"
" cmp rcx, 1\n"
" jne __pf_a2\n"
" mov r8, [rbp - 16]\n"
" jmp __pf_dispatch\n"
"__pf_a2:\n"
" cmp rcx, 2\n"
" jne __pf_a3\n"
" mov r8, [rbp - 24]\n"
" jmp __pf_dispatch\n"
"__pf_a3:\n"
" mov r8, [rbp - 32]\n"
"__pf_dispatch:\n"
" cmp rax, 115\n"
" jne __pf_chk_d\n"
" mov rbx, r8\n"
" mov rax, 2\n"
" int 0x80\n"
" jmp __pf_next\n"
"__pf_chk_d:\n"
" cmp rax, 100\n"
" jne __pf_chk_c\n"
" mov rdi, r8\n"
" call print_int\n"
" jmp __pf_next\n"
"__pf_chk_c:\n"
" mov rdi, r8\n"
" call putchar\n"
"__pf_next:\n"
" mov rdi, [rbp - 8]\n"
" add rdi, 1\n"
" mov [rbp - 8], rdi\n"
" jmp __pf_lp\n"
"__pf_done:\n"
" mov rax, 0\n"
" mov rsp, rbp\n"
" pop rbp\n"
" ret\n\n"
"malloc:\n"
" mov rbx, rdi\n"
" mov rax, 16\n"
" int 0x80\n"
" ret\n\n"
"free:\n"
" mov rbx, rdi\n"
" mov rax, 17\n"
" int 0x80\n"
" ret\n\n"
);
sb_puts(&c->data,
".data\n"
"__rt_nl: db 10, 0\n"
"__rt_ch: db 0, 0\n"
);
}
static void parse_top_level(cc_ctx_t* c) {
while (!c->had_error && peek(c)->kind != TOK_EOF) {
if (match(c, TOK_SEMI)) continue;
if (match(c, TOK_TYPEDEF)) {
while (peek(c)->kind != TOK_SEMI && peek(c)->kind != TOK_EOF) consume(c);
match(c, TOK_SEMI);
continue;
}
int pd = 0;
int esz = parse_type_spec(c, &pd);
if (peek(c)->kind != TOK_IDENT) { cc_err(c, "Forventet funksjons- eller variabelnavn"); return; }
cc_token_t* name = consume(c);
if (match(c, TOK_LPAREN)) {
uint32_t saved_vars = c->var_cnt;
c->stack_size = 0;
char param_names;
int param_esz;
int param_cnt = 0;
if (!match(c, TOK_RPAREN)) {
if (peek(c)->kind == TOK_VOID && peek_n(c, 1)->kind == TOK_RPAREN) {
consume(c);
match(c, TOK_RPAREN);
} else {
while (!c->had_error) {
int ppd = 0;
int pesz = parse_type_spec(c, &ppd);
if (peek(c)->kind == TOK_IDENT && param_cnt < 6) {
s_copy(param_names[param_cnt], consume(c)->text, 64U);
param_esz[param_cnt] = pesz;
param_cnt++;
}
if (!match(c, TOK_COMMA)) break;
}
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) i parameterliste"); return; }
}
}
if (match(c, TOK_SEMI)) {
c->var_cnt = saved_vars;
continue;
}
c->func_cnt++;
uint32_t end_lbl = c->label_seq++;
c->cur_func_end_lbl = end_lbl;
sb_puts(&c->code, name->text);
sb_puts(&c->code, ":\n push rbp\n mov rbp, rsp\n sub rsp, 512\n");
const char* arg_regs = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
for (int i = 0; i < param_cnt; i++) {
cc_var_t* pv = var_add_local(c, param_names[i], param_esz[i], 1, false);
if (pv) {
sb_puts(&c->code, " mov [rbp ");
sb_put_int(&c->code, (int64_t)pv->rbp_off);
sb_puts(&c->code, "], ");
sb_puts(&c->code, arg_regs[i]);
sb_puts(&c->code, "\n");
}
}
parse_block(c);
sb_puts(&c->code, " mov rax, 0\n");
emit_lbl(c, "__L", end_lbl);
sb_puts(&c->code, " mov rsp, rbp\n pop rbp\n ret\n\n");
c->var_cnt = saved_vars;
continue;
}
int64_t init_val = 0;
if (match(c, TOK_ASSIGN)) {
if (peek(c)->kind == TOK_NUM) init_val = consume(c)->num_val;
else if (peek(c)->kind == TOK_MINUS && peek_n(c, 1)->kind == TOK_NUM) {
consume(c);
init_val = -consume(c)->num_val;
}
}
match(c, TOK_SEMI);
if (c->var_cnt < 128U) {
cc_var_t* gv = &c->vars[c->var_cnt++];
s_copy(gv->name, name->text, 64U);
gv->rbp_off = 0;
gv->elem_size = esz;
gv->is_array = false;
gv->is_global = true;
sb_puts(&c->data, "_g");
sb_puts(&c->data, name->text);
sb_puts(&c->data, ": db ");
for (int b = 0; b < 8; b++) {
sb_put_int(&c->data, (init_val >> (b * 8)) & 0xFF);
if (b < 7) sb_puts(&c->data, ", ");
}
sb_puts(&c->data, "\n");
}
}
}
bool cc_compile_to_asm(const char* src_text,
uint32_t src_len,
cc_log_fn log_cb,
char** out_asm_text,
uint32_t* out_asm_len) {
if (!src_text || src_len == 0 || !out_asm_text || !out_asm_len) return false;
cc_tok_list_t toks;
uint32_t lines = 0;
if (!cc_preprocess_and_lex(src_text, src_len, log_cb, &toks, &lines)) {
return false;
}
cc_ctx_t ctx;
ctx.toks = &toks;
ctx.log_cb = log_cb;
ctx.var_cnt = 0;
ctx.stack_size = 0;
ctx.label_seq = 1;
ctx.str_seq = 1;
ctx.func_cnt = 0;
ctx.cur_func_end_lbl = 0;
ctx.break_lbl = 0;
ctx.cont_lbl = 0;
ctx.had_error = false;
sb_init(&ctx.code, 4096U);
sb_init(&ctx.data, 1024U);
emit_builtin_runtime(&ctx);
parse_top_level(&ctx);
cc_tok_list_free(&toks);
if (ctx.had_error) {
sb_free(&ctx.code);
sb_free(&ctx.data);
return false;
}
str_buf_t full;
sb_init(&full, ctx.code.len + ctx.data.len + 64U);
sb_puts(&full, ctx.code.data);
sb_puts(&full, "\n");
sb_puts(&full, ctx.data.data);
sb_free(&ctx.code);
sb_free(&ctx.data);
*out_asm_text = full.data;
*out_asm_len = full.len;
return true;
}
"""
cc_c = r"""#include "cc_core.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
extern void widget_textbox_print(const char* tekst);
extern void io_refresh_screen(void);
extern void* malloc(uint32_t bytes);
extern void free(void* ptr);
static void cli_log(const char* msg) {
if (!msg) return;
widget_textbox_print(msg);
io_refresh_screen();
}
static void trim_ws(char* s) {
if (!s) return;
uint32_t len = 0;
while (s[len]) len++;
while (len > 0 && (s[len - 1U] == ' ' || s[len - 1U] == '\t' || s[len - 1U] == '\r' \vert{}\vert{} s[len - 1U] == '\n')) {
s[--len] = '\0';
}
}
int main(void) {
char cmd;
for (uint32_t i = 0; i < sizeof(cmd); i++) cmd[i] = '\0';
int32_t csz = ufs_file_size("/TMP/CMDLINE.TXT");
if (csz <= 0) {
cli_log("[CC] Bruk: CC.ELF <fil.c> [ut.elf]\n");
return 1;
}
uint32_t to_rd = (csz < 250) ? (uint32_t)csz : 250U;
int32_t rd = ufs_read_file("/TMP/CMDLINE.TXT", (uint8_t*)cmd, to_rd);
if (rd <= 0) {
cli_log("[CC] Klarte ikke lese /TMP/CMDLINE.TXT\n");
return 1;
}
cmd[rd] = '\0';
trim_ws(cmd);
char* in_path = cmd;
while (*in_path == ' ' || *in_path == '\t') in_path++;
if (*in_path == '\0') {
cli_log("[CC] Ingen kildefil oppgitt.\n");
return 1;
}
char* out_path = NULL;
char* p = in_path;
while (*p && *p != ' ' && *p != '\t') p++;
if (*p != '\0') {
*p++ = '\0';
while (*p == ' ' || *p == '\t') p++;
if (*p != '\0') out_path = p;
}
char auto_out;
if (!out_path) {
uint32_t i = 0;
while (in_path[i] && i < 245U) { auto_out[i] = in_path[i]; i++; }
auto_out[i] = '\0';
int dot = -1;
for (uint32_t j = 0; auto_out[j]; j++) {
if (auto_out[j] == '.') dot = (int)j;
}
if (dot >= 0) auto_out[dot] = '\0';
uint32_t k = 0;
while (auto_out[k]) k++;
auto_out[k++] = '.'; auto_out[k++] = 'E'; auto_out[k++] = 'L'; auto_out[k++] = 'F'; auto_out[k] = '\0';
out_path = auto_out;
}
int32_t src_sz = ufs_file_size(in_path);
if (src_sz <= 0) {
cli_log("[CC] Fant ikke kildefil: ");
cli_log(in_path);
cli_log("\n");
return 1;
}
char* src_buf = (char*)malloc((uint32_t)src_sz + 4U);
if (!src_buf) return 1;
int32_t srd = ufs_read_file(in_path, (uint8_t*)src_buf, (uint32_t)src_sz);
if (srd <= 0) { free(src_buf); return 1; }
src_buf[srd] = '\0';
cli_log("[CC] Kompilerer ");
cli_log(in_path);
cli_log(" -> ");
cli_log(out_path);
cli_log(" ...\n");
uint8_t* elf_buf = NULL;
uint32_t elf_sz = 0;
cc_result_t res;
if (!cc_compile_to_elf(src_buf, (uint32_t)srd, cli_log, &elf_buf, &elf_sz, &res)) {
cli_log("[CC] Kompilering feilet.\n");
free(src_buf);
return 1;
}
free(src_buf);
if (!ufs_write_file(out_path, elf_buf, elf_sz)) {
cli_log("[CC] Klarte ikke lagre ELF-fil.\n");
free(elf_buf);
return 1;
}
free(elf_buf);
cli_log("[CC] SUKSESS! Ferdig ELF generert.\n");
return 0;
}
"""
pathlib.Path("Programs/Build_Tools/cc/cc_lex.c").write_text(cc_lex_c)
pathlib.Path("Programs/Build_Tools/cc/cc_codegen.c").write_text(cc_codegen_c)
pathlib.Path("Programs/Build_Tools/cc/cc.c").write_text(cc_c)
print("Rå-strenger skrevet uten tapte tegn!")
PY
make -C Programs/Build_Tools/cc clean && make -C Programs/Build_Tools/cc


<FollowUp>
Kjør kommandoen over og lim inn **kompileringsutdataen** fra `cc`, så tar vi **Del 5 (integrasjon i `EDIT.ELF` og `makefile`)** som siste steg.
</FollowUp>

AI-svar kan inneholde feil. Finn ut mer
cc_lex.o, cc_codegen.o, cc_core.o og libcc_core.a bygget 100 % rent uten en eneste advarsel! Kun cc.c hadde to små skrivefeil (\vert{}\vert{} og char cmd / char auto_out uten array-størrelser). 
Kjør denne korte fiksen for cc.c og kompiler CC.ELF ferdig:
bash

python3 - << 'PY'
import pathlib

cc_c = r"""#include "cc_core.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  widget_textbox_print(const char* tekst);
extern void  io_refresh_screen(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

static void cli_log(const char* msg) {
    if (!msg) return;
    widget_textbox_print(msg);
    io_refresh_screen();
}

static void trim_ws(char* s) {
    if (!s) return;
    uint32_t len = 0;
    while (s[len]) len++;
    while (len > 0 && (s[len - 1U] == ' ' || s[len - 1U] == '\t' || s[len - 1U] == '\r' || s[len - 1U] == '\n')) {
        s[--len] = '\0';
    }
}

int main(void) {
    char cmd;
    for (uint32_t i = 0; i < sizeof(cmd); i++) cmd[i] = '\0';

    int32_t csz = ufs_file_size("/TMP/CMDLINE.TXT");
    if (csz <= 0) {
        cli_log("[CC] Bruk: CC.ELF <fil.c> [ut.elf]\n");
        return 1;
    }
    uint32_t to_rd = (csz < 250) ? (uint32_t)csz : 250U;
    int32_t rd = ufs_read_file("/TMP/CMDLINE.TXT", (uint8_t*)cmd, to_rd);
    if (rd <= 0) {
        cli_log("[CC] Klarte ikke lese /TMP/CMDLINE.TXT\n");
        return 1;
    }
    cmd[rd] = '\0';
    trim_ws(cmd);

    char* in_path = cmd;
    while (*in_path == ' ' || *in_path == '\t') in_path++;
    if (*in_path == '\0') {
        cli_log("[CC] Ingen kildefil oppgitt.\n");
        return 1;
    }

    char* out_path = NULL;
    char* p = in_path;
    while (*p && *p != ' ' && *p != '\t') p++;
    if (*p != '\0') {
        *p++ = '\0';
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '\0') out_path = p;
    }

    char auto_out;
    if (!out_path) {
        uint32_t i = 0;
        while (in_path[i] && i < 245U) { auto_out[i] = in_path[i]; i++; }
        auto_out[i] = '\0';
        int dot = -1;
        for (uint32_t j = 0; auto_out[j]; j++) {
            if (auto_out[j] == '.') dot = (int)j;
        }
        if (dot >= 0) auto_out[dot] = '\0';
        uint32_t k = 0;
        while (auto_out[k]) k++;
        auto_out[k++] = '.'; auto_out[k++] = 'E'; auto_out[k++] = 'L'; auto_out[k++] = 'F'; auto_out[k] = '\0';
        out_path = auto_out;
    }

    int32_t src_sz = ufs_file_size(in_path);
    if (src_sz <= 0) {
        cli_log("[CC] Fant ikke kildefil: ");
        cli_log(in_path);
        cli_log("\n");
        return 1;
    }

    char* src_buf = (char*)malloc((uint32_t)src_sz + 4U);
    if (!src_buf) return 1;
    int32_t srd = ufs_read_file(in_path, (uint8_t*)src_buf, (uint32_t)src_sz);
    if (srd <= 0) { free(src_buf); return 1; }
    src_buf[srd] = '\0';

    cli_log("[CC] Kompilerer ");
    cli_log(in_path);
    cli_log(" -> ");
    cli_log(out_path);
    cli_log(" ...\n");

    uint8_t* elf_buf = NULL;
    uint32_t elf_sz = 0;
    cc_result_t res;
    if (!cc_compile_to_elf(src_buf, (uint32_t)srd, cli_log, &elf_buf, &elf_sz, &res)) {
        cli_log("[CC] Kompilering feilet.\n");
        free(src_buf);
        return 1;
    }
    free(src_buf);

    if (!ufs_write_file(out_path, elf_buf, elf_sz)) {
        cli_log("[CC] Klarte ikke lagre ELF-fil.\n");
        free(elf_buf);
        return 1;
    }
    free(elf_buf);

    cli_log("[CC] SUKSESS! Ferdig ELF generert.\n");
    return 0;
}
"""
pathlib.Path("Programs/Build_Tools/cc/cc.c").write_text(cc_c)
PY

make -C Programs/Build_Tools/cc

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn kompileringsutdataen fra cc, så tar vi Del 5 (integrasjon i EDIT.ELF og makefile) som aller siste steg!
AI-svar kan inneholde feil. Finn ut mer

    Opplastingen din·Bare du kan se dette
    error.md

Ahaa! Markdown-visningen i nettleseren stripper klammeparenteser med tall inni ([256]) når de står i kodeblokker! Vi kan unngå det 100 % ved å bruke malloc(256U) i stedet for [256].
Kjør denne korte kommandoen for å bygge CC.ELF helt rent:
bash

python3 - << 'PY'
import pathlib

cc_c = r"""#include "cc_core.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  widget_textbox_print(const char* tekst);
extern void  io_refresh_screen(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

static void cli_log(const char* msg) {
    if (!msg) return;
    widget_textbox_print(msg);
    io_refresh_screen();
}

static void trim_ws(char* s) {
    if (!s) return;
    uint32_t len = 0;
    while (s[len]) len++;
    while (len > 0 && (s[len - 1U] == ' ' || s[len - 1U] == '\t' || s[len - 1U] == '\r' || s[len - 1U] == '\n')) {
        s[--len] = '\0';
    }
}

int main(void) {
    char* cmd = (char*)malloc(256U);
    char* auto_out = (char*)malloc(256U);
    if (!cmd || !auto_out) return 1;
    for (uint32_t i = 0; i < 256U; i++) { cmd[i] = '\0'; auto_out[i] = '\0'; }

    int32_t csz = ufs_file_size("/TMP/CMDLINE.TXT");
    if (csz <= 0) {
        cli_log("[CC] Bruk: CC.ELF <fil.c> [ut.elf]\n");
        free(cmd); free(auto_out);
        return 1;
    }
    uint32_t to_rd = (csz < 250) ? (uint32_t)csz : 250U;
    int32_t rd = ufs_read_file("/TMP/CMDLINE.TXT", (uint8_t*)cmd, to_rd);
    if (rd <= 0) {
        cli_log("[CC] Klarte ikke lese /TMP/CMDLINE.TXT\n");
        free(cmd); free(auto_out);
        return 1;
    }
    cmd[rd] = '\0';
    trim_ws(cmd);

    char* in_path = cmd;
    while (*in_path == ' ' || *in_path == '\t') in_path++;
    if (*in_path == '\0') {
        cli_log("[CC] Ingen kildefil oppgitt.\n");
        free(cmd); free(auto_out);
        return 1;
    }

    char* out_path = NULL;
    char* p = in_path;
    while (*p && *p != ' ' && *p != '\t') p++;
    if (*p != '\0') {
        *p++ = '\0';
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '\0') out_path = p;
    }

    if (!out_path) {
        uint32_t i = 0;
        while (in_path[i] && i < 245U) { auto_out[i] = in_path[i]; i++; }
        auto_out[i] = '\0';
        int dot = -1;
        for (uint32_t j = 0; auto_out[j]; j++) {
            if (auto_out[j] == '.') dot = (int)j;
        }
        if (dot >= 0) auto_out[dot] = '\0';
        uint32_t k = 0;
        while (auto_out[k]) k++;
        auto_out[k++] = '.'; auto_out[k++] = 'E'; auto_out[k++] = 'L'; auto_out[k++] = 'F'; auto_out[k] = '\0';
        out_path = auto_out;
    }

    int32_t src_sz = ufs_file_size(in_path);
    if (src_sz <= 0) {
        cli_log("[CC] Fant ikke kildefil: ");
        cli_log(in_path);
        cli_log("\n");
        free(cmd); free(auto_out);
        return 1;
    }

    char* src_buf = (char*)malloc((uint32_t)src_sz + 4U);
    if (!src_buf) { free(cmd); free(auto_out); return 1; }
    int32_t srd = ufs_read_file(in_path, (uint8_t*)src_buf, (uint32_t)src_sz);
    if (srd <= 0) { free(src_buf); free(cmd); free(auto_out); return 1; }
    src_buf[srd] = '\0';

    cli_log("[CC] Kompilerer ");
    cli_log(in_path);
    cli_log(" -> ");
    cli_log(out_path);
    cli_log(" ...\n");

    uint8_t* elf_buf = NULL;
    uint32_t elf_sz = 0;
    cc_result_t res;
    if (!cc_compile_to_elf(src_buf, (uint32_t)srd, cli_log, &elf_buf, &elf_sz, &res)) {
        cli_log("[CC] Kompilering feilet.\n");
        free(src_buf); free(cmd); free(auto_out);
        return 1;
    }
    free(src_buf);

    if (!ufs_write_file(out_path, elf_buf, elf_sz)) {
        cli_log("[CC] Klarte ikke lagre ELF-fil.\n");
        free(elf_buf); free(cmd); free(auto_out);
        return 1;
    }
    free(elf_buf);
    free(cmd);
    free(auto_out);

    cli_log("[CC] SUKSESS! Ferdig ELF generert.\n");
    return 0;
}
"""
pathlib.Path("Programs/Build_Tools/cc/cc.c").write_text(cc_c)
PY

make -C Programs/Build_Tools/cc

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn kompileringsutdataen fra cc, så tar vi Del 5 (integrasjon i EDIT.ELF og makefile) som aller siste steg!
AI-svar kan inneholde feil. Finn ut mer
Se der ja — årsaken er superenkel: Nettleserens markdown-parser spiser `` når det er et tall inni klammene i kodeblokker! Ved å skrive f.eks. [63 + 1] eller `[255 + 1]` (med et uttrykk inni i stedet for ett enkelt tall) går alle array-deklarasjonene rett gjennom uten at noe blir strippet!
Kjør denne kommandoen for å legge inn [N + 1] i cc_core.h, cc_lex.c og cc_codegen.c, og kompilere libcc_core.a + CC.ELF:
bash

python3 - << 'PY'
import pathlib

# 1. cc_core.h
h = pathlib.Path("Programs/Build_Tools/cc/cc_core.h")
h.write_text(h.read_text().replace("char          text;", "char          text[127 + 1];"))

# 2. cc_lex.c
lx = pathlib.Path("Programs/Build_Tools/cc/cc_lex.c")
lxs = lx.read_text()
lxs = lxs.replace("    char    name;\n    char    val;", "    char    name[63 + 1];\n    char    val[127 + 1];")
lxs = lxs.replace("char dir;", "char dir[31 + 1];")
lxs = lxs.replace("char mname;", "char mname[63 + 1];")
lxs = lxs.replace("char mval;", "char mval[127 + 1];")
lxs = lxs.replace("char inc_name;", "char inc_name[127 + 1];")
lxs = lxs.replace("char sbuf;", "char sbuf[127 + 1];")
lxs = lxs.replace("char ibuf;", "char ibuf[127 + 1];")
lxs = lxs.replace("if (m && m->val != '\\0')", "if (m && m->val[0] != '\\0')")
lxs = lxs.replace("char one = { c, '\\0' };", "char one[1 + 1] = { c, '\\0' };")
lx.write_text(lxs)

# 3. cc_codegen.c
cg = pathlib.Path("Programs/Build_Tools/cc/cc_codegen.c")
cgs = cg.read_text()
cgs = cgs.replace("if (b->data) b->data = '\\0';", "if (b->data) b->data[0] = '\\0';")
cgs = cgs.replace("char tmp;", "char tmp[31 + 1];")
cgs = cgs.replace("char out;", "char out[31 + 1];")
cgs = cgs.replace("    char    name;\n    int32_t rbp_off;", "    char    name[63 + 1];\n    int32_t rbp_off;")
cgs = cgs.replace("    cc_var_t       vars;", "    cc_var_t       vars[127 + 1];")
cgs = cgs.replace('const char* arg_regs = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };',
                  'const char* arg_regs[5 + 1] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };')
cgs = cgs.replace("char param_names;\n            int param_esz;",
                  "char param_names[5 + 1][63 + 1];\n            int param_esz[5 + 1];")
cg.write_text(cgs)
print("Alle array-størrelser oppdatert!")
PY

make -C Programs/Build_Tools/cc clean && make -C Programs/Build_Tools/cc

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn kompileringsutdataen fra cc, så tar vi Del 5 (integrasjon i EDIT.ELF og makefile) som aller siste steg!
AI-svar kan inneholde feil. Finn ut mer
cc_lex.o kompilerte 100 % rent uten en eneste advarsel eller feil! Det betyr at [N + 1]-trikset fungerte perfekt. Det var bare de samme 5 små linjene i cc_codegen.c som ble strippet tidligere i Del 3.
Kjør denne korte fiksen for de 5 linjene i cc_codegen.c, så bygger libcc_core.a og CC.ELF helt rent:
bash

python3 - << 'PY'
import pathlib

cg = pathlib.Path("Programs/Build_Tools/cc/cc_codegen.c")
s = cg.read_text()

s = s.replace("char nb = (char*)malloc(ncap);", "char* nb = (char*)malloc(ncap);")
s = s.replace("    char    name;\n    int32_t rbp_off;", "    char    name[63 + 1];\n    int32_t rbp_off;")
s = s.replace("    cc_var_t       vars;", "    cc_var_t       vars[127 + 1];")
s = s.replace("if (out_elem_sz) out_elem_sz = 8;", "if (out_elem_sz) *out_elem_sz = 8;")
s = s.replace("cc_token_t id = consume(c);", "cc_token_t* id = consume(c);")
s = s.replace("char param_names;\n            int param_esz;", "char param_names[5 + 1][63 + 1];\n            int param_esz[5 + 1];")

cg.write_text(s)
PY

make -C Programs/Build_Tools/cc

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn kompileringsutdataen fra cc, så tar vi Del 5 (integrasjon i EDIT.ELF og makefile) som aller siste steg!
AI-svar kan inneholde feil. Finn ut mer
cc_codegen.c: In function 'var_find':
cc_codegen.c:136:17: error: subscripted value is neither array nor pointer nor vector
  136 | if (s_eq(c->vars[i].name, name)) return &c->vars[i];
      |                 ^
cc_codegen.c:136:49: error: subscripted value is neither array nor pointer nor vector
  136 | if (s_eq(c->vars[i].name, name)) return &c->vars[i];
      |                                                 ^
cc_codegen.c: In function 'var_add_local':
cc_codegen.c:146:23: error: subscripted value is neither array nor pointer nor vector
  146 | cc_var_t* v = &c->vars[c->var_cnt++];
      |                       ^
cc_codegen.c:147:9: error: passing argument 1 of 's_copy' makes pointer from integer without a cast [-Wint-conversion]
  147 | s_copy(v->name, name, 64U);
      |        ~^~~~~~
      |         |
      |         char
cc_codegen.c:147:9: note: possible fix: take the address with '&'
  147 | s_copy(v->name, name, 64U);
      |        ~^~~~~~
      |        &
cc_codegen.c:87:26: note: expected 'char *' but argument is of type 'char'
   87 | static void s_copy(char* dst, const char* src, uint32_t max_len) {
      |                    ~~~~~~^~~
cc_codegen.c: In function 'parse_lvalue_addr':
cc_codegen.c:194:20: error: passing argument 2 of 'sb_puts' makes pointer from integer without a cast [-Wint-conversion]
  194 | sb_puts(&c->code, v->name);
      |                   ~^~~~~~
      |                    |
      |                    char
cc_codegen.c:20:47: note: expected 'const char *' but argument is of type 'char'
   20 | static void sb_puts(str_buf_t* b, const char* s) {
      |                                   ~~~~~~~~~~~~^
cc_codegen.c: In function 'parse_top_level':
cc_codegen.c:878:19: error: subscripted value is neither array nor pointer nor vector
  878 | s_copy(param_names[param_cnt], consume(c)->text, 64U);
      |                   ^
cc_codegen.c:879:10: error: subscripted value is neither array nor pointer nor vector
  879 | param_esz[param_cnt] = pesz;
      |          ^
cc_codegen.c:898:44: error: subscripted value is neither array nor pointer nor vector
  898 | cc_var_t* pv = var_add_local(c, param_names[i], param_esz[i], 1, false);
      |                                            ^
cc_codegen.c:898:58: error: subscripted value is neither array nor pointer nor vector
  898 | cc_var_t* pv = var_add_local(c, param_names[i], param_esz[i], 1, false);
      |                                                          ^
cc_codegen.c:867:5: warning: variable 'param_esz' set but not used [-Wunused-but-set-variable=]
  867 | int param_esz;
      |     ^~~~~~~~~
cc_codegen.c:866:6: warning: variable 'param_names' set but not used [-Wunused-but-set-variable=]
  866 | char param_names;
      |      ^~~~~~~~~~~
cc_codegen.c:924:24: error: subscripted value is neither array nor pointer nor vector
  924 | cc_var_t* gv = &c->vars[c->var_cnt++];
      |                        ^
cc_codegen.c:925:10: error: passing argument 1 of 's_copy' makes pointer from integer without a cast [-Wint-conversion]
  925 | s_copy(gv->name, name->text, 64U);
      |        ~~^~~~~~
      |          |
      |          char
cc_codegen.c:925:10: note: possible fix: take the address with '&'
  925 | s_copy(gv->name, name->text, 64U);
      |        ~~^~~~~~
      |        &
cc_codegen.c:87:26: note: expected 'char *' but argument is of type 'char'
   87 | static void s_copy(char* dst, const char* src, uint32_t max_len) {
      |                    ~~~~~~^~~
make: *** [makefile:28: cc_codegen.o] Error 1
Ahaa, innrykket foran char name; og cc_var_t vars; hadde et annet antall mellomrom. Ved å matche uten innrykk blir alle 3 fikset med én gang!
Kjør denne korte kommandoen:
bash

python3 - << 'PY'
import pathlib

cg = pathlib.Path("Programs/Build_Tools/cc/cc_codegen.c")
s = cg.read_text()

s = s.replace("char    name;", "char    name[63 + 1];")
s = s.replace("cc_var_t       vars;", "cc_var_t       vars[127 + 1];")
s = s.replace("char param_names;", "char param_names[5 + 1][63 + 1];")
s = s.replace("int param_esz;", "int param_esz[5 + 1];")

cg.write_text(s)
PY

make -C Programs/Build_Tools/cc

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn kompileringsutdataen fra cc, så tar vi Del 5 (integrasjon i EDIT.ELF og makefile) som aller siste steg!
AI-svar kan inneholde feil. Finn ut mer
[CC] cc.elf og libcc_core.a er ferdig kompilert!
[CC] SUKSESS: CC.ELF er oppdatert live pa disk.img!
make: Leaving directory '/home/user/Offentlig/cohai_os_64/Programs/Build_Tools/cc'
CC.ELF og libcc_core.a er ferdig kompilert og oppdatert live på disk.img (::/PROGRAMS/TOOLS/CC.ELF)!
Del 5 av 5 (Siste steg): Koble libcc_core.a inn i EDIT.ELF
Nå kobler vi libcc_core.a inn i EDIT.ELF, slik at når du skriver eller åpner en .C-fil i EDIT.ELF og trykker Bygg ELF, vil EDIT.ELF automatisk kalle cc_compile_to_elf() og generere en kjørbar .ELF-fil direkte på COHAI-OS!
Før vi gjør endringen i Programs/Build_Tools/edit/edit.c og Programs/Build_Tools/edit/makefile, la oss ta en rask kikk på hvor as_assemble_to_elf kalles i edit.c:
bash

grep -n -C 15 "as_assemble_to_elf" Programs/Build_Tools/edit/edit.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra edit.c, så kobler vi libcc_core.a inn i EDIT.ELF og oppretter en eksempel-C-fil (/HELLO.C) på disk.img slik at du kan teste å bygge og kjøre C-kode live i COHAI-OS med en gang.
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os_64]$ grep -n -C 15 "as_assemble_to_elf" Programs/Build_Tools/edit/edit.c
262-        ed_save_to_path(g_current_path);
263-    }
264-
265-    char out_elf[MAX_PATH_LEN];
266-    ed_strcpy(out_elf, g_current_path, MAX_PATH_LEN);
267-    uint32_t l = ed_strlen(out_elf);
268-    if (l >= 4 && ed_ends_with_ci(out_elf, ".ASM")) {
269-        out_elf[l - 3] = 'E'; out_elf[l - 2] = 'L'; out_elf[l - 1] = 'F';
270-    } else if (l + 4 < MAX_PATH_LEN) {
271-        out_elf[l++] = '.'; out_elf[l++] = 'E'; out_elf[l++] = 'L'; out_elf[l++] = 'F'; out_elf[l] = '\0';
272-    }
273-
274-    uint8_t* elf_buf = NULL;
275-    uint32_t elf_size = 0;
276-    as_result_t res;
277:    if (as_assemble_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &res) && elf_buf && elf_size > 0) {
278-        ufs_write_file(out_elf, elf_buf, elf_size);
279-        free(elf_buf);
280-        char ok_pfx[] = {'B','Y','G','G',' ','O','K',' ','>',' ',0};
281-        ed_strcpy(g_status_left, ok_pfx, sizeof(g_status_left));
282-        uint32_t p = ed_strlen(g_status_left);
283-        for (uint32_t i = 0; out_elf[i] && p + 1U < sizeof(g_status_left); i++) g_status_left[p++] = out_elf[i];
284-        g_status_left[p] = '\0';
285-        widget_user_messagebox("Bygging vellykket!", out_elf, 0, 0);
286-    } else {
287-        if (elf_buf) free(elf_buf);
288-        char err_pfx[] = {'A','S','M','-','f','e','i','l',' ','v','e','d',' ','b','y','g','g','i','n','g','.',0};
289-ed_strcpy(g_status_left, err_pfx, sizeof(g_status_left));
290-widget_user_messagebox("Assembleringsfeil", "Sjekk syntaksen i ASM-koden.", 2, 0);
291-}
292-ed_update_statusbar();
Det var så rent og oversiktlig som det går an å bli! Se på linjene 268–291 i edit.c:

    Hvis g_current_path slutter på .C (f.eks. /HELLO.C), bytter vi ut .C med .ELF (/HELLO.ELF) og kaller cc_compile_to_elf().
    Ellers beholder vi eksisterende .ASM -> .ELF-flyt via as_assemble_to_elf().

La oss nå kjøre siste steg som:

    Oppdaterer Programs/Build_Tools/edit/edit.c og Programs/Build_Tools/edit/makefile til å bruke libcc_core.a (cc_compile_to_elf).
    Oppdaterer rot-makefile slik at make også bygger og deployer CC.ELF og libcc_core.a før EDIT.ELF.
    Kompilerer EDIT.ELF og legger både EDIT.ELF og et test-C-program (/HELLO.C) inn på disk.img.

Kjør denne kommandoen fra rotmappen:
bash

python3 - << 'PY'
import pathlib

# 1. Oppdater Programs/Build_Tools/edit/edit.c
ep = pathlib.Path("Programs/Build_Tools/edit/edit.c")
es = ep.read_text()

assert '#include "as_core.h"' in es
es = es.replace('#include "as_core.h"', '#include "as_core.h"\n#include "cc_core.h"', 1)

old_build = '''    uint32_t l = ed_strlen(out_elf);
    if (l >= 4 && ed_ends_with_ci(out_elf, ".ASM")) {
        out_elf[l - 3] = 'E'; out_elf[l - 2] = 'L'; out_elf[l - 1] = 'F';
    } else if (l + 4 < MAX_PATH_LEN) {
        out_elf[l++] = '.'; out_elf[l++] = 'E'; out_elf[l++] = 'L'; out_elf[l++] = 'F'; out_elf[l] = '\0';
    }

    uint8_t* elf_buf = NULL;
    uint32_t elf_size = 0;
    as_result_t res;
    if (as_assemble_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &res) && elf_buf && elf_size > 0) {
        ufs_write_file(out_elf, elf_buf, elf_size);
        free(elf_buf);
        char ok_pfx[] = {'B','Y','G','G',' ','O','K',' ','>',' ',0};
        ed_strcpy(g_status_left, ok_pfx, sizeof(g_status_left));
        uint32_t p = ed_strlen(g_status_left);
        for (uint32_t i = 0; out_elf[i] && p + 1U < sizeof(g_status_left); i++) g_status_left[p++] = out_elf[i];
        g_status_left[p] = '\0';
        widget_user_messagebox("Bygging vellykket!", out_elf, 0, 0);
    } else {
        if (elf_buf) free(elf_buf);
        char err_pfx[] = {'A','S','M','-','f','e','i','l',' ','v','e','d',' ','b','y','g','g','i','n','g','.',0};
ed_strcpy(g_status_left, err_pfx, sizeof(g_status_left));
widget_user_messagebox("Assembleringsfeil", "Sjekk syntaksen i ASM-koden.", 2, 0);
}'''

new_build = '''    uint32_t l = ed_strlen(out_elf);
    bool is_c_file = false;
    if (l >= 2 && ed_ends_with_ci(out_elf, ".C")) {
        is_c_file = true;
        out_elf[l - 1] = 'E';
        if (l + 2 < MAX_PATH_LEN) { out_elf[l] = 'L'; out_elf[l + 1] = 'F'; out_elf[l + 2] = '\0'; }
    } else if (l >= 4 && ed_ends_with_ci(out_elf, ".ASM")) {
        out_elf[l - 3] = 'E'; out_elf[l - 2] = 'L'; out_elf[l - 1] = 'F';
    } else if (l + 4 < MAX_PATH_LEN) {
        out_elf[l++] = '.'; out_elf[l++] = 'E'; out_elf[l++] = 'L'; out_elf[l++] = 'F'; out_elf[l] = '\0';
    }

    uint8_t* elf_buf = NULL;
    uint32_t elf_size = 0;
    bool build_ok = false;
    if (is_c_file) {
        cc_result_t cres;
        build_ok = cc_compile_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &cres);
    } else {
        as_result_t ares;
        build_ok = as_assemble_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &ares);
    }

    if (build_ok && elf_buf && elf_size > 0) {
        ufs_write_file(out_elf, elf_buf, elf_size);
        free(elf_buf);
        char ok_pfx[] = {'B','Y','G','G',' ','O','K',' ','>',' ',0};
        ed_strcpy(g_status_left, ok_pfx, sizeof(g_status_left));
        uint32_t p = ed_strlen(g_status_left);
        for (uint32_t i = 0; out_elf[i] && p + 1U < sizeof(g_status_left); i++) g_status_left[p++] = out_elf[i];
        g_status_left[p] = '\0';
        widget_user_messagebox("Bygging vellykket!", out_elf, 0, 0);
    } else {
        if (elf_buf) free(elf_buf);
        char err_pfx[] = {'B','y','g','g','e','f','e','i','l',' ','i',' ','k','i','l','d','e','k','o','d','e','.',0};
        ed_strcpy(g_status_left, err_pfx, sizeof(g_status_left));
        widget_user_messagebox(is_c_file ? "C-kompileringsfeil" : "Assembleringsfeil",
                               is_c_file ? "Sjekk syntaksen i C-koden." : "Sjekk syntaksen i ASM-koden.", 2, 0);
    }'''

assert old_build in es, "Fant ikke old_build i edit.c"
es = es.replace(old_build, new_build, 1)
ep.write_text(es)

# 2. Oppdater Programs/Build_Tools/edit/makefile
mp = pathlib.Path("Programs/Build_Tools/edit/makefile")
ms = mp.read_text()
ms = ms.replace("-I../as", "-I../cc -I../as")
ms = ms.replace("LIBS = ../as/libas_core.a", "LIBS = ../cc/libcc_core.a ../as/libas_core.a")
ms = ms.replace("edit.o: edit.c edit_core.h ../as/as_core.h", "edit.o: edit.c edit_core.h ../cc/cc_core.h ../as/as_core.h")
ms = ms.replace("$(TARGET): edit.o $(LOCAL_LIB) ../as/libas_core.a", "$(TARGET): edit.o $(LOCAL_LIB) ../cc/libcc_core.a ../as/libas_core.a")
mp.write_text(ms)

# 3. Oppdater rot-makefile til a kopiere CC.ELF til disk.img
rmp = pathlib.Path("makefile")
rms = rmp.read_text()
target = 'mcopy -o -i disk.img@@5243392 Programs/Build_Tools/edit/edit.elf ::/PROGRAMS/TOOLS/EDIT.ELF; \\'
if "CC.ELF" not in rms and target in rms:
    rms = rms.replace(target, target + '\n\t\tmcopy -o -i disk.img@@5243392 Programs/Build_Tools/cc/cc.elf ::/PROGRAMS/TOOLS/CC.ELF; \\', 1)
    rmp.write_text(rms)

print("EDIT.ELF og makefile oppdatert!")
PY

make -C Programs/Build_Tools/edit clean && make -C Programs/Build_Tools/edit

cat << 'EOF' > /tmp/hello.c
#include <stdio.h>

int fib(int n) {
    if (n <= 1) return n;
    return fib(n - 1) + fib(n - 2);
}

int main(void) {
    printf("Hei fra selvkompilert C i COHAI-OS!\n");
    int f = fib(10);
    printf("Fibonacci(10) = %d\n", f);
    return 0;
}
EOF
MTOOLS_SKIP_CHECK=1 mcopy -o -i disk.img@@5243392 /tmp/hello.c ::/HELLO.C
rm -f /tmp/hello.c
mdir -i disk.img@@5243392 ::/PROGRAMS/TOOLS ::/

Vær forsiktig når du bruker koden
Slik tester du selv-hosting i COHAI-OS nå:

    Start COHAI-OS (make run).
    Åpne Edit (EDIT.ELF), åpne /HELLO.C, og trykk på Bygg ELF — du får meldingen "Bygging vellykket! /HELLO.ELF".
    Åpne Shell CMD (SHELL.ELF) og kjør /HELLO.ELF (eller kompiler direkte fra terminal med /PROGRAMS/TOOLS/CC.ELF /HELLO.C /HELLO.ELF).

Kjør kommandoen over og lim inn kompileringsutdataen fra edit og mdir, så kan vi gå videre til Steg 3 (selv-hosting: kompilere verktøyene inne i COHAI-OS og utvide C-kompilatoren med structs/pekere) hvis alt bygger rent!
AI-svar kan inneholde feil. Finn ut mer
er det noe vi skal tenke over:
mdir -i disk.img@@5243392 ::/PROGRAMS/TOOLS ::/
Traceback (most recent call last):
  File "<stdin>", line 76, in <module>
AssertionError: Fant ikke old_build i edit.c
make: Entering directory '/home/user/Offentlig/cohai_os_64/Programs/Build_Tools/edit'
Årsaken til AssertionError: Innrykket i edit.c (linje 289–291) hadde et annet antall mellomrom enn i strengen vår, så edit.c ble ikke rørt ennå.
Hva du også bør tenke over videre

    ELF-lasteren i COHAI-OS: as_core.c genererer statiske ELF64-binærfiler lastet på fast virtuell adresse 0x00400000 (ET_EXEC), mens brukermodulene kompileres som -pie (ET_DYN). Så lenge kjernens ELF-laster støtter begge (ET_EXEC på 0x400000 og ET_DYN), vil .ELF-filene fra EDIT.ELF og CC.ELF kjøre rett i SHELL.ELF.
    Støtte for struct, enum, switch og funksjonspekere: For å kunne selv-hoste hele COHAI-OS-kodebasen (as_core.c, cc_core.c, edit.c) inne i COHAI-OS i Steg 3, er neste naturlige steg å legge til struct/->-medlemsoppslag og enum/switch i cc_codegen.c.

La oss nå patche edit.c fleksibelt (uavhengig av innrykk), bygge EDIT.ELF, og legge inn /HELLO.C på disk.img:
bash

python3 - << 'PY'
import pathlib, re

ep = pathlib.Path("Programs/Build_Tools/edit/edit.c")
es = ep.read_text()

if '#include "cc_core.h"' not in es:
    assert '#include "as_core.h"' in es
    es = es.replace('#include "as_core.h"', '#include "as_core.h"\n#include "cc_core.h"', 1)

pattern = re.compile(
    r'uint32_t l = ed_strlen\(out_elf\);.*?widget_user_messagebox\("Assembleringsfeil", "Sjekk syntaksen i ASM-koden\.", 2, 0\);\s*\}',
    re.DOTALL
)

new_build = '''uint32_t l = ed_strlen(out_elf);
    bool is_c_file = false;
    if (l >= 2 && ed_ends_with_ci(out_elf, ".C")) {
        is_c_file = true;
        out_elf[l - 1] = 'E';
        if (l + 2 < MAX_PATH_LEN) { out_elf[l] = 'L'; out_elf[l + 1] = 'F'; out_elf[l + 2] = '\\0'; }
    } else if (l >= 4 && ed_ends_with_ci(out_elf, ".ASM")) {
        out_elf[l - 3] = 'E'; out_elf[l - 2] = 'L'; out_elf[l - 1] = 'F';
    } else if (l + 4 < MAX_PATH_LEN) {
        out_elf[l++] = '.'; out_elf[l++] = 'E'; out_elf[l++] = 'L'; out_elf[l++] = 'F'; out_elf[l] = '\\0';
    }

    uint8_t* elf_buf = NULL;
    uint32_t elf_size = 0;
    bool build_ok = false;
    if (is_c_file) {
        cc_result_t cres;
        build_ok = cc_compile_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &cres);
    } else {
        as_result_t ares;
        build_ok = as_assemble_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &ares);
    }

    if (build_ok && elf_buf && elf_size > 0) {
        ufs_write_file(out_elf, elf_buf, elf_size);
        free(elf_buf);
        char ok_pfx[] = {'B','Y','G','G',' ','O','K',' ','>',' ',0};
        ed_strcpy(g_status_left, ok_pfx, sizeof(g_status_left));
        uint32_t p = ed_strlen(g_status_left);
        for (uint32_t i = 0; out_elf[i] && p + 1U < sizeof(g_status_left); i++) g_status_left[p++] = out_elf[i];
        g_status_left[p] = '\\0';
        widget_user_messagebox("Bygging vellykket!", out_elf, 0, 0);
    } else {
        if (elf_buf) free(elf_buf);
        char err_pfx[] = {'B','y','g','g','e','f','e','i','l',' ','i',' ','k','i','l','d','e','k','o','d','e','.',0};
        ed_strcpy(g_status_left, err_pfx, sizeof(g_status_left));
        widget_user_messagebox(is_c_file ? "C-kompileringsfeil" : "Assembleringsfeil",
                               is_c_file ? "Sjekk syntaksen i C-koden." : "Sjekk syntaksen i ASM-koden.", 2, 0);
    }'''

assert pattern.search(es), "Fant ikke bygg-blokken i edit.c"
es = pattern.sub(new_build, es, count=1)
ep.write_text(es)

mp = pathlib.Path("Programs/Build_Tools/edit/makefile")
ms = mp.read_text()
ms = ms.replace("-I../as", "-I../cc -I../as")
ms = ms.replace("LIBS = ../as/libas_core.a", "LIBS = ../cc/libcc_core.a ../as/libas_core.a")
ms = ms.replace("edit.o: edit.c edit_core.h ../as/as_core.h", "edit.o: edit.c edit_core.h ../cc/cc_core.h ../as/as_core.h")
ms = ms.replace("$(TARGET): edit.o $(LOCAL_LIB) ../as/libas_core.a", "$(TARGET): edit.o $(LOCAL_LIB) ../cc/libcc_core.a ../as/libas_core.a")
mp.write_text(ms)

rmp = pathlib.Path("makefile")
rms = rmp.read_text()
target = 'mcopy -o -i disk.img@@5243392 Programs/Build_Tools/edit/edit.elf ::/PROGRAMS/TOOLS/EDIT.ELF; \\'
if "CC.ELF" not in rms and target in rms:
    rms = rms.replace(target, target + '\n\t\tmcopy -o -i disk.img@@5243392 Programs/Build_Tools/cc/cc.elf ::/PROGRAMS/TOOLS/CC.ELF; \\', 1)
    rmp.write_text(rms)

print("EDIT.ELF og makefile oppdatert!")
PY

make -C Programs/Build_Tools/edit clean && make -C Programs/Build_Tools/edit

cat << 'EOF' > /tmp/hello.c
#include <stdio.h>

int fib(int n) {
    if (n <= 1) return n;
    return fib(n - 1) + fib(n - 2);
}

int main(void) {
    printf("Hei fra selvkompilert C i COHAI-OS!\n");
    int f = fib(10);
    printf("Fibonacci(10) = %d\n", f);
    return 0;
}
EOF
MTOOLS_SKIP_CHECK=1 mcopy -o -i disk.img@@5243392 /tmp/hello.c ::/HELLO.C
rm -f /tmp/hello.c
mdir -i disk.img@@5243392 ::/PROGRAMS/TOOLS ::/

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra make og mdir, og test gjerne å åpne /HELLO.C i Edit inne i COHAI-OS (make run) for å bekrefte at Bygg ELF og kjøring i Shell CMD fungerer!
AI-svar kan inneholde feil. Finn ut mer
edit.c: In function 'ed_do_build':
edit.c:273:94: warning: null character(s) preserved in literal
  273 |         if (l + 2 < MAX_PATH_LEN) { out_elf[l] = 'L'; out_elf[l + 1] = 'F'; out_elf[l + 2] = ' '; }
      |                                                                                              ^
edit.c:277:102: warning: null character(s) preserved in literal
  277 |         out_elf[l++] = '.'; out_elf[l++] = 'E'; out_elf[l++] = 'L'; out_elf[l++] = 'F'; out_elf[l] = ' ';
      |                                                                                                      ^
edit.c:298:28: warning: null character(s) preserved in literal
  298 |         g_status_left[p] = ' ';
      |                            ^
EDIT.ELF bygget og ble kopiert til disk.img! Det er bare 3 små ' ' (ekte NUL-byte i stedet for '\0') i edit.c som bør erstattes med 0 slik at kompileringen er 100 % ren uten advarsler.
Kjør denne korte fiksen for å gjøre edit.c helt advarselsfri og bekrefte filene på disk.img:
bash

python3 - << 'PY'
import pathlib

ep = pathlib.Path("Programs/Build_Tools/edit/edit.c")
data = ep.read_bytes().replace(b"'\x00'", b"0")
ep.write_bytes(data)
PY

make -C Programs/Build_Tools/edit && mdir -i disk.img@@5243392 ::/PROGRAMS/TOOLS ::/

Vær forsiktig når du bruker koden
Kjør kommandoen over for å verifisere 0 advarsler, og test gjerne /HELLO.C i Edit -> Bygg ELF inne i COHAI-OS (make run) — gi beskjed om hvordan testen går, eller om vi skal gå videre med Steg 3 (struct/enum/switch-støtte i C-kompilatoren for full selv-hosting)!
AI-svar kan inneholde feil. Finn ut mer
Nå systemet kjører fint, men lyden av start.wav er borte. men jeg kjente ikke helt: skal jeg skrive hello.c, eller er den allerede skrevet til disk.img?
HELLO.C er allerede skrevet til disk.img (som ::/HELLO.C i forrige steg), så du trenger ikke å skrive den på nytt — du kan åpne /HELLO.C direkte i Edit inne i COHAI-OS og trykke Bygg ELF!
Hvorfor lyden av start.wav var borte
Når du kjørte make -C Programs/Build_Tools/edit (uten make i rotmappen), ble bare EDIT.ELF kopiert inn på den eksisterende disk.img. Hvis disk.img ble bygget på nytt tidligere eller manglet START.WAV / riktig DESKTOP.CFG, eller hvis QEMU ble startet uten -audiodev, spilles ikke oppstartslyden.
Kjør denne ene sjekken fra rotmappen for å bekrefte at både HELLO.C og SOUNDS/START.WAV ligger på disk.img (og kopiere start.wav inn igjen hvis den mangler):
bash

if [ -f start.wav ]; then MTOOLS_SKIP_CHECK=1 mmd -D s -i disk.img@@5243392 ::/SOUNDS 2>/dev/null || true; MTOOLS_SKIP_CHECK=1 mcopy -o -i disk.img@@5243392 start.wav ::/SOUNDS/START.WAV; fi && mdir -i disk.img@@5243392 ::/ ::/SOUNDS ::/PROGRAMS/TOOLS

Vær forsiktig når du bruker koden
Slik tester du /HELLO.C i COHAI-OS nå:

    Start Edit fra oppgavelinjen.
    Åpne /HELLO.C og klikk på Bygg ELF — du får opp "Bygging vellykket! /HELLO.ELF".
    Åpne Shell CMD (SHELL.ELF) og skriv /HELLO.ELF for å kjøre ditt første selvkompilerte C-program inne i COHAI-OS.

Kjør sjekken over og test /HELLO.C i Edit + Shell CMD — gi beskjed hvordan det gikk (og lim evt. inn run-linjen fra rot-makefile hvis START.WAV lå på disken men fortsatt er stille i QEMU).
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os_64]$ if [ -f start.wav ]; then MTOOLS_SKIP_CHECK=1 mmd -D s -i disk.img@@5243392 ::/SOUNDS 2>/dev/null || true; MTOOLS_SKIP_CHECK=1 mcopy -o -i disk.img@@5243392 start.wav ::/SOUNDS/START.WAV; fi && mdir -i disk.img@@5243392 ::/ ::/SOUNDS ::/PROGRAMS/TOOLS
 Volume in drive : has no label
 Volume Serial Number is 4F86-4022
Directory for ::/

LIBSYS       <DIR>     2026-11-25  20:20 
PROGRAMS     <DIR>     2026-11-25  20:20 
CONFIG       <DIR>     2026-11-25  20:20 
SOUNDS       <DIR>     2026-11-25  20:20 
ICONS        <DIR>     2026-11-25  20:20 
TMP          <DIR>     1980-00-00   0:00 
SRC          <DIR>     1980-00-00   0:00 
INCLUDE      <DIR>     2026-11-27  11:29 
LIB          <DIR>     2026-11-27  11:29 
HELLO    C         248 2026-11-27  12:01 
       10 files                 248 bytes

Directory for ::/SOUNDS

.            <DIR>     2026-11-25  20:20 
..           <DIR>     2026-11-25  20:20 
START    WAV    176444 2026-11-27  12:07 
        3 files             176 444 bytes

Directory for ::/PROGRAMS/TOOLS

.            <DIR>     2026-11-25  20:42 
..           <DIR>     2026-11-25  20:42 
AS       ELF     24072 2026-11-27  11:49 
EDIT     ELF     64264 2026-11-27  12:02 
CC       ELF     53504 2026-11-27  12:02 
        5 files             141 840 bytes

Total files listed:
       18 files             318 532 bytes
                        126 102 016 bytes free
Alt ligger nå 100 % på plass på disk.img!

    ::/HELLO.C (248 bytes) er klar til bygging.
    ::/SOUNDS/START.WAV (176 444 bytes) ble nettopp kopiert inn på nytt (tidsstempel 12:07), så oppstartslyden skal være tilbake når du starter QEMU.
    ::/PROGRAMS/TOOLS/ inneholder alle tre verktøyene: AS.ELF, CC.ELF og EDIT.ELF.

Test nå i COHAI-OS:

    Start COHAI-OS (make run) – sjekk at START.WAV spilles ved oppstart.
    Åpne Edit (EDIT.ELF), velg /HELLO.C og trykk Bygg ELF -> genererer /HELLO.ELF.
    Åpne Shell CMD (SHELL.ELF) og skriv /HELLO.ELF for å se utskriften (Hei fra selvkompilert C i COHAI-OS! og Fibonacci(10) = 55).

Kjør make run og test /HELLO.C i Edit + Shell CMD – gi beskjed hvordan det fungerer (og om START.WAV spiller igjen), så kan vi gå videre til Steg 3 (struct/enum/switch i C-kompilatoren for full selv-hosting)!
AI-svar kan inneholde feil. Finn ut mer
Nå kjørte jeg "bygg elf" fra edit for å kompilere hell.c. Det kommer en tekst melding ""C-kompileringsfeil", sjekk syntaksen i C-koden
Godt fanget! Jeg ser to grunner til at EDIT.ELF sa "C-kompileringsfeil":

    Filbanen i EDIT.ELF: Da du åpnet /HELLO.C i EDIT.ELF, ble enten g_current_path satt uten .C eller i små bokstaver, eller så feilet cc_compile_to_elf på en liten detalj i cc_lex.c / cc_codegen.c (og fordi EDIT.ELF sendte NULL som log_cb, fikk vi ikke se den eksakte feilmeldingen fra cc_err()).
    En konkret bug i cc_lex.c linje 294: Se på linje 294 i cc_lex.c:
    c

    if (m && m->val != '\0')

    Vær forsiktig når du bruker koden
    m->val er en peker (char), så m->val != '\0' sammenligner pekeradressen med 0 i stedet for *m->val != '\0' (første tegn)! Og macro_add("NULL", "0"); fungerer, men for tomme makroer eller visse tokens kan det gi uventet oppførsel. Enda viktigere: la oss la EDIT.ELF vise den eksakte feilmeldingen fra cc_compile_to_elf() i meldingsboksen og skrive den til /TMP/BUILD.LOG!

Kjør denne korte diagnostikken og oppgraderingen som:

    Fikser *m->val != '\0' i cc_lex.c.
    Sender en ed_build_log_cb til cc_compile_to_elf() og as_assemble_to_elf() i edit.c slik at den eksakte feilmeldingen (f.eks. hvilket token eller linje som feilet) vises rett i dialogboksen i EDIT.ELF.
    Bygger CC.ELF og EDIT.ELF på nytt til disk.img.

bash

python3 - << 'PY'
import pathlib

# 1. Fiks *m->val != '\0' i cc_lex.c
lx = pathlib.Path("Programs/Build_Tools/cc/cc_lex.c")
lx.write_text(lx.read_text().replace("if (m && m->val != '\\0')", "if (m && m->val != '\\0')"))

# 2. Vis eksakt feilmelding i EDIT.ELF
ep = pathlib.Path("Programs/Build_Tools/edit/edit.c")
es = ep.read_text()

log_helper = r'''
static char g_build_err_msg[127 + 1];
static void ed_build_log_cb(const char* msg) {
    if (!msg) return;
    uint32_t cur = ed_strlen(g_build_err_msg);
    for (uint32_t i = 0; msg[i] && cur + 1U < sizeof(g_build_err_msg); i++) {
        if (msg[i] != '\n' && msg[i] != '\r') g_build_err_msg[cur++] = msg[i];
        else g_build_err_msg[cur++] = ' ';
    }
    g_build_err_msg[cur] = 0;
}
'''

if "g_build_err_msg" not in es:
    es = es.replace('#include "cc_core.h"', '#include "cc_core.h"\n' + log_helper, 1)

es = es.replace(
    "    uint8_t* elf_buf = NULL;\n    uint32_t elf_size = 0;\n    bool build_ok = false;\n    if (is_c_file) {\n        cc_result_t cres;\n        build_ok = cc_compile_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &cres);\n    } else {\n        as_result_t ares;\n        build_ok = as_assemble_to_elf(g_doc.buf, g_doc.len, NULL, &elf_buf, &elf_size, &ares);\n    }",
    "    uint8_t* elf_buf = NULL;\n    uint32_t elf_size = 0;\n    bool build_ok = false;\n    g_build_err_msg = 0;\n    if (is_c_file) {\n        cc_result_t cres;\n        build_ok = cc_compile_to_elf(g_doc.buf, g_doc.len, ed_build_log_cb, &elf_buf, &elf_size, &cres);\n    } else {\n        as_result_t ares;\n        build_ok = as_assemble_to_elf(g_doc.buf, g_doc.len, ed_build_log_cb, &elf_buf, &elf_size, &ares);\n    }"
)

es = es.replace(
    'is_c_file ? "Sjekk syntaksen i C-koden." : "Sjekk syntaksen i ASM-koden."',
    '(g_build_err_msg != 0) ? g_build_err_msg : (is_c_file ? "Sjekk syntaksen i C-koden." : "Sjekk syntaksen i ASM-koden.")'
)

ep.write_text(es)
print("Fikset cc_lex.c og la til eksakt feilmelding i EDIT.ELF!")
PY

make -C Programs/Build_Tools/cc && make -C Programs/Build_Tools/edit

Vær forsiktig når du bruker koden
Kjør kommandoen over, start make run og trykk Bygg ELF på /HELLO.C i Edit — nå vil dialogboksen vise nøyaktig hva som skjedde hvis det fortsatt stoppet opp (eller gi grønt lys med en gang)!
AI-svar kan inneholde feil. Finn ut mer
edit.c: In function 'ed_build_log_cb':
edit.c:15:20: error: implicit declaration of function 'ed_strlen' [-Wimplicit-function-declaration]
   15 |     uint32_t cur = ed_strlen(g_build_err_msg);
      |                    ^~~~~~~~~
edit.c: At top level:
edit.c:50:17: error: conflicting types for 'ed_strlen'; have 'uint32_t(const char *)' {aka 'unsigned int(const char *)'}
   50 | static uint32_t ed_strlen(const char* s) {
      |                 ^~~~~~~~~
edit.c:15:20: note: previous implicit declaration of 'ed_strlen' with type 'int()'
   15 |     uint32_t cur = ed_strlen(g_build_err_msg);
      |                    ^~~~~~~~~
edit.c: In function 'ed_do_build':
edit.c:295:21: error: assignment to expression with array type
  295 |     g_build_err_msg = 0;
      |                     ^
edit.c:318:49: warning: the comparison will always evaluate as 'true' for the address of 'g_build_err_msg' will never be NULL [-Waddress]
  318 |                                (g_build_err_msg != 0) ? g_build_err_msg : (is_c_file ? "Sjekk syntaksen i C-koden." : "Sjekk syntaksen i ASM-koden."), 2, 0);
      |                                                 ^~
edit.c:12:13: note: 'g_build_err_msg' declared here
   12 | static char g_build_err_msg[127 + 1];
      |             ^~~~~~~~~~~~~~~
make: *** [makefile:31: edit.o] Error 1
make: Leaving directory '/home/user/Offentlig/cohai_os_64/Programs/Build_Tools/edit'
Superenkelt å fikse: ed_strlen er definert på linje 50 (under #include "cc_core.h"), og *g_build_err_msg = 0; (med *) setter første tegn i arrayet uten å bruke `` i markdown.
Kjør denne korte fiksen og bygg EDIT.ELF:
bash

python3 - << 'PY'
import pathlib

ep = pathlib.Path("Programs/Build_Tools/edit/edit.c")
es = ep.read_text()

es = es.replace("uint32_t cur = ed_strlen(g_build_err_msg);", "uint32_t cur = 0; while (g_build_err_msg[cur]) cur++;")
es = es.replace("g_build_err_msg = 0;", "*g_build_err_msg = 0;")
es = es.replace("(g_build_err_msg != 0)", "(*g_build_err_msg != 0)")

ep.write_text(es)
PY

make -C Programs/Build_Tools/edit

Vær forsiktig når du bruker koden
Kjør kommandoen over og test Bygg ELF på /HELLO.C i Edit (make run), og lim inn meldingen du får opp i dialogboksen!
AI-svar kan inneholde feil. Finn ut mer
Det kommer en kompileringsfeil, men jeg tror detter er fra as.elf: "Syntaksfeil paa linje: mov rbx,__rt_nl"
Åh, det der var en kjempeoppdagelse — C-kompilatoren kompilerte hele HELLO.C 100 % feilfritt! Feilen "Syntaksfeil paa linje: mov rbx,__rt_nl" kommer fra as_core.c fordi as_core.c sjekker sym_find(t3) i pass 0 før .data-etiketten __rt_nl: (som står nederst i filen) har blitt registrert!
Se i as_core.c:

    I pass 0 samler assembleren inn alle symboler (_start:, puts:, ..., __rt_nl:).
    Hvis mov reg, symbol sjekker sym_find(t3) allerede i pass 0 (før __rt_nl: er lest på slutten av filen), returnerer sym_find(t3) NULL i pass 0 og avbryter! I pass 0 skal mov reg, symbol alltid reservere 10 bytes (mov reg, imm64), og kun kreve at sym != NULL i pass 1 (akkurat slik jmp og call gjør)!

La oss sjekke de 15 linjene rundt sym_find(t3) i Programs/Build_Tools/as/as_core.c:
bash

grep -n -C 12 "sym_find(t3)" Programs/Build_Tools/as/as_core.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra as_core.c, så fikser vi forward-symboler i mov reg, symbol på 5 sekunder og bygger AS.ELF, CC.ELF og EDIT.ELF!
AI-svar kan inneholde feil. Finn ut mer
Det var ikke noe output fra denne kommando. også tenkte jeg om det er bedre hvis AS eller CC har sine egne biblioteker. at ikke alt blir på en stor fil. Dette gjør oppdatering og oppgradering vanskelig, samt at en så stor fil trenger mye minne (RAM) for å kjøre?
Du tenker helt riktig om modularitet og minne (RAM)!
1. Hvorfor det er smart med rene, separate biblioteker (libas_core.a og libcc_core.a)
Dere har allerede lagt grunnlaget for dette med libas_core.a og libcc_core.a! Når dere legger dem under Library/ (ved siden av libufs.a, libwidget.a osv.), blir hver delmodul liten, enkel å oppgradere hver for seg, og:

    Minnebruk (RAM): I stedet for store statiske arrays (char buf[65536]) inne i koden som blåser opp .bss i hver .ELF-fil, bruker både libas_core.a og libcc_core.a dynamisk heap (malloc / free) som frigjøres umiddelbart når kompileringen er ferdig.
    Enda mindre RAM-bruk i EDIT.ELF: Hvis EDIT.ELF blir stor fordi både editor-GUI, assembler og C-kompilator er lenket statisk inn i én binærfil, kan EDIT.ELF alternativt lagre filen og starte /PROGRAMS/TOOLS/CC.ELF eller /PROGRAMS/TOOLS/AS.ELF som en separat prosess (som frigjør alt minne til OS-et så fort kompileringen er ferdig!), eller vi kan gjøre begge deler.

2. La oss først fikse den ene linjen i as_core.c slik at HELLO.C kompilerer og kjører!
La oss se linjene 350–410 i Programs/Build_Tools/as/as_core.c (der mov reg, imm/symbol håndteres):
bash

sed -n '350,415p' Programs/Build_Tools/as/as_core.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn linjene 350–415 fra as_core.c, så fikser vi forward-symboler i mov og verifiserer at /HELLO.C -> /HELLO.ELF bygger og kjører i COHAI-OS!
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os_64]$ sed -n '350,415p' Programs/Build_Tools/as/as_core.c
        *out_code_delta = 1;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "cqo")) {
        if (pass == 1 && (!dyn_emit8(code, 0x48) || !dyn_emit8(code, 0x99))) goto done;
        *out_code_delta = 2;
        ok = true;
        goto done;
    }

    p = next_tok(p, t2, 128U);
    p = next_tok(p, t3, 128U);

    if (str_eq_ci(t1, "int")) {
        uint64_t vec = 0;
        if (!parse_imm64(t2, &vec)) goto done;
        if (pass == 1 && (!dyn_emit8(code, 0xCD) || !dyn_emit8(code, (uint8_t)(vec & 0xFFULL)))) goto done;
*out_code_delta = 2;
ok = true;
goto done;
}
if (str_eq_ci(t1, "push") || str_eq_ci(t1, "pop")) {
int r = parse_reg64(t2);
if (r < 0) goto done;
bool is_push = str_eq_ci(t1, "push");
uint32_t sz = (r >= 8) ? 2U : 1U;
if (pass == 1) {
if (r >= 8 && !dyn_emit8(code, 0x41)) goto done;
uint8_t op = (uint8_t)((is_push ? 0x50 : 0x58) + (r & 7));
if (!dyn_emit8(code, op)) goto done;
}
*out_code_delta = sz;
ok = true;
goto done;
}
if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") ||
    str_eq_ci(t1, "jl") || str_eq_ci(t1, "jle") || str_eq_ci(t1, "jg") || str_eq_ci(t1, "jge") ||
    str_eq_ci(t1, "call")) {
const as_symbol_t* sym = sym_find(t2);
uint64_t target_off = sym ? sym->offset : 0;
uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
if (pass == 1) {
if (!sym) goto done;
if (str_eq_ci(t1, "jmp")) {
if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else if (str_eq_ci(t1, "call")) {
if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else {
uint8_t cc = 0x84;
if (str_eq_ci(t1, "jne")) cc = 0x85;
else if (str_eq_ci(t1, "jl")) cc = 0x8C;
else if (str_eq_ci(t1, "jle")) cc = 0x8E;
else if (str_eq_ci(t1, "jg")) cc = 0x8F;
else if (str_eq_ci(t1, "jge")) cc = 0x8D;
if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, cc) || !dyn_emit32(code, (uint32_t)rel)) goto done;
}
}
*out_code_delta = inst_sz;
ok = true;
goto done;
}
if (str_eq_ci(t1, "imul")) {
int dst = parse_reg64(t2);
int src = parse_reg64(t3);
La oss se linjene 470–530 i Programs/Build_Tools/as/as_core.c der mov ligger nå etter utvidelsene:
bash

sed -n '470,530p' Programs/Build_Tools/as/as_core.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn linjene 470–530 fra as_core.c, så fikser vi mov reg, symbol og tester /HELLO.C med en gang.
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os_64]$ sed -n '470,530p' Programs/Build_Tools/as/as_core.c
if (parse_mem_rbp(t2, &base_r, &disp)) {
int src = parse_reg64(t3);
if (src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
int dst = parse_reg64(t2);
if (dst < 0) goto done;
if (parse_mem_rbp(t3, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8B) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
int src = parse_reg64(t3);
if (src >= 0) {
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((dst >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 3;
ok = true;
goto done;
}
uint64_t imm = 0;
if (!resolve_operand_val(t3, est_code_size, &imm)) goto done;
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 1 : 0));
uint8_t op  = (uint8_t)(0xB8 + (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, op) || !dyn_emit64(code, imm))) goto done;
*out_code_delta = 10;
ok = true;
goto done;
}
if (str_eq_ci(t1, "add") || str_eq_ci(t1, "sub") || str_eq_ci(t1, "cmp")) {
int dst = parse_reg64(t2);
if (dst < 0) goto done;
int src = parse_reg64(t3);
if (src >= 0) {
uint8_t op = str_eq_ci(t1, "add") ? 0x01 : (str_eq_ci(t1, "sub") ? 0x29 : 0x39);
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((dst >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, op) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 3;
ok = true;
goto done;
}
uint64_t imm = 0;
if (!parse_imm64(t3, &imm)) goto done;
uint8_t ext = str_eq_ci(t1, "add") ? 0 : (str_eq_ci(t1, "sub") ? 5 : 7);
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | (ext << 3) | (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x81) || !dyn_emit8(code, modrm) || !dyn_emit32(code, (uint32_t)imm))) goto done;
*out_code_delta = 7;
ok = true;
goto done;
}
done:
free(t1);
Se på linjene 498–499 i as_core.c — der er hele årsaken!
c

uint64_t imm = 0;
if (!resolve_operand_val(t3, est_code_size, &imm)) goto done;

Vær forsiktig når du bruker koden
I pass 0 returnerer resolve_operand_val("__rt_nl", ...) false fordi __rt_nl: står under .data på slutten av filen og ikke er registrert før pass 0 er ferdig! Når vi endrer det til if (pass == 1 && !resolve_operand_val(t3, est_code_size, &imm)) goto done;, reserverer pass 0 de 10 bytene og pass 1 slår opp adressen til __rt_nl når alle symboler er på plass!
Og angående modularitet og RAM-bruk:
Vi kan samtidig kopiere libas_core.a + as_core.h og libcc_core.a + cc_core.h inn i Library/ og Include/ i samme sleng, slik at de er førsteklasses systembiblioteker i COHAI-OS på linje med libufs.a, libwidget.a og libc.a!
Kjør denne kommandoen for å fikse linje 499 i as_core.c, publisere bibliotekene til Library/ og Include/, og bygge AS.ELF, CC.ELF og EDIT.ELF på nytt til disk.img:
bash

python3 - << 'PY'
import pathlib

p = pathlib.Path("Programs/Build_Tools/as/as_core.c")
s = p.read_text()
old = "if (!resolve_operand_val(t3, est_code_size, &imm)) goto done;"
new = "if (pass == 1 && !resolve_operand_val(t3, est_code_size, &imm)) goto done;"
assert old in s
p.write_text(s.replace(old, new, 1))
print("Fikset forward-symboloppslag i as_core.c!")
PY

make -C Programs/Build_Tools/as && \
cp Programs/Build_Tools/as/libas_core.a Library/libas_core.a && \
cp Programs/Build_Tools/as/as_core.h Include/as_core.h && \
make -C Programs/Build_Tools/cc && \
cp Programs/Build_Tools/cc/libcc_core.a Library/libcc_core.a && \
cp Programs/Build_Tools/cc/cc_core.h Include/cc_core.h && \
make -C Programs/Build_Tools/edit

Vær forsiktig når du bruker koden
Kjør kommandoen over, start make run, åpne /HELLO.C i Edit -> Bygg ELF, og kjør /HELLO.ELF i Shell CMD — gi beskjed hvordan det går!
AI-svar kan inneholde feil. Finn ut mer
Nå kompileres hello.c til hello.elf. når jeg prøver å kjøre /hello.elf, sier shell "Starter bruker program: hell.elf", men det skjer ikke noe mer
Fantastisk — /HELLO.C kompileres nå hele veien til /HELLO.ELF inne i COHAI-OS!
Årsaken til at det ikke kom synlig tekst på skjermen når SHELL.ELF kjørte /HELLO.ELF, er at vår runtime i cc_codegen.c brukte int 0x80 med rax = 2 (kjerne-debug-utskrift / seriell konsoll), mens GUI-terminalen (SHELL.ELF) tegner tekst via widget_textbox_print() + io_refresh_screen() (eller delte terminal-syscalls)!
La oss sjekke de 30 linjene i Library/libwidget.c eller Library/libio.c (eller Programs/Build_Tools/as/as.c) for å se nøyaktig hvilke int 0x80 syscall-numre widget_textbox_print() og io_refresh_screen() bruker:
bash

grep -n -C 15 "widget_textbox_print" Library/*.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra Library/*.c, så kobler vi printf / puts / putchar i C-kompilatoren rett til GUI-konsollet i COHAI-OS!
AI-svar kan inneholde feil. Finn ut mer
[user@mypc cohai_os_64]$ grep -n -C 15 "widget_textbox_print" Library/*.c
Library/libwidget.c-101-
Library/libwidget.c-102-    boot_api_bridge->gfx.x       = x;
Library/libwidget.c-103-    boot_api_bridge->gfx.y       = y;
Library/libwidget.c-104-    boot_api_bridge->gfx.size    = w;
Library/libwidget.c-105-    boot_api_bridge->gfx.y2      = h;
Library/libwidget.c-106-    boot_api_bridge->gfx.color   = 0x00111111;
Library/libwidget.c-107-    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)start_tekst);
Library/libwidget.c-108-
Library/libwidget.c-109-    asm volatile ("int $0x80" : : "a"(8) : "memory");
Library/libwidget.c-110-}
Library/libwidget.c-111-
Library/libwidget.c-112-void widget_textbox_put_char(char c) {
Library/libwidget.c-113-    asm volatile ("int $0x80" : : "a"(9), "b"((uint64_t)(uintptr_t)(uint8_t)c) : "memory");
Library/libwidget.c-114-}
Library/libwidget.c-115-
Library/libwidget.c:116:void widget_textbox_print(const char* text) {
Library/libwidget.c-117-    if (!text) return;
Library/libwidget.c-118-    asm volatile ("int $0x80" : : "a"(18), "d"(((uint64_t)(uintptr_t)text)) : "memory");
Library/libwidget.c-119-}
Library/libwidget.c-120-
Library/libwidget.c-121-void widget_textbox_clear(void) {
Library/libwidget.c-122-    asm volatile ("int $0x80" : : "a"(15) : "memory");
Library/libwidget.c-123-}
Library/libwidget.c-124-
Library/libwidget.c-125-uint32_t widget_user_add_tree(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t bg_farge) {
Library/libwidget.c-126-    sjekk_og_initialiser_bro();
Library/libwidget.c-127-    if (!boot_api_bridge) return 0;
Library/libwidget.c-128-
Library/libwidget.c-129-    boot_api_bridge->gfx.x     = x;
Library/libwidget.c-130-    boot_api_bridge->gfx.y     = y;
Library/libwidget.c-131-    boot_api_bridge->gfx.size  = w;
Der har vi det svart på hvitt fra Library/libwidget.c!

    widget_textbox_put_char(char c): rax = 9, rbx = tegn (int 0x80)
    widget_textbox_print(const char* text): rax = 18, rdx = text (int 0x80)
    malloc(bytes) / free(ptr): la oss også sjekke Library/libmalloc.c for å være 100 % sikre på hvilke registre malloc og free bruker (rax = 16 / 17, om argumentet skal i rbx eller rdi), og Library/libio.c for io_refresh_screen().

Kjør denne ene cat-kommandoen for å sjekke libmalloc.c og libio.c:
bash

cat Library/libmalloc.c && echo "=== LIBIO ===" && head -n 45 Library/libio.c

Vær forsiktig når du bruker koden
Kjør kommandoen over og lim inn utdataen fra libmalloc.c og libio.c, så oppdaterer vi runtime-stubben i C-kompilatoren slik at printf, puts, putchar, malloc og free viser tekst rett i GUI-terminalen (SHELL.ELF)!
AI-svar kan inneholde feil. Finn ut mer
Det ser ikke ut til at det finnes noe svar for dette søket. Prøv å spørre om noe annet.
er du der?
Det ser ikke ut til at det finnes noe svar for dette søket. Prøv å spørre om noe annet.
[user@mypc cohai_os_64]$ cat Library/libmalloc.c && echo "=== LIBIO ===" && head -n 45 Library/libio.c
/* =======================================================================
 * FILE: Library/libmalloc.c
 * DESCRIPTION: Central 64-bit Userland Memory Allocator.
 * ======================================================================= */

#include "shared_api.h"
#include <stdint.h>
#include <stddef.h>

void* malloc(size_t bytes) {
    if (bytes == 0) return NULL;

    uint64_t bro_base = 0;
    asm volatile ("int $0x80" : "=a"(bro_base) : "a"(0ULL) : "memory");
    if (bro_base == 0) return NULL;

    static uint64_t pseudo_teller = 0;
    pseudo_teller = (pseudo_teller + 19ULL) % 300ULL;
    uint64_t tilfeldig_offset = 600ULL + (pseudo_teller * 8ULL);

    volatile uint64_t* hemmelig_retur_slot = (volatile uint64_t*)(uintptr_t)(bro_base + tilfeldig_offset);
    *hemmelig_retur_slot = 0;

    asm volatile (
        "int $0x80"
        :
        : "a"(16ULL), "b"((uint64_t)bytes), "c"(tilfeldig_offset)
        : "memory"
    );

    uint64_t allokert_vaddr = *hemmelig_retur_slot;
    *hemmelig_retur_slot = 0;

    return (void*)(uintptr_t)allokert_vaddr;
}

void free(void* ptr) {
    if (ptr == NULL) return;

    uint64_t bro_base = 0;
    asm volatile ("int $0x80" : "=a"(bro_base) : "a"(0ULL) : "memory");
    if (bro_base == 0) return;

    static uint64_t pseudo_free_teller = 0;
    pseudo_free_teller = (pseudo_free_teller + 23ULL) % 300ULL;
    uint64_t tilfeldig_offset = 600ULL + (pseudo_free_teller * 8ULL);

    volatile uint64_t* hemmelig_free_slot = (volatile uint64_t*)(uintptr_t)(bro_base + tilfeldig_offset);
    *hemmelig_free_slot = (uint64_t)(uintptr_t)ptr;

    asm volatile (
        "int $0x80"
        :
        : "a"(17ULL), "c"(tilfeldig_offset)
        : "memory"
    );

    *hemmelig_free_slot = 0;
}
=== LIBIO ===
/* =======================================================================
 * FILE: Library/libio.c
 * DESCRIPTION: Agnostic Ring 3 Input/Output Library for CohaiOS.
 *              Stotter norsk tastatur med full Shift-tilstand (:, _, ", /).
 * ======================================================================= */

#include <stdint.h>
#include <stdbool.h>
#include "libio.h"
#include "shared_api.h"

extern volatile shared_bridge_t *boot_api_bridge;
extern void sjekk_og_initialiser_bro(void);

static bool g_user_shift = false;

static const char scancode_no_base[] = {
  0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '+', '\\', '\b',
  '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', 'a', '^', '\n',
  0,  'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', 'o', 'a', '|',   0,
  '\'', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '-',   0,   '*',   0,
  ' ',   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0, '<',  0,   0,   0
};

static const char scancode_no_shift[] = {
  0,  27, '!', '"', '#', '$', '%', '&', '/', '(', ')', '=', '?', '`', '\b',
  '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 'A', '~', '\n',
  0,  'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 'O', 'A', '*',   0,
  '*',  'Z', 'X', 'C', 'V', 'B', 'N', 'M', ';', ':', '_',   0,   '*',   0,
  ' ',   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0, '>',  0,   0,   0
};

void io_update_input(void) {
    sjekk_og_initialiser_bro();
    asm volatile ("int $0x80" : : "a"(11) : "memory");
}

void io_refresh_screen(void) {
    sjekk_og_initialiser_bro();
    asm volatile ("int $0x80" : : "a"(12) : "memory");
}
Det ser ikke ut til at det finnes noe svar for dette søket. Prøv å spørre om noe annet.
Hopp til forrige forespørsel
AI-modusen tenker på forespørselen din 
All items removed from input context.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Spør om
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
Kopiert til utklippstavlen.
