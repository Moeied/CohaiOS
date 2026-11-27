#ifndef PAGING_H
#define PAGING_H

#include <stdint.h>


// 👑 Garanter at dette er en array-deklarasjon på tvers av hele systemet:
extern volatile uint32_t *kernel_page_directory;

// 👑 DE NYE REELLE ASSEMBLY-FUNKSJONENE FRA VMM_CORE.ASM:
extern uint32_t asm_vmm_create_user_directory(uint32_t user_program_physical_frame);
extern void     asm_vmm_restore_kernel_directory(void);
extern void     init_paging(void *vbe);

#endif
