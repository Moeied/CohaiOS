/* =======================================================================
 * Library/libtext.c - Dedikert tekstbibliotek for CohaiOS Brukerland
 * ======================================================================= */
#include <stdint.h>
#include <stddef.h>

void print_streng(uint32_t x, uint32_t y, const char *str, uint32_t color) {
    if (str == NULL) return;

    // Vi pakker argumentene inn i x86-registre og fyrer av int 0x80!
    asm volatile (
        "int $0x80"
        :
        : "a"(4),     // EAX = Systemkall 4 (Print streng)
    "b"(str),   // EBX = Direkte peker til strengen i brukerland-minnet
                  "c"(x),     // ECX = X-koordinat
                  "d"(y),     // EDX = Y-koordinat
                  "S"(color)  // ESI = Farge (Source Index registeret)
    : "memory"
    );
}
