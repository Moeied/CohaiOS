/* =======================================================================
 * FILE: Kernel/Network/Drivers/rtl8139.c
 * DESCRIPTION: Realtek RTL8139 PCI Fast Ethernet driver med Bus-Master DMA,
 *              12 KB Rx-ringbuffer (WRAP-modus), 4 Tx-deskriptorer og
 *              dynamisk PCI IRQ-håndtering.
 * ======================================================================= */
#include "network_driver.h"
#include "generell_io.h"
#include "memory_manager.h"
#include "idt.h"
#include "pic.h"
#include <stddef.h>

extern void     rtl8139_irq_handler_asm(void);
extern uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider);

/* PCI Configuration Space */
#define PCI_CONFIG_ADDR     0xCF8
#define PCI_CONFIG_DATA     0xCFC

#define RTL8139_VENDOR_ID   0x10ECU
#define RTL8139_DEVICE_ID   0x8139U

/* RTL8139 I/O-registre */
#define RTL_REG_MAC0        0x00 /* 6 bytes MAC-adresse */
#define RTL_REG_MAR0        0x08 /* Multicast-filter (8 bytes) */
#define RTL_REG_TXSTATUS0   0x10 /* 4x 32-bit Tx Status (0x10, 0x14, 0x18, 0x1C) */
#define RTL_REG_TXADDR0     0x20 /* 4x 32-bit Tx Start Address (0x20, 0x24, 0x28, 0x2C) */
#define RTL_REG_RBSTART     0x30 /* 32-bit Rx Buffer Start Address (fysisk) */
#define RTL_REG_CMD         0x37 /* 8-bit Command Register */
#define RTL_REG_CAPR        0x38 /* 16-bit Current Address of Packet Read */
#define RTL_REG_CBR         0x3A /* 16-bit Current Buffer Address */
#define RTL_REG_IMR         0x3C /* 16-bit Interrupt Mask Register */
#define RTL_REG_ISR         0x3E /* 16-bit Interrupt Status Register */
#define RTL_REG_TCR         0x40 /* 32-bit Transmit Configuration Register */
#define RTL_REG_RCR         0x44 /* 32-bit Receive Configuration Register */
#define RTL_REG_CONFIG1     0x52 /* 8-bit Configuration Register 1 */
#define RTL_REG_MSR         0x58 /* 8-bit Media Status Register */

/* Command Register bits */
#define RTL_CMD_BUFE        0x01U /* Buffer Empty */
#define RTL_CMD_TE          0x04U /* Transmitter Enable */
#define RTL_CMD_RE          0x08U /* Receiver Enable */
#define RTL_CMD_RST         0x10U /* Software Reset */

/* Interrupt Status / Mask bits */
#define RTL_INT_ROK         0x0001U /* Receive OK */
#define RTL_INT_RER         0x0002U /* Receive Error */
#define RTL_INT_TOK         0x0004U /* Transmit OK */
#define RTL_INT_TER         0x0008U /* Transmit Error */
#define RTL_INT_RXOVW       0x0010U /* Rx Buffer Overflow */

/* Receive Configuration Register (RCR) */
#define RTL_RCR_AAP         (1U << 0) /* Accept All Packets */
#define RTL_RCR_APM         (1U << 1) /* Accept Physical Match (MAC) */
#define RTL_RCR_AM          (1U << 2) /* Accept Multicast */
#define RTL_RCR_AB          (1U << 3) /* Accept Broadcast */
#define RTL_RCR_WRAP        (1U << 7) /* Wrap around (ingen ekstra buffer-kopiering ved wrap) */

/* Rx ringbuffer: 8192 bytes + 16 header + 1500 wrap-margin -> 3 sider (12 KB) */
#define RTL_RX_RING_SIZE    8192U
#define RTL_RX_ALLOC_PAGES  3U

/* 4 Tx-buffere á 1 side (4 KB hver, maks Ethernet-ramme er 1518 bytes) */
#define RTL_TX_SLOTS        4U

static uint16_t rtl_io_base   = 0;
static uint8_t  rtl_irq_line  = 0;
static uint8_t  rtl_mac[6];

static uint8_t* rtl_rx_buf    = NULL;
static uint32_t rtl_rx_phys   = 0;
static uint16_t rtl_rx_offset = 0;

static uint8_t* rtl_tx_bufs[RTL_TX_SLOTS];
static uint32_t rtl_tx_phys[RTL_TX_SLOTS];
static uint8_t  rtl_tx_cur    = 0;

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31) |
    ((uint32_t)bus << 16) |
    ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) |
    (offset & 0xFCU);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

static void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = (1U << 31) |
    ((uint32_t)bus << 16) |
    ((uint32_t)slot << 11) |
    ((uint32_t)func << 8) |
    (offset & 0xFCU);
    outl(PCI_CONFIG_ADDR, addr);
    outl(PCI_CONFIG_DATA, val);
}

