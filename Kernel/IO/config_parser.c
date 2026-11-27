/* =======================================================================
 * Kernel/IO/config_parser.c - Generell streng-skanner for *.cfg filer
 * ======================================================================= */
#include "config_parser.h"
#include "memory_manager.h"
#include <stddef.h>

/* Hjelpefunksjon for å sjekke om et tegn er tomrom */
static inline bool is_space(char c) {
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n');
}

/* Hjelpefunksjon for å sammenligne strenger med begrenset lengde */
static bool str_match_nocase(const char* s1, const char* s2, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        char c1 = s1[i];
        char c2 = s2[i];
        if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
        if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
        if (c1 != c2) return false;
        if (s1[i] == '\0' || s2[i] == '\0') return (s1[i] == s2[i]);
    }
    return true;
}

bool config_get_string(const uint8_t* file_buffer, uint32_t buffer_size,
                       const char* key, char* out_value, uint32_t max_len) {
    if (!file_buffer || !key || !out_value || max_len == 0) return false;

    uint32_t cursor = 0;
    while (cursor < buffer_size) {
        /* 1. Hopp over ledende tomrom og linjeskift */
        while (cursor < buffer_size && is_space((char)file_buffer[cursor])) {
            cursor++;
        }
        if (cursor >= buffer_size) break;

        /* 2. Hopp over kommentarer */
        if (file_buffer[cursor] == '#') {
            while (cursor < buffer_size && file_buffer[cursor] != '\n') {
                cursor++;
            }
            continue;
        }

        /* 3. Finn slutten av gjeldende linje */
        uint32_t line_start = cursor;
        uint32_t line_end = line_start;
        while (line_end < buffer_size && file_buffer[line_end] != '\n') {
            line_end++;
        }
        cursor = line_end + 1; /* Rigg markøren til neste linje */

        /* Fjern eventuell trailing \r */
        if (line_end > line_start && file_buffer[line_end - 1] == '\r') {
            line_end--;
        }

        /* 4. Finn likhetstegnet (=) på linjen */
        uint32_t eq_index = 0xFFFFFFFF;
        for (uint32_t i = line_start; i < line_end; i++) {
            if (file_buffer[i] == '=') {
                eq_index = i;
                break;
            }
        }
        if (eq_index == 0xFFFFFFFF) continue; /* Ingen '=' funnet på denne linjen */

            /* 5. Isoler og trim nøkkelen */
            uint32_t k_start = line_start;
        uint32_t k_end = eq_index;
        while (k_start < k_end && is_space((char)file_buffer[k_start])) k_start++;
        while (k_end > k_start && is_space((char)file_buffer[k_end - 1])) k_end--;

        uint32_t key_len = k_end - k_start;

        /* Sjekk om nøkkelen matcher den vi leter etter */
        uint32_t target_key_len = 0;
        while (key[target_key_len] != '\0') target_key_len++;

        if (key_len == target_key_len && str_match_nocase((const char*)&file_buffer[k_start], key, key_len)) {
            /* 6. Isoler og trim verdien */
            uint32_t v_start = eq_index + 1;
            uint32_t v_end = line_end;
            while (v_start < v_end && is_space((char)file_buffer[v_start])) v_start++;
            while (v_end > v_start && is_space((char)file_buffer[v_end - 1])) v_end--;

            /* Fjern eventuelle anførselstegn rundt verdien */
            if (v_end - v_start >= 2 && ((file_buffer[v_start] == '"' && file_buffer[v_end - 1] == '"') ||
                (file_buffer[v_start] == '\'' && file_buffer[v_end - 1] == '\''))) {
                v_start++;
            v_end--;
                }

                uint32_t val_len = v_end - v_start;
                if (val_len >= max_len) val_len = max_len - 1;

                /* Kopier til ut-bufferen */
                for (uint32_t j = 0; j < val_len; j++) {
                    out_value[j] = (char)file_buffer[v_start + j];
                }
                out_value[val_len] = '\0';
                return true;
        }
    }
    return false;
                       }

                       bool config_get_int(const uint8_t* file_buffer, uint32_t buffer_size, const char* key, uint32_t* out_int) {
                           char val_str[64];
                           if (!config_get_string(file_buffer, buffer_size, key, val_str, 64)) return false;

                           uint32_t res = 0;
                           uint32_t idx = 0;
                           bool is_hex = false;

                           /* Sjekk om tallet er hexadesimalt (starter med 0x) */
                           if (val_str[0] == '0' && (val_str[1] == 'x' || val_str[1] == 'X')) {
                               is_hex = true;
                               idx = 2;
                           }

                           while (val_str[idx] != '\0') {
                               char c = val_str[idx];
                               uint32_t val = 0;

                               if (is_hex) {
                                   if (c >= '0' && c <= '9') val = c - '0';
                                   else if (c >= 'a' && c <= 'f') val = 10 + (c - 'a');
                                   else if (c >= 'A' && c <= 'F') val = 10 + (c - 'A');
                                   else break;
                                   res = (res << 4) | val;
                               } else {
                                   if (c >= '0' && c <= '9') val = c - '0';
                                   else break;
                                   res = (res * 10) + val;
                               }
                               idx++;
                           }

                           if (out_int) {
                               *out_int = res;
                               return true;
                           }
                           return false;
                       }

                       char* config_get_string_alloc(const uint8_t* file_buffer, uint32_t buffer_size, const char* key) {
                           if (!file_buffer || !key) return NULL;

                           uint32_t cursor = 0;
                           while (cursor < buffer_size) {
                               while (cursor < buffer_size && is_space((char)file_buffer[cursor])) cursor++;
                               if (cursor >= buffer_size) break;

                               if (file_buffer[cursor] == '#') {
                                   while (cursor < buffer_size && file_buffer[cursor] != '\n') cursor++;
                                   continue;
                               }

                               uint32_t line_start = cursor;
                               uint32_t line_end = line_start;
                               while (line_end < buffer_size && file_buffer[line_end] != '\n') line_end++;
                               cursor = line_end + 1;

                               if (line_end > line_start && file_buffer[line_end - 1] == '\r') line_end--;

                               uint32_t eq_index = 0xFFFFFFFF;
                               for (uint32_t i = line_start; i < line_end; i++) {
                                   if (file_buffer[i] == '=') { eq_index = i; break; }
                               }
                               if (eq_index == 0xFFFFFFFF) continue;

                               uint32_t k_start = line_start;
                               uint32_t k_end = eq_index;
                               while (k_start < k_end && is_space((char)file_buffer[k_start])) k_start++;
                               while (k_end > k_start && is_space((char)file_buffer[k_end - 1])) k_end--;

                               uint32_t key_len = k_end - k_start;
                               uint32_t target_key_len = 0;
                               while (key[target_key_len] != '\0') target_key_len++;

                               if (key_len == target_key_len && str_match_nocase((const char*)&file_buffer[k_start], key, key_len)) {
                                   uint32_t v_start = eq_index + 1;
                                   uint32_t v_end = line_end;
                                   while (v_start < v_end && is_space((char)file_buffer[v_start])) v_start++;
                                   while (v_end > v_start && is_space((char)file_buffer[v_end - 1])) v_end--;

                                   /* Fjern eventuelle anførselstegn rundt verdien */
                                   if (v_end - v_start >= 2 && ((file_buffer[v_start] == '"' && file_buffer[v_end - 1] == '"') ||
                                       (file_buffer[v_start] == '\'' && file_buffer[v_end - 1] == '\''))) {
                                       v_start++;
                                   v_end--;
                                       }

                                       uint32_t val_len = v_end - v_start;
                                       char* dyn_str = (char*)memory_manager_allocate(val_len + 1);
                                       if (!dyn_str) return NULL;

                                       for (uint32_t j = 0; j < val_len; j++) {
                                           dyn_str[j] = (char)file_buffer[v_start + j];
                                       }
                                       dyn_str[val_len] = '\0';
                                       return dyn_str;
                               }
                           }
                           return NULL;
                       }
