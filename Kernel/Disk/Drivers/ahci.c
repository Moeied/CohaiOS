/* =======================================================================
 * COHAI-OS AHCI (SATA) DISK DRIVER (DEL 1/2)
 * Fil: Kernel/Disk/Drivers/ahci.c
 * DESCRIPTION: PCI AHCI 1.x kontroller-oppsett, port-rebase og DMA-strukturer.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "driver_interface.h"
#include "disk_manager.h"
#include "memory_manager.h"

#define PCI_CONFIG_ADDR        0xCF8
#define PCI_CONFIG_DATA        0xCFC

#define SATA_SIG_ATA           0x00000101U
#define HBA_PORT_DET_PRESENT   3U
#define HBA_PORT_IPM_ACTIVE    1U

#define HBA_PxCMD_ST           0x0001U
#define HBA_PxCMD_FRE          0x0010U
#define HBA_PxCMD_FR           0x4000U
#define HBA_PxCMD_CR           0x8000U
#define HBA_PxIS_TFES          (1U << 30)

#define FIS_TYPE_REG_H2D       0x27U
#define ATA_CMD_READ_DMA_EXT   0x25U
#define ATA_CMD_WRITE_DMA_EXT  0x35U

/* Host-to-Device Register FIS (20 bytes = 5 DWORDs) */
typedef struct {
    uint8_t  fis_type;
    uint8_t  pmport : 4;
    uint8_t  rsv0   : 3;
    uint8_t  c      : 1;
    uint8_t  command;
    uint8_t  featurel;

    uint8_t  lba0;
    uint8_t  lba1;
    uint8_t  lba2;
    uint8_t  device;

    uint8_t  lba3;
    uint8_t  lba4;
    uint8_t  lba5;
    uint8_t  featureh;

    uint8_t  countl;
    uint8_t  counth;
    uint8_t  icc;
    uint8_t  control;

    uint8_t  rsv1[4 * 1];
} __attribute__((packed)) fis_reg_h2d_t;

/* HBA Port Registers (128 bytes = 0x80 per port) */
typedef volatile struct {
    uint32_t clb;
    uint32_t clbu;
    uint32_t fb;
    uint32_t fbu;
    uint32_t is;
    uint32_t ie;
    uint32_t cmd;
    uint32_t rsv0;
    uint32_t tfd;
    uint32_t sig;
    uint32_t ssts;
    uint32_t sctl;
    uint32_t serr;
    uint32_t sact;
    uint32_t ci;
    uint32_t sntf;
    uint32_t fbs;
    uint32_t rsv1[11 * 1];
    uint32_t vendor[4 * 1];
} __attribute__((packed)) hba_port_t;

/* HBA Generic Host Control + 32 Ports */
typedef volatile struct {
    uint32_t   cap;
    uint32_t   ghc;
    uint32_t   is;
    uint32_t   pi;
    uint32_t   vs;
    uint32_t   ccc_ctl;
    uint32_t   ccc_pts;
    uint32_t   em_loc;
    uint32_t   em_ctl;
    uint32_t   cap2;
    uint32_t   bohc;
    uint8_t    rsv[116 * 1];
    uint8_t    vendor[96 * 1];
    hba_port_t ports[32 * 1];
} __attribute__((packed)) hba_mem_t;

/* Command List Header (32 bytes per slot) */
typedef struct {
    uint8_t  cfl   : 5;
    uint8_t  a     : 1;
    uint8_t  w     : 1;
    uint8_t  p     : 1;
    uint8_t  r     : 1;
    uint8_t  b     : 1;
    uint8_t  c     : 1;
    uint8_t  rsv0  : 1;
    uint8_t  pmp   : 4;
    uint16_t prdtl;
    volatile uint32_t prdbc;
    uint32_t ctba;
    uint32_t ctbau;
    uint32_t rsv1[4 * 1];
} __attribute__((packed)) hba_cmd_header_t;

/* Physical Region Descriptor Table Entry (16 bytes) */
typedef struct {
    uint32_t dba;
    uint32_t dbau;
    uint32_t rsv0;
    uint32_t dbc : 22;
    uint32_t rsv1 : 9;
    uint32_t i : 1;
} __attribute__((packed)) hba_prdt_entry_t;

/* Command Table (128 bytes header + 16 bytes PRDT = 144 bytes) */
typedef struct {
    uint8_t          cfis[8 * 8];
    uint8_t          acmd[4 * 4];
    uint8_t          rsv[6 * 8];
    hba_prdt_entry_t prdt_entry;
} __attribute__((packed)) hba_cmd_tbl_t;

typedef struct {
    bool              initialized;
    uint8_t           active_port;
    volatile hba_mem_t *abar;
    hba_cmd_header_t *cmd_list;
    hba_cmd_tbl_t    *cmd_tables[32 * 1];
    uint8_t          *dma_sector_buf;
} ahci_controller_t;