static bool rtl8139_find_pci(uint8_t* out_bus, uint8_t* out_slot, uint8_t* out_func) {
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t id = pci_read32((uint8_t)bus, slot, func, 0x00);
                uint16_t vendor = (uint16_t)(id & 0xFFFFU);
                uint16_t device = (uint16_t)((id >> 16) & 0xFFFFU);
                if (vendor == 0xFFFFU || vendor == 0x0000U) {
                    if (func == 0) break;
                    continue;
                }
                if (vendor == RTL8139_VENDOR_ID && device == RTL8139_DEVICE_ID) {
                    *out_bus  = (uint8_t)bus;
                    *out_slot = slot;
                    *out_func = func;
                    return true;
                }
            }
        }
    }
    return false;
}

static volatile bool rtl_irq_pending = false;

static void rtl8139_drain_rx(void) {
    if (!rtl_rx_buf) return;

    uint64_t eflags;
    asm volatile ("pushf; pop %0; cli" : "=r"(eflags));

    while ((inb(rtl_io_base + RTL_REG_CMD) & RTL_CMD_BUFE) == 0) {
        uint16_t status = *(uint16_t*)(rtl_rx_buf + rtl_rx_offset);
        uint16_t length = *(uint16_t*)(rtl_rx_buf + rtl_rx_offset + 2);

        if ((status & 0x0001U) && length >= 14 && length <= 1536) {
            uint16_t frame_len = (length > 4) ? (uint16_t)(length - 4) : length;
            /* Midlertidig kopi på stakk eller kjerneminne før callback */
            uint8_t pkt_copy[1536];
            for (uint16_t i = 0; i < frame_len; i++) {
                pkt_copy[i] = rtl_rx_buf[(rtl_rx_offset + 4U + i) % RTL_RX_RING_SIZE];
            }

            rtl_rx_offset = (uint16_t)((rtl_rx_offset + length + 4U + 3U) & ~3U);
            rtl_rx_offset %= RTL_RX_RING_SIZE;
            outw(rtl_io_base + RTL_REG_CAPR, (uint16_t)(rtl_rx_offset - 16U));

            if (eflags & 0x0200U) asm volatile ("sti");
            network_driver_on_packet_received(pkt_copy, frame_len);
            asm volatile ("cli");
        } else {
            rtl_rx_offset = (uint16_t)((rtl_rx_offset + length + 4U + 3U) & ~3U);
            rtl_rx_offset %= RTL_RX_RING_SIZE;
            outw(rtl_io_base + RTL_REG_CAPR, (uint16_t)(rtl_rx_offset - 16U));
        }
    }

    if (eflags & 0x0200U) asm volatile ("sti");
}

void rtl8139_irq_handler(void) {
    if (rtl_io_base != 0) {
        uint16_t isr = inw(rtl_io_base + RTL_REG_ISR);
        if (isr != 0) {
            if (isr & (RTL_INT_ROK | RTL_INT_RXOVW)) {
                rtl_irq_pending = true;
            }
            /* Kvitter mottatte avbrudd ved å skrive 1 tilbake (W1C) */
            outw(rtl_io_base + RTL_REG_ISR, isr);
        }
    }
}

static bool rtl8139_send_packet(const uint8_t* data, uint16_t length) {
    if (rtl_io_base == 0 || !data || length == 0 || length > 1518) return false;

    uint8_t slot = rtl_tx_cur;
    uint8_t* dst = *(rtl_tx_bufs + slot);
    if (!dst) return false;

    uint16_t send_len = (length < 60) ? 60 : length;
    for (uint16_t i = 0; i < length; i++) {
        *(dst + i) = *(data + i);
    }
    for (uint16_t i = length; i < send_len; i++) {
        *(dst + i) = 0;
    }

    outl(rtl_io_base + RTL_REG_TXADDR0 + (slot * 4U), *(rtl_tx_phys + slot));
    /* Bit 13 (OWN) = 0 starter DMA-overføring; bits 0..12 = pakkelengde */
    outl(rtl_io_base + RTL_REG_TXSTATUS0 + (slot * 4U), (uint32_t)send_len & 0x1FFFU);

    rtl_tx_cur = (uint8_t)((slot + 1U) % RTL_TX_SLOTS);
    return true;
}

static bool rtl8139_is_link_up(void) {
    if (rtl_io_base == 0) return false;
    /* Media Status Register bit 2 = Link Fail (0 = Link Up, 1 = Link Down) */
    uint8_t msr = inb(rtl_io_base + RTL_REG_MSR);
    return (msr & 0x04U) == 0;
}

static network_driver_t rtl8139_driver = {
    .name        = "Realtek RTL8139 Fast Ethernet",
    .send_packet = rtl8139_send_packet,
    .is_link_up  = rtl8139_is_link_up
};

