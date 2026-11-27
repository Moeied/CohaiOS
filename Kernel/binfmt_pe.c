/* =======================================================================
 * FILE: Kernel/binfmt_pe.c
 * DESCRIPTION: Ren 64-bit PE32+ (Windows x64 .exe) Parser, Base-Relokerer
 *              og Import Address Table (IAT) Løser for CohaiOS.
 * ======================================================================= */
#include "binfmt_pe.h"
#include "memory_manager.h"
#include <stddef.h>

#define IMAGE_DOS_SIGNATURE             0x5A4DU     /* "MZ" */
#define IMAGE_NT_SIGNATURE              0x00004550U /* "PE\0\0" */
#define IMAGE_FILE_MACHINE_AMD64        0x8664U
#define IMAGE_NT_OPTIONAL_HDR64_MAGIC   0x020BU

#define IMAGE_DIRECTORY_ENTRY_IMPORT    1U
#define IMAGE_DIRECTORY_ENTRY_BASERELOC 5U

#define IMAGE_REL_BASED_ABSOLUTE        0U
#define IMAGE_REL_BASED_HIGHLOW         3U
#define IMAGE_REL_BASED_DIR64           10U

#define IMAGE_ORDINAL_FLAG64            0x8000000000000000ULL

typedef struct {
    uint16_t e_magic;
    uint16_t e_cblp;
    uint16_t e_cp;
    uint16_t e_crlc;
    uint16_t e_cparhdr;
    uint16_t e_minalloc;
    uint16_t e_maxalloc;
    uint16_t e_ss;
    uint16_t e_sp;
    uint16_t e_csum;
    uint16_t e_ip;
    uint16_t e_cs;
    uint16_t e_lfarlc;
    uint16_t e_ovno;
    uint16_t e_res[4];
    uint16_t e_oemid;
    uint16_t e_oeminfo;
    uint16_t e_res2[10];
    uint32_t e_lfanew;
} __attribute__((packed)) IMAGE_DOS_HEADER;

typedef struct {
    uint16_t Machine;
    uint16_t NumberOfSections;
    uint32_t TimeDateStamp;
    uint32_t PointerToSymbolTable;
    uint32_t NumberOfSymbols;
    uint16_t SizeOfOptionalHeader;
    uint16_t Characteristics;
} __attribute__((packed)) IMAGE_FILE_HEADER;

typedef struct {
    uint32_t VirtualAddress;
    uint32_t Size;
} __attribute__((packed)) IMAGE_DATA_DIRECTORY;

typedef struct {
    uint16_t Magic;
    uint8_t  MajorLinkerVersion;
    uint8_t  MinorLinkerVersion;
    uint32_t SizeOfCode;
    uint32_t SizeOfInitializedData;
    uint32_t SizeOfUninitializedData;
    uint32_t AddressOfEntryPoint;
    uint32_t BaseOfCode;
    uint64_t ImageBase;
    uint32_t SectionAlignment;
    uint32_t FileAlignment;
    uint16_t MajorOperatingSystemVersion;
    uint16_t MinorOperatingSystemVersion;
    uint16_t MajorImageVersion;
    uint16_t MinorImageVersion;
    uint16_t MajorSubsystemVersion;
    uint16_t MinorSubsystemVersion;
    uint32_t Win32VersionValue;
    uint32_t SizeOfImage;
    uint32_t SizeOfHeaders;
    uint32_t CheckSum;
    uint16_t Subsystem;
    uint16_t DllCharacteristics;
    uint64_t SizeOfStackReserve;
    uint64_t SizeOfStackCommit;
    uint64_t SizeOfHeapReserve;
    uint64_t SizeOfHeapCommit;
    uint32_t LoaderFlags;
    uint32_t NumberOfRvaAndSizes;
    IMAGE_DATA_DIRECTORY DataDirectory[16];
} __attribute__((packed)) IMAGE_OPTIONAL_HEADER64;

typedef struct {
    uint32_t Signature;
    IMAGE_FILE_HEADER FileHeader;
    IMAGE_OPTIONAL_HEADER64 OptionalHeader;
} __attribute__((packed)) IMAGE_NT_HEADERS64;

typedef struct {
    uint8_t  Name[8];
    uint32_t VirtualSize;
    uint32_t VirtualAddress;
    uint32_t SizeOfRawData;
    uint32_t PointerToRawData;
    uint32_t PointerToRelocations;
    uint32_t PointerToLinenumbers;
    uint16_t NumberOfRelocations;
    uint16_t NumberOfLinenumbers;
    uint32_t Characteristics;
} __attribute__((packed)) IMAGE_SECTION_HEADER;

