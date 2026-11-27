/* =======================================================================
 * COHAI-OS NVME (PCIe) DISK DRIVER (DEL 1/2)
 * Fil: Kernel/Disk/Drivers/nvme.c
 * DESCRIPTION: PCIe NVMe 1.x kontrollerdriver med Admin- og I/O-køer
 *              (ASQ/ACQ & IOSQ/IOCQ) og synkron LBA-lesing/skriving.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "driver_interface.h"
#include "disk_manager.h"
#include "memory_manager.h"

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

/* NVMe Controller MMIO Register Offsets */
#define NVME_REG_CAP    0x0000U /* Controller Capabilities (64-bit) */
#define NVME_REG_VS     0x0008U /* Version */
#define NVME_REG_CC     0x0014U /* Controller Configuration */
#define NVME_REG_CSTS   0x001CU /* Controller Status */
#define NVME_REG_AQA    0x0024U /* Admin Queue Attributes */
#define NVME_REG_ASQ    0x0028U /* Admin Submission Queue Base (64-bit) */
#define NVME_REG_ACQ    0x0030U /* Admin Completion Queue Base (64-bit) */
#define NVME_REG_DBS    0x1000U /* Doorbell Base */

/* NVMe Admin Opcodes */
#define NVME_ADMIN_CREATE_IOSQ 0x01U
#define NVME_ADMIN_CREATE_IOCQ 0x05U
#define NVME_ADMIN_IDENTIFY    0x06U

/* NVMe NVM I/O Opcodes */
#define NVME_CMD_WRITE         0x01U
#define NVME_CMD_READ          0x02U

#define NVME_QUEUE_DEPTH       16U

/* 64-byte NVMe Submission Queue Entry (SQE) */
typedef struct {
    uint8_t  opcode;
    uint8_t  flags;
    uint16_t command_id;
    uint32_t nsid;
    uint64_t rsvd2;
    uint64_t mptr;
    uint64_t prp1;
    uint64_t prp2;
    uint32_t cdw10;
    uint32_t cdw11;
    uint32_t cdw12;
    uint32_t cdw13;
    uint32_t cdw14;
    uint32_t cdw15;
} __attribute__((packed)) nvme_sqe_t;

/* 16-byte NVMe Completion Queue Entry (CQE) */
typedef struct {
    uint32_t result;
    uint32_t rsvd;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t command_id;
    uint16_t status; /* Bit 0 = Phase Tag, Bits 1..15 = Status Code */
} __attribute__((packed)) nvme_cqe_t;

typedef struct {
    bool               initialized;
    volatile uint8_t  *mmio_base;
    uint32_t           doorbell_stride; /* Bytes mellom hvert doorbell-register */

    nvme_sqe_t        *asq;
    nvme_cqe_t        *acq;
    uint16_t           asq_tail;
    uint16_t           acq_head;
    uint8_t            acq_phase;

    nvme_sqe_t        *iosq;
    nvme_cqe_t        *iocq;
    uint16_t           iosq_tail;
    uint16_t           iocq_head;
    uint8_t            iocq_phase;

    uint8_t           *dma_sector_buf;
    uint16_t           next_cid;
} nvme_controller_t;

static nvme_controller_t g_nvme = {0};


extern uint64_t* global_kernel_pml4;


static inline void nvme_outl(uint16_t port, uint32_t val) { asm volatile ("outl %0, %1" : : "a"(val), "Nd"(port)); }
static inline uint32_t nvme_inl(uint16_t port) { uint32_t r; asm volatile ("inl %1, %0" : "=a"(r) : "Nd"(port)); return r; }

static uint32_t nvme_pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) | (offset & 0xFCU);
    nvme_outl(PCI_CONFIG_ADDR, addr);
    return nvme_inl(PCI_CONFIG_DATA);
}

static void nvme_pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) | (offset & 0xFCU);
    nvme_outl(PCI_CONFIG_ADDR, addr);
    nvme_outl(PCI_CONFIG_DATA, val);
}

static inline uint32_t nvme_mmio_read32(uint32_t offset) {
    return *(volatile uint32_t *)(g_nvme.mmio_base + offset);
}

static inline void nvme_mmio_write32(uint32_t offset, uint32_t val) {
    *(volatile uint32_t *)(g_nvme.mmio_base + offset) = val;
}

static inline void nvme_mmio_write64(uint32_t offset, uint64_t val) {
    *(volatile uint32_t *)(g_nvme.mmio_base + offset)      = (uint32_t)(val & 0xFFFFFFFFU);
    *(volatile uint32_t *)(g_nvme.mmio_base + offset + 4U) = (uint32_t)(val >> 32);
}

static void nvme_ring_sq_doorbell(uint16_t qid, uint16_t tail) {
    uint32_t offset = NVME_REG_DBS + ((uint32_t)(2U * qid) * g_nvme.doorbell_stride);
    nvme_mmio_write32(offset, tail);
}

static void nvme_ring_cq_doorbell(uint16_t qid, uint16_t head) {
    uint32_t offset = NVME_REG_DBS + ((uint32_t)(2U * qid + 1U) * g_nvme.doorbell_stride);
    nvme_mmio_write32(offset, head);
}