void init_rtl8139_network_driver(void) {
    uint8_t bus = 0, slot = 0, func = 0;
    if (!rtl8139_find_pci(&bus, &slot, &func)) return;

    /* Aktiver PCI I/O Space (bit 0) og Bus Master DMA (bit 2) */
    uint32_t cmd = pci_read32(bus, slot, func, 0x04);
    pci_write32(bus, slot, func, 0x04, cmd | 0x05U);

    uint32_t bar0    = pci_read32(bus, slot, func, 0x10);
    uint32_t irq_reg = pci_read32(bus, slot, func, 0x3C);

    rtl_io_base  = (uint16_t)(bar0 & 0xFFFCU);
    rtl_irq_line = (uint8_t)(irq_reg & 0xFFU);
    if (rtl_io_base == 0) return;

    uint64_t k_cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r"(k_cr3));

    /* Alloker sammenhengende Rx-ringbuffer og hent ekte fysisk DMA-adresse */
    uint64_t rx_v = vmm_alloker_sammenhengende_sider(RTL_RX_ALLOC_PAGES);
    if (rx_v == 0) return;
    uint64_t rx_phys64 = vmm_virtuell_til_fysisk(k_cr3, rx_v);
    if (rx_phys64 == 0 || rx_phys64 > 0xFFFFFFFFULL) return;
    rtl_rx_phys   = (uint32_t)rx_phys64;
    rtl_rx_buf    = (uint8_t*)(uintptr_t)rx_v;
    rtl_rx_offset = 0;
    for (uint32_t i = 0; i < RTL_RX_ALLOC_PAGES * 4096U; i++) {
        *(rtl_rx_buf + i) = 0;
    }

    /* Alloker 4 Tx-buffere med ekte fysiske 32-bit DMA-adresser */
    for (uint32_t i = 0; i < RTL_TX_SLOTS; i++) {
        uint64_t tx_phys64 = pmm_alloc_page();
        if (tx_phys64 == 0 || tx_phys64 > 0xFFFFFFFFULL) return;
        *(rtl_tx_phys + i) = (uint32_t)tx_phys64;
        *(rtl_tx_bufs + i) = (uint8_t*)(uintptr_t)tx_phys64;
    }

    /* Slå på RTL8139 (LWAKE + LWPTN) og utfør Software Reset */
    outb(rtl_io_base + RTL_REG_CONFIG1, 0x00U);
    outb(rtl_io_base + RTL_REG_CMD, RTL_CMD_RST);
    while ((inb(rtl_io_base + RTL_REG_CMD) & RTL_CMD_RST) != 0) {
        asm volatile ("pause");
    }

    /* Les 6-byte MAC-adresse fra NIC-registrene */
    for (int i = 0; i < 6; i++) {
        rtl_mac[i] = inb(rtl_io_base + RTL_REG_MAC0 + i);
        rtl8139_driver.mac_address[i] = rtl_mac[i];
    }

    /* Sett Rx ringbuffer-adresse og konfigurer mottak + WRAP */
    outl(rtl_io_base + RTL_REG_RBSTART, rtl_rx_phys);
    outl(rtl_io_base + RTL_REG_RCR, RTL_RCR_APM | RTL_RCR_AM | RTL_RCR_AB | RTL_RCR_WRAP);
    outl(rtl_io_base + RTL_REG_TCR, 0x03000000U); /* Standard Interframe Gap */

    /* Aktiver mottak og sending */
    outb(rtl_io_base + RTL_REG_CMD, RTL_CMD_RE | RTL_CMD_TE);

    /* Koble oppdaget PCI IRQ-linje dynamisk */
    if (rtl_irq_line > 0 && rtl_irq_line < 16) {
        idt_set_gate(PIC_MASTER_OFFSET + rtl_irq_line, (uint64_t)(uintptr_t)rtl8139_irq_handler_asm, 0x08, 0x8E);
        if (rtl_irq_line < 8) {
            outb(0x21, inb(0x21) & (uint8_t)~(1U << rtl_irq_line));
        } else {
            outb(0x21, inb(0x21) & (uint8_t)~(1U << 2));
            outb(0xA1, inb(0xA1) & (uint8_t)~(1U << (rtl_irq_line - 8)));
        }
    }
    /* Åpne Interrupt Mask Register for ROK, TOK og RXOVW */
    outw(rtl_io_base + RTL_REG_IMR, RTL_INT_ROK | RTL_INT_TOK | RTL_INT_RXOVW);
    network_driver_register(&rtl8139_driver);
}

void rtl8139_send_eoi(void) {
    if (rtl_irq_line >= 8) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);
}

void rtl8139_poll(void) {
    rtl8139_drain_rx();
}