typedef struct {
    uint32_t VirtualAddress;
    uint32_t SizeOfBlock;
} __attribute__((packed)) IMAGE_BASE_RELOCATION;

typedef struct {
    uint32_t OriginalFirstThunk;
    uint32_t TimeDateStamp;
    uint32_t ForwarderChain;
    uint32_t Name;
    uint32_t FirstThunk;
} __attribute__((packed)) IMAGE_IMPORT_DESCRIPTOR;

extern uint64_t vmm_virtuell_til_fysisk(uint64_t cr3, uint64_t virt_addr);
extern uint64_t win64_resolve_import(const char *dll_name, const char *func_name);

static uint64_t pe_rva_til_filoffset(const binfmt_parsed_image_t *img, uint64_t rva) {
    if (!img) return 0ULL;
    for (uint32_t i = 0; i < img->segment_count; i++) {
        uint64_t seg_start = img->segments[i].relative_vaddr;
        uint64_t seg_end   = seg_start + img->segments[i].file_size;
        if (rva >= seg_start && rva < seg_end) {
            return img->segments[i].file_offset + (rva - seg_start);
        }
    }
    return 0ULL;
}

static bool pe_les_u32_i_prosess(uint64_t cr3, uint64_t vaddr, bool bruk_fys, uint32_t *out_val) {
    if (!out_val) return false;
    uint8_t *dst = (uint8_t *)out_val;
    for (uint64_t b = 0; b < 4ULL; b++) {
        uint64_t addr = bruk_fys ? vmm_virtuell_til_fysisk(cr3, vaddr + b) : (vaddr + b);
        if (addr == 0ULL) return false;
        dst[b] = *(const uint8_t *)(uintptr_t)addr;
    }
    return true;
}

static bool pe_skriv_u32_i_prosess(uint64_t cr3, uint64_t vaddr, bool bruk_fys, uint32_t val) {
    const uint8_t *src = (const uint8_t *)&val;
    for (uint64_t b = 0; b < 4ULL; b++) {
        uint64_t addr = bruk_fys ? vmm_virtuell_til_fysisk(cr3, vaddr + b) : (vaddr + b);
        if (addr == 0ULL) return false;
        *(uint8_t *)(uintptr_t)addr = src[b];
    }
    return true;
}

static bool pe_les_u64_i_prosess(uint64_t cr3, uint64_t vaddr, bool bruk_fys, uint64_t *out_val) {
    if (!out_val) return false;
    uint8_t *dst = (uint8_t *)out_val;
    for (uint64_t b = 0; b < 8ULL; b++) {
        uint64_t addr = bruk_fys ? vmm_virtuell_til_fysisk(cr3, vaddr + b) : (vaddr + b);
        if (addr == 0ULL) return false;
        dst[b] = *(const uint8_t *)(uintptr_t)addr;
    }
    return true;
}

static bool pe_skriv_u64_i_prosess(uint64_t cr3, uint64_t vaddr, bool bruk_fys, uint64_t val) {
    const uint8_t *src = (const uint8_t *)&val;
    for (uint64_t b = 0; b < 8ULL; b++) {
        uint64_t addr = bruk_fys ? vmm_virtuell_til_fysisk(cr3, vaddr + b) : (vaddr + b);
        if (addr == 0ULL) return false;
        *(uint8_t *)(uintptr_t)addr = src[b];
    }
    return true;
}