static ahci_controller_t g_ahci = {0};


extern uint64_t* global_kernel_pml4;


static inline void ahci_outl(uint16_t port, uint32_t val) { asm volatile ("outl %0, %1" : : "a"(val), "Nd"(port)); }
static inline uint32_t ahci_inl(uint16_t port) { uint32_t r; asm volatile ("inl %1, %0" : "=a"(r) : "Nd"(port)); return r; }

static uint32_t ahci_pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) | (offset & 0xFCU);
    ahci_outl(PCI_CONFIG_ADDR, addr);
    return ahci_inl(PCI_CONFIG_DATA);
}

static void ahci_pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) | (offset & 0xFCU);
    ahci_outl(PCI_CONFIG_ADDR, addr);
    ahci_outl(PCI_CONFIG_DATA, val);
}

static void ahci_stop_cmd(volatile hba_port_t *port) {
    port->cmd &= ~HBA_PxCMD_ST;
    port->cmd &= ~HBA_PxCMD_FRE;

    uint32_t spin = 1000000U;
    while (spin--) {
        if ((port->cmd & HBA_PxCMD_FR) == 0 && (port->cmd & HBA_PxCMD_CR) == 0) {
            break;
        }
    }
}

static void ahci_start_cmd(volatile hba_port_t *port) {
    uint32_t spin = 1000000U;
    while ((port->cmd & HBA_PxCMD_CR) != 0 && spin--) {}
    port->cmd |= HBA_PxCMD_FRE;
    port->cmd |= HBA_PxCMD_ST;
}

static bool ahci_rebase_port(volatile hba_port_t *port) {
    ahci_stop_cmd(port);

    uint32_t clb_phys = pmm_alloc_page();
    uint32_t fb_phys  = pmm_alloc_page();
    uint32_t dma_phys = pmm_alloc_page();
    if (!clb_phys || !fb_phys || !dma_phys) return false;

    port->clb  = clb_phys;
    port->clbu = 0U;
    port->fb   = fb_phys;
    port->fbu  = 0U;

    g_ahci.cmd_list       = (hba_cmd_header_t *)(uintptr_t)clb_phys;
    g_ahci.dma_sector_buf = (uint8_t *)(uintptr_t)dma_phys;

    /* Alloker 2 fysiske sider (8 KB) til 32 Command Tables (256 bytes per slot) */
    uint32_t ct_page0 = pmm_alloc_page();
    uint32_t ct_page1 = pmm_alloc_page();
    if (!ct_page0 || !ct_page1) return false;

    for (int i = 0; i < 32; i++) {
        g_ahci.cmd_list[i].prdtl = 1U;
        uint32_t ct_addr = (i < 16) ? (ct_page0 + (uint32_t)(i * 256))
        : (ct_page1 + (uint32_t)((i - 16) * 256));
        g_ahci.cmd_list[i].ctba  = ct_addr;
        g_ahci.cmd_list[i].ctbau = 0U;
        g_ahci.cmd_tables[i]     = (hba_cmd_tbl_t *)(uintptr_t)ct_addr;
    }

    port->serr = 0xFFFFFFFFU;
    port->is   = 0xFFFFFFFFU;
    ahci_start_cmd(port);
    return true;
}

/* =======================================================================
 * COHAI-OS AHCI (SATA) DISK DRIVER (DEL 2/2)
 * Fil: Kernel/Disk/Drivers/ahci.c
 * DESCRIPTION: SATA H2D FIS kommandoutførelse (Read/Write DMA EXT) og
 *              registrering av aktive SATA-enheter hos disk_manager.
 * ======================================================================= */