/* =======================================================================
 * COHAI-OS NVME (PCIe) DISK DRIVER (DEL 2/2)
 * Fil: Kernel/Disk/Drivers/nvme.c
 * DESCRIPTION: Admin-kø, I/O-kø og registrering av NVMe-disk i VFS.
 * ======================================================================= */

static int nvme_submit_admin_cmd(const nvme_sqe_t *cmd) {
    nvme_sqe_t *slot = &g_nvme.asq[g_nvme.asq_tail];
    *slot = *cmd;
    slot->command_id = ++g_nvme.next_cid;

    g_nvme.asq_tail = (uint16_t)((g_nvme.asq_tail + 1U) % NVME_QUEUE_DEPTH);
    nvme_ring_sq_doorbell(0, g_nvme.asq_tail);

    uint32_t timeout = 2000000U;
    while (timeout--) {
        volatile nvme_cqe_t *cqe = &g_nvme.acq[g_nvme.acq_head];
        uint8_t phase = (uint8_t)(cqe->status & 0x0001U);
        if (phase == g_nvme.acq_phase) {
            uint16_t status_code = (uint16_t)(cqe->status >> 1);
            g_nvme.acq_head++;
            if (g_nvme.acq_head >= NVME_QUEUE_DEPTH) {
                g_nvme.acq_head = 0;
                g_nvme.acq_phase ^= 1U;
            }
            nvme_ring_cq_doorbell(0, g_nvme.acq_head);
            return (status_code == 0) ? 0 : -2;
        }
    }
    return -1;
}

static int nvme_rw_sector(uint8_t drive_id, uint32_t lba, void *buffer, bool is_write) {
    (void)drive_id;
    if (!g_nvme.initialized || !buffer) return -1;

    if (is_write) {
        const uint8_t *src = (const uint8_t *)buffer;
        for (uint32_t i = 0; i < 512U; i++) *(g_nvme.dma_sector_buf + i) = *(src + i);
    }

    nvme_sqe_t *slot = &g_nvme.iosq[g_nvme.iosq_tail];
    uint8_t *z = (uint8_t *)slot;
    for (uint32_t i = 0; i < sizeof(nvme_sqe_t); i++) *(z + i) = 0;

    slot->opcode     = is_write ? NVME_CMD_WRITE : NVME_CMD_READ;
    slot->command_id = ++g_nvme.next_cid;
    slot->nsid       = 1U; /* Namespace 1 */
    slot->prp1       = (uint64_t)(uintptr_t)g_nvme.dma_sector_buf;
    slot->prp2       = 0ULL;
    slot->cdw10      = lba;  /* Nedre 32 bits av start-LBA */
    slot->cdw11      = 0U;   /* Øvre 32 bits av start-LBA */
    slot->cdw12      = 0U;   /* 0 = 1 logisk blokk (NLB er 0-basert) */

    g_nvme.iosq_tail = (uint16_t)((g_nvme.iosq_tail + 1U) % NVME_QUEUE_DEPTH);
    nvme_ring_sq_doorbell(1, g_nvme.iosq_tail);

    uint32_t timeout = 2000000U;
    while (timeout--) {
        volatile nvme_cqe_t *cqe = &g_nvme.iocq[g_nvme.iocq_head];
        uint8_t phase = (uint8_t)(cqe->status & 0x0001U);
        if (phase == g_nvme.iocq_phase) {
            uint16_t status_code = (uint16_t)(cqe->status >> 1);
            g_nvme.iocq_head++;
            if (g_nvme.iocq_head >= NVME_QUEUE_DEPTH) {
                g_nvme.iocq_head = 0;
                g_nvme.iocq_phase ^= 1U;
            }
            nvme_ring_cq_doorbell(1, g_nvme.iocq_head);

            if (status_code != 0) return -3;

            if (!is_write) {
                uint8_t *dst = (uint8_t *)buffer;
                for (uint32_t i = 0; i < 512U; i++) *(dst + i) = *(g_nvme.dma_sector_buf + i);
            }
            return 0;
        }
    }
    return -1;
}

static int nvme_read_sector(uint8_t drive_id, uint32_t lba, uint8_t *buffer) {
    return nvme_rw_sector(drive_id, lba, buffer, false);
}

static int nvme_write_sector(uint8_t drive_id, uint32_t lba, const uint8_t *buffer) {
    return nvme_rw_sector(drive_id, lba, (void *)buffer, true);
}

static block_device_t nvme_block_device = {
    .driver_name   = "PCIe NVMe SSD Driver",
    .read_sector   = nvme_read_sector,
    .write_sector  = nvme_write_sector,
    .total_sectors = 0
};