bool pe_gjenkjenn(const uint8_t *buffer, uint64_t buffer_bytes) {
    if (!buffer || buffer_bytes < sizeof(IMAGE_DOS_HEADER)) return false;

    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)buffer;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;

    if ((uint64_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > buffer_bytes) return false;

    const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(buffer + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return false;
    if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;

    return true;
}

bool pe_analyser_buffer(const uint8_t *pe_raw_buffer,
                        uint64_t buffer_pages,
                        binfmt_parsed_image_t *out_image) {
    if (!out_image) return false;
    out_image->is_valid = false;

    uint64_t buffer_bytes = buffer_pages * PAGE_SIZE;
    if (!pe_gjenkjenn(pe_raw_buffer, buffer_bytes)) return false;

    const IMAGE_DOS_HEADER   *dos = (const IMAGE_DOS_HEADER *)pe_raw_buffer;
    const IMAGE_NT_HEADERS64 *nt  = (const IMAGE_NT_HEADERS64 *)(pe_raw_buffer + dos->e_lfanew);

    uint16_t num_sections = nt->FileHeader.NumberOfSections;
    if (num_sections == 0U || num_sections > MAX_BINFMT_SEGMENTS) return false;

    uint64_t sec_table_offset = (uint64_t)dos->e_lfanew +
                                sizeof(uint32_t) +
                                sizeof(IMAGE_FILE_HEADER) +
                                (uint64_t)nt->FileHeader.SizeOfOptionalHeader;

    if (sec_table_offset + ((uint64_t)num_sections * sizeof(IMAGE_SECTION_HEADER)) > buffer_bytes) {
        return false;
    }

    const IMAGE_SECTION_HEADER *sections = (const IMAGE_SECTION_HEADER *)(pe_raw_buffer + sec_table_offset);

    uint64_t max_rva = (uint64_t)nt->OptionalHeader.SizeOfImage;
    for (uint16_t i = 0; i < num_sections; i++) {
        uint64_t vsize = sections[i].VirtualSize ? sections[i].VirtualSize : sections[i].SizeOfRawData;
        uint64_t end_rva = (uint64_t)sections[i].VirtualAddress + vsize;
        if (end_rva > max_rva) max_rva = end_rva;
    }

    if (max_rva == 0ULL || (uint64_t)nt->OptionalHeader.AddressOfEntryPoint >= max_rva) {
        return false;
    }

    out_image->format            = BINFMT_PE32PLUS;
    out_image->abi               = BINFMT_ABI_WIN64;
    out_image->subsystem         = nt->OptionalHeader.Subsystem;
    out_image->raw_buffer        = (uint8_t *)pe_raw_buffer;
    out_image->raw_buffer_pages  = buffer_pages;
    out_image->link_base         = nt->OptionalHeader.ImageBase;
    out_image->entry_offset      = (uint64_t)nt->OptionalHeader.AddressOfEntryPoint;
    out_image->total_mem_size    = max_rva;
    out_image->segment_count     = 0U;
    out_image->rel_section_count = 0U;
    out_image->dynsym_offset     = 0ULL;
    out_image->dynsym_size       = 0ULL;
    out_image->pe_reloc_rva      = 0U;
    out_image->pe_reloc_size     = 0U;
    out_image->pe_import_rva     = 0U;
    out_image->pe_import_size    = 0U;

    for (uint16_t i = 0; i < num_sections; i++) {
        uint64_t raw_size = (uint64_t)sections[i].SizeOfRawData;
        uint64_t raw_ptr  = (uint64_t)sections[i].PointerToRawData;
        uint64_t virt_sz  = sections[i].VirtualSize ? (uint64_t)sections[i].VirtualSize : raw_size;

        if (raw_size > 0ULL && (raw_ptr + raw_size) > buffer_bytes) {
            return false;
        }

        uint64_t mem_sz = (virt_sz > raw_size) ? virt_sz : raw_size;
        if (mem_sz == 0ULL) continue;

        uint32_t idx = out_image->segment_count++;
        out_image->segments[idx].file_offset     = raw_ptr;
        out_image->segments[idx].relative_vaddr  = (uint64_t)sections[i].VirtualAddress;
        out_image->segments[idx].file_size       = raw_size;
        out_image->segments[idx].mem_size        = mem_sz;
        out_image->segments[idx].characteristics = sections[i].Characteristics;
    }

    if (nt->OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_IMPORT) {
out_image->pe_import_rva  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
out_image->pe_import_size = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
}
if (nt->OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_BASERELOC) {
out_image->pe_reloc_rva  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress;
out_image->pe_reloc_size = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].Size;
}
out_image->is_valid = true;
return true;
}
static bool pe_utfor_base_relokering(const binfmt_parsed_image_t *image,
uint64_t app_cr3,
uint64_t actual_base,
bool bruk_fys) {
if (image->pe_reloc_rva == 0U || image->pe_reloc_size == 0U) {
return true; /* Ingen relokeringer kreves */
}
int64_t delta = (int64_t)actual_base - (int64_t)image->link_base;
if (delta == 0) return true;
uint64_t buffer_bytes = image->raw_buffer_pages * PAGE_SIZE;
uint64_t reloc_off = pe_rva_til_filoffset(image, (uint64_t)image->pe_reloc_rva);
if (reloc_off == 0ULL || (reloc_off + (uint64_t)image->pe_reloc_size) > buffer_bytes) {
return false;
}
uint64_t cursor = reloc_off;
uint64_t end    = reloc_off + (uint64_t)image->pe_reloc_size;
while ((cursor + sizeof(IMAGE_BASE_RELOCATION)) <= end) {
const IMAGE_BASE_RELOCATION *blk = (const IMAGE_BASE_RELOCATION *)(image->raw_buffer + cursor);
if (blk->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION) || (cursor + blk->SizeOfBlock) > end) {
break;
}
uint32_t entry_count = (blk->SizeOfBlock - (uint32_t)sizeof(IMAGE_BASE_RELOCATION)) / 2U;
const uint16_t *entries = (const uint16_t *)(image->raw_buffer + cursor + sizeof(IMAGE_BASE_RELOCATION));
for (uint32_t i = 0; i < entry_count; i++) {
uint16_t type   = (entries[i] >> 12) & 0xFU;
uint16_t offset = entries[i] & 0x0FFFU;
uint64_t target_vaddr = actual_base + (uint64_t)blk->VirtualAddress + (uint64_t)offset;
if (type == IMAGE_REL_BASED_ABSOLUTE) {
continue;
} else if (type == IMAGE_REL_BASED_DIR64) {
uint64_t val = 0ULL;
if (!pe_les_u64_i_prosess(app_cr3, target_vaddr, bruk_fys, &val)) return false;
val = (uint64_t)((int64_t)val + delta);
if (!pe_skriv_u64_i_prosess(app_cr3, target_vaddr, bruk_fys, val)) return false;
} else if (type == IMAGE_REL_BASED_HIGHLOW) {
uint32_t val32 = 0U;
if (!pe_les_u32_i_prosess(app_cr3, target_vaddr, bruk_fys, &val32)) return false;
val32 = (uint32_t)((int32_t)val32 + (int32_t)delta);
if (!pe_skriv_u32_i_prosess(app_cr3, target_vaddr, bruk_fys, val32)) return false;
}
}
cursor += blk->SizeOfBlock;
}
return true;
}
static bool pe_koble_import_tabell(const binfmt_parsed_image_t *image,
uint64_t app_cr3,
uint64_t actual_base,
bool bruk_fys) {
if (image->pe_import_rva == 0U || image->pe_import_size == 0U) {
return true; /* Frittstående PE uten DLL-imports */
}
uint64_t buffer_bytes = image->raw_buffer_pages * PAGE_SIZE;
uint64_t imp_off = pe_rva_til_filoffset(image, (uint64_t)image->pe_import_rva);
if (imp_off == 0ULL || (imp_off + sizeof(IMAGE_IMPORT_DESCRIPTOR)) > buffer_bytes) {
return false;
}
const IMAGE_IMPORT_DESCRIPTOR *desc = (const IMAGE_IMPORT_DESCRIPTOR *)(image->raw_buffer + imp_off);
while (desc->Name != 0U && desc->FirstThunk != 0U) {
uint64_t dll_name_off = pe_rva_til_filoffset(image, (uint64_t)desc->Name);
if (dll_name_off == 0ULL || dll_name_off >= buffer_bytes) return false;
const char *dll_name = (const char *)(image->raw_buffer + dll_name_off);
uint32_t lookup_rva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
uint64_t ilt_off = pe_rva_til_filoffset(image, (uint64_t)lookup_rva);
if (ilt_off == 0ULL || ilt_off >= buffer_bytes) return false;
const uint64_t *ilt = (const uint64_t *)(image->raw_buffer + ilt_off);
uint64_t iat_vaddr  = actual_base + (uint64_t)desc->FirstThunk;
for (uint32_t idx = 0; ilt[idx] != 0ULL; idx++) {
uint64_t thunk = ilt[idx];
uint64_t resolved_fn = 0ULL;
if ((thunk & IMAGE_ORDINAL_FLAG64) == 0ULL) {
uint64_t hint_name_off = pe_rva_til_filoffset(image, thunk & 0x7FFFFFFFULL);
if (hint_name_off == 0ULL || (hint_name_off + 2ULL) >= buffer_bytes) return false;
const char *func_name = (const char *)(image->raw_buffer + hint_name_off + 2ULL);
resolved_fn = win64_resolve_import(dll_name, func_name);
}
if (resolved_fn == 0ULL) {
return false;
}
if (!pe_skriv_u64_i_prosess(app_cr3, iat_vaddr + ((uint64_t)idx * 8ULL), bruk_fys, resolved_fn)) {
return false;
}
}
desc++;
}
return true;
}
bool pe_reloker_og_koble_imports(const binfmt_parsed_image_t *image,
uint64_t app_cr3,
uint64_t actual_base,
bool bruk_fys) {
if (!image || !image->is_valid || image->format != BINFMT_PE32PLUS) return false;
if (!pe_utfor_base_relokering(image, app_cr3, actual_base, bruk_fys)) return false;
if (!pe_koble_import_tabell(image, app_cr3, actual_base, bruk_fys)) return false;
return true;
}