static int ahci_rw_sector(uint8_t drive_id, uint32_t lba, void *buffer, bool is_write) {
    (void)drive_id;
    if (!g_ahci.initialized || !buffer) return -1;

    uint8_t port_num = g_ahci.active_port;
    volatile hba_port_t *port = &g_ahci.abar->ports[port_num];

    port->is = 0xFFFFFFFFU;
    uint32_t slots = port->sact | port->ci;
    int slot = -1;
    for (int i = 0; i < 32; i++) {
        if ((slots & (1U << i)) == 0) {
            slot = i;
            break;
        }
    }
    if (slot == -1) return -2;

    hba_cmd_header_t *cmd_hdr = &g_ahci.cmd_list[slot];
    cmd_hdr->cfl   = sizeof(fis_reg_h2d_t) / 4U;
    cmd_hdr->a     = 0;
    cmd_hdr->w     = is_write ? 1U : 0U;
    cmd_hdr->p     = 0;
    cmd_hdr->prdtl = 1U;
    cmd_hdr->prdbc = 0U;

    hba_cmd_tbl_t *cmd_tbl = g_ahci.cmd_tables[slot];
    uint8_t *z = (uint8_t *)cmd_tbl;
    for (uint32_t i = 0; i < sizeof(hba_cmd_tbl_t); i++) *(z + i) = 0;

    if (is_write) {
        const uint8_t *src = (const uint8_t *)buffer;
        for (uint32_t i = 0; i < 512U; i++) *(g_ahci.dma_sector_buf + i) = *(src + i);
    }

    cmd_tbl->prdt_entry.dba  = (uint32_t)(uintptr_t)g_ahci.dma_sector_buf;
    cmd_tbl->prdt_entry.dbau = 0U;
    cmd_tbl->prdt_entry.dbc  = 511U;
    cmd_tbl->prdt_entry.i    = 1U;

    fis_reg_h2d_t *fis = (fis_reg_h2d_t *)(cmd_tbl->cfis);
    fis->fis_type = FIS_TYPE_REG_H2D;
    fis->c        = 1U;
    fis->command  = is_write ? ATA_CMD_WRITE_DMA_EXT : ATA_CMD_READ_DMA_EXT;
    fis->device   = 1U << 6;

    fis->lba0 = (uint8_t)(lba & 0xFFU);
    fis->lba1 = (uint8_t)((lba >> 8) & 0xFFU);
    fis->lba2 = (uint8_t)((lba >> 16) & 0xFFU);
    fis->lba3 = (uint8_t)((lba >> 24) & 0xFFU);
    fis->lba4 = 0U;
    fis->lba5 = 0U;

    fis->countl = 1U;
    fis->counth = 0U;

    uint32_t spin = 0;
    while ((port->tfd & (0x80U | 0x08U)) != 0 && spin < 1000000U) {
        spin++;
    }
    if (spin >= 1000000U) return -3;

    port->ci = (1U << slot);

    while (1) {
        if ((port->ci & (1U << slot)) == 0) break;
        if (port->is & HBA_PxIS_TFES) return -4;
    }

    if (port->is & HBA_PxIS_TFES) return -5;

    if (!is_write) {
        uint8_t *dst = (uint8_t *)buffer;
        for (uint32_t i = 0; i < 512U; i++) *(dst + i) = *(g_ahci.dma_sector_buf + i);
    }

    return 0;
}

static int ahci_read_sector(uint8_t drive_id, uint32_t lba, uint8_t *buffer) {
    return ahci_rw_sector(drive_id, lba, buffer, false);
}

static int ahci_write_sector(uint8_t drive_id, uint32_t lba, const uint8_t *buffer) {
    return ahci_rw_sector(drive_id, lba, (void *)buffer, true);
}

static block_device_t ahci_block_device = {
    .driver_name   = "AHCI SATA Controller Driver",
    .read_sector   = ahci_read_sector,
    .write_sector  = ahci_write_sector,
    .total_sectors = 0
};

int ahci_init_pci(uint8_t bus, uint8_t slot, uint8_t func) {
    if (g_ahci.initialized) return 0;

    uint32_t cmd_reg = ahci_pci_read32(bus, slot, func, 0x04);
    cmd_reg |= (1U << 1) | (1U << 2);
    ahci_pci_write32(bus, slot, func, 0x04, cmd_reg);

    uint32_t bar5 = ahci_pci_read32(bus, slot, func, 0x24) & 0xFFFFFFF0U;
    if (bar5 == 0) return 0;

    asm_vmm_map_page_til_kart(bar5, bar5 | KERNEL_PAGE_FLAGS, (uint64_t)(uintptr_t)global_kernel_pml4);
    asm_vmm_map_page_til_kart(bar5 + 4096U, (bar5 + 4096U) | KERNEL_PAGE_FLAGS, (uint64_t)(uintptr_t)global_kernel_pml4);

    g_ahci.abar = (volatile hba_mem_t *)(uintptr_t)bar5;
    g_ahci.abar->ghc |= (1U << 31);

    uint32_t pi = g_ahci.abar->pi;
    for (uint8_t p = 0; p < 32; p++) {
        if ((pi & (1U << p)) == 0) continue;

        volatile hba_port_t *port = &g_ahci.abar->ports[p];
        uint32_t ssts = port->ssts;
        uint8_t  det  = (uint8_t)(ssts & 0x0FU);
        uint8_t  ipm  = (uint8_t)((ssts >> 8) & 0x0FU);

        if (det == HBA_PORT_DET_PRESENT && ipm == HBA_PORT_IPM_ACTIVE) {
            if (port->sig == SATA_SIG_ATA) {
                if (ahci_rebase_port(port)) {
                    g_ahci.active_port = p;
                    g_ahci.initialized = true;
                    disk_manager_register_device(&ahci_block_device);
                    return 1;
                }
            }
        }
    }

    return 0;
}