int nvme_init_pci(uint8_t bus, uint8_t slot, uint8_t func) {
    if (g_nvme.initialized) return 0;

    /* 1. Aktiver PCI Memory Space (bit 1) og Bus Mastering (bit 2) */
    uint32_t cmd_reg = nvme_pci_read32(bus, slot, func, 0x04);
    cmd_reg |= (1U << 1) | (1U << 2);
    nvme_pci_write32(bus, slot, func, 0x04, cmd_reg);

    /* 2. Les BAR0 (32-bit nedre adresse for NVMe MMIO-registre) */
    uint32_t bar0 = nvme_pci_read32(bus, slot, func, 0x10) & 0xFFFFFFF0U;
    if (bar0 == 0) return 0;

    /* Identitetsmapp 8 KB MMIO-vindu (dekker registre + doorbells) */
    asm_vmm_map_page_til_kart(bar0, bar0 | KERNEL_PAGE_FLAGS, (uint64_t)(uintptr_t)global_kernel_pml4);
    asm_vmm_map_page_til_kart(bar0 + 4096U, (bar0 + 4096U) | KERNEL_PAGE_FLAGS, (uint64_t)(uintptr_t)global_kernel_pml4);

    g_nvme.mmio_base = (volatile uint8_t *)(uintptr_t)bar0;

    /* Les Doorbell Stride fra CAP bits 35..32 */
    uint32_t cap_hi = nvme_mmio_read32(NVME_REG_CAP + 4U);
    uint32_t dstrd  = cap_hi & 0x0FU;
    g_nvme.doorbell_stride = 4U << dstrd;

    /* 3. Deaktiver kontrolleren (CC.EN = 0) og vent til CSTS.RDY == 0 */
    uint32_t cc = nvme_mmio_read32(NVME_REG_CC);
    cc &= ~1U;
    nvme_mmio_write32(NVME_REG_CC, cc);

    uint32_t spin = 1000000U;
    while ((nvme_mmio_read32(NVME_REG_CSTS) & 1U) != 0 && spin--) {}
    if (spin == 0) return 0;

    /* 4. Alloker fysiske 4 KB-sider til Admin- og I/O-køer + DMA-buffer */
    uint32_t asq_phys  = pmm_alloc_page();
    uint32_t acq_phys  = pmm_alloc_page();
    uint32_t iosq_phys = pmm_alloc_page();
    uint32_t iocq_phys = pmm_alloc_page();
    uint32_t dma_phys  = pmm_alloc_page();
    if (!asq_phys || !acq_phys || !iosq_phys || !iocq_phys || !dma_phys) return 0;

    g_nvme.asq            = (nvme_sqe_t *)(uintptr_t)asq_phys;
    g_nvme.acq            = (nvme_cqe_t *)(uintptr_t)acq_phys;
    g_nvme.iosq           = (nvme_sqe_t *)(uintptr_t)iosq_phys;
    g_nvme.iocq           = (nvme_cqe_t *)(uintptr_t)iocq_phys;
    g_nvme.dma_sector_buf = (uint8_t *)(uintptr_t)dma_phys;
    g_nvme.acq_phase      = 1U;
    g_nvme.iocq_phase     = 1U;

    /* 5. Sett Admin Queue Attributes og Base-adresser */
    uint32_t aqa = ((NVME_QUEUE_DEPTH - 1U) << 16) | (NVME_QUEUE_DEPTH - 1U);
    nvme_mmio_write32(NVME_REG_AQA, aqa);
    nvme_mmio_write64(NVME_REG_ASQ, (uint64_t)asq_phys);
    nvme_mmio_write64(NVME_REG_ACQ, (uint64_t)acq_phys);

    /* 6. Aktiver kontrolleren: IOSQES=6 (64B), IOCQES=4 (16B), EN=1 */
    cc = (4U << 20) | (6U << 16) | 1U;
    nvme_mmio_write32(NVME_REG_CC, cc);

    spin = 1000000U;
    while ((nvme_mmio_read32(NVME_REG_CSTS) & 1U) == 0 && spin--) {}
    if (spin == 0) return 0;

    /* 7. Opprett I/O Completion Queue (QID = 1) */
    nvme_sqe_t cmd = {0};
    cmd.opcode = NVME_ADMIN_CREATE_IOCQ;
    cmd.prp1   = (uint64_t)iocq_phys;
    cmd.cdw10  = ((NVME_QUEUE_DEPTH - 1U) << 16) | 1U;
    cmd.cdw11  = 1U; /* Physically Contiguous */
    if (nvme_submit_admin_cmd(&cmd) != 0) return 0;

    /* 8. Opprett I/O Submission Queue (QID = 1 -> CQID = 1) */
    for (uint32_t i = 0; i < sizeof(nvme_sqe_t); i++) *(((uint8_t *)&cmd) + i) = 0;
    cmd.opcode = NVME_ADMIN_CREATE_IOSQ;
    cmd.prp1   = (uint64_t)iosq_phys;
    cmd.cdw10  = ((NVME_QUEUE_DEPTH - 1U) << 16) | 1U;
    cmd.cdw11  = (1U << 16) | 1U; /* CQID = 1, Physically Contiguous */
    if (nvme_submit_admin_cmd(&cmd) != 0) return 0;

    g_nvme.initialized = true;
    disk_manager_register_device(&nvme_block_device);
    return 1;
}
