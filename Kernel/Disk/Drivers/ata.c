#include "ata.h"
#include "driver_interface.h"
#include "disk_manager.h"

#define ATA_DATA        0x1F0
#define ATA_ERROR       0x1F1
#define ATA_SECTOR_CNT  0x1F2
#define ATA_LBA_LOW     0x1F3
#define ATA_LBA_MID     0x1F4
#define ATA_LBA_HIGH    0x1F5
#define ATA_DRIVE_SEL   0x1F6
#define ATA_COMMAND     0x1F7
#define ATA_STATUS      0x1F7
#define ATA_ALT_STATUS  0x3F6
#define ATA_DEV_CTRL    0x3F6

#define ATA_SR_BSY      0x80    /* Busy */
#define ATA_SR_DRDY     0x40    /* Drive ready */
#define ATA_SR_DF       0x20    /* Drive write fault */
#define ATA_SR_DRQ      0x08    /* Data request ready */
#define ATA_SR_ERR      0x01    /* Error */

static inline void outb(uint16_t port, uint8_t val) { asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port)); }
static inline uint8_t inb(uint16_t port) { uint8_t ret; asm volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port)); return ret; }
static inline void insw(uint16_t port, void *addr, uint32_t count) { asm volatile ("cld; rep insw" : "+D"(addr), "+c"(count) : "d"(port) : "memory"); }
static inline void outsw(uint16_t port, const void *addr, uint32_t count) { asm volatile ("cld; rep outsw" : "+S"(addr), "+c"(count) : "d"(port) : "memory"); }

static inline void ata_io_wait(void) {
    inb(ATA_ALT_STATUS);
}

static int ata_wait_ready(void) {
    uint32_t timeout = 500000U;
    while (timeout--) {
        uint8_t status = inb(ATA_ALT_STATUS);
        if (status == 0xFF) return -1; /* Ingen enhet tilkoblet (floating bus) */
        if (!(status & ATA_SR_BSY)) {
            if (status & ATA_SR_DRQ) {
                /* Tøm eventuell uavhentet sektor fra kontrolleren slik at disken aldri låser seg */
                for (int w = 0; w < 256; w++) {
                    uint16_t dummy;
                    asm volatile ("inw %1, %0" : "=a"(dummy) : "Nd"((uint16_t)ATA_DATA));
                }
                ata_io_wait();
                inb(ATA_STATUS);
                continue;
            }
            return 0;
        }
    }
    return -1;
}

static int ata_poll(void) {
    ata_io_wait();

    uint32_t timeout = 500000U;
    while (timeout--) {
        uint8_t status = inb(ATA_ALT_STATUS);
        if (status == 0xFF) return -1; /* Ingen enhet */
        if (status & ATA_SR_ERR) {
            inb(ATA_STATUS); /* Kvitter ut status */
            return -1;
        }
        if (status & ATA_SR_DF) {
            inb(ATA_STATUS);
            return -2;
        }
        if (!(status & ATA_SR_BSY) && (status & ATA_SR_DRQ)) {
            return 0;
        }
    }
    return -3;
}

/* Interne funksjoner i ATA-driveren – IRQ-sikker og støtter dynamisk valg av master/slave */
static int ata_internal_read(uint8_t drive_id, uint32_t lba, uint8_t *buffer) {
    if (!buffer) return -1;

    uint64_t eflags = 0;
    asm volatile ("pushfq; popq %0; cli" : "=r"(eflags) :: "memory");

    if (ata_wait_ready() != 0) {
        asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
        return -1;
    }

    uint8_t drive_select = (drive_id == 1) ? 0xF0 : 0xE0;

    outb(ATA_DRIVE_SEL,  drive_select | ((lba >> 24) & 0x0F));
    ata_io_wait();

    outb(ATA_SECTOR_CNT, 0x01);
    outb(ATA_LBA_LOW,    (uint8_t)lba);
    outb(ATA_LBA_MID,    (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH,   (uint8_t)(lba >> 16));
    outb(ATA_COMMAND,    0x20);

    if (ata_poll() != 0) {
        asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
        return -1;
    }

    insw(ATA_DATA, buffer, 256);
    ata_io_wait();
    inb(ATA_STATUS); /* Standard ATA-avslutning */

    asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
    return 0;
}

static int ata_internal_write(uint8_t drive_id, uint32_t lba, const uint8_t *buffer) {
    if (!buffer) return -1;
    if (ata_wait_ready() != 0) return -1;

    uint8_t drive_select = (drive_id == 1) ? 0xF0 : 0xE0;

    outb(ATA_DRIVE_SEL,  drive_select | ((lba >> 24) & 0x0F));
    ata_io_wait();

    outb(ATA_SECTOR_CNT, 0x01);
    outb(ATA_LBA_LOW,    (uint8_t)lba);
    outb(ATA_LBA_MID,    (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH,   (uint8_t)(lba >> 16));
    outb(ATA_COMMAND,    0x30);

    if (ata_poll() != 0) {
        return -1;
    }

    outsw(ATA_DATA, buffer, 256);
    outb(ATA_COMMAND, 0xE7); /* Cache Flush */
    ata_io_wait();
    return ata_wait_ready();
}

static block_device_t ata_block_device = {
    .driver_name = "IDE/ATA Dual Drive Driver",
    .read_sector = ata_internal_read,
    .write_sector = ata_internal_write,
    .total_sectors = 2097152
};

int init_ata_driver_core(void) {
    /* Deaktiver IRQ 14 (nIEN = 0x02) siden vi bruker ren synkron PIO-polling */
    outb(ATA_DEV_CTRL, 0x02);
    disk_manager_register_device(&ata_block_device);
    return 1; /* INIT_OK */
}
