/* =======================================================================
 * COHAI-OS PCI STORAGE CONTROLLER SCANNER
 * Fil: Kernel/Disk/Drivers/pci_storage.c
 * DESCRIPTION: Skanner PCI-bussen etter AHCI (SATA) og NVMe (PCIe)
 *              lagringskontrollere og registrerer dem hos disk_manager.
 * ======================================================================= */
#include <stdint.h>
#include "disk_manager.h"

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

extern int ahci_init_pci(uint8_t bus, uint8_t slot, uint8_t func);
extern int nvme_init_pci(uint8_t bus, uint8_t slot, uint8_t func);

static inline void pci_st_outl(uint16_t port, uint32_t val) { asm volatile ("outl %0, %1" : : "a"(val), "Nd"(port)); }
static inline uint32_t pci_st_inl(uint16_t port) { uint32_t r; asm volatile ("inl %1, %0" : "=a"(r) : "Nd"(port)); return r; }

static uint32_t pci_st_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) | (offset & 0xFCU);
    pci_st_outl(PCI_CONFIG_ADDR, addr);
    return pci_st_inl(PCI_CONFIG_DATA);
}

int init_pci_storage_drivers(void) {
    int controllers_found = 0;

    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t id0 = pci_st_read32((uint8_t)bus, slot, 0, 0x00);
            if ((id0 & 0xFFFFU) == 0xFFFFU) continue;

            uint32_t hdr = pci_st_read32((uint8_t)bus, slot, 0, 0x0C);
            uint8_t max_func = ((hdr >> 16) & 0x80U) ? 8U : 1U;

            for (uint8_t func = 0; func < max_func; func++) {
                uint32_t id = pci_st_read32((uint8_t)bus, slot, func, 0x00);
                if ((id & 0xFFFFU) == 0xFFFFU) continue;

                uint32_t class_reg  = pci_st_read32((uint8_t)bus, slot, func, 0x08);
                uint8_t  class_code = (uint8_t)((class_reg >> 24) & 0xFFU);
                uint8_t  subclass   = (uint8_t)((class_reg >> 16) & 0xFFU);
                uint8_t  prog_if    = (uint8_t)((class_reg >> 8) & 0xFFU);

                if (class_code == 0x01U) {
                    if (subclass == 0x06U && prog_if == 0x01U) {
                        controllers_found += ahci_init_pci((uint8_t)bus, slot, func);
                    } else if (subclass == 0x08U && prog_if == 0x02U) {
                        controllers_found += nvme_init_pci((uint8_t)bus, slot, func);
                    }
                }
            }
        }
    }

    return controllers_found;
}
