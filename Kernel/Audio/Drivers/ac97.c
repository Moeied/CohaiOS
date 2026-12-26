/*
 Kernel/Audio/Drivers/ac97.c

 Denne driveren skanner PCI-bussen (0xCF8 / 0xCFC) dynamisk etter enhver AC'97 Multimedia Audio Controller (Class = 0x04, Subclass = 0x01, f.eks. Intel ICH 0x8086:0x2415, 0x2425, 0x2445, 0x24C5, 0x24D5, 0x266E), aktiverer PCI Bus Mastering (Command bit 2), leser NAM (BAR0) og NABM (BAR1) I/O-porter samt PCI IRQ-linje dynamisk fra PCI-konfigurasjonsrommet, og setter opp 32-entry Buffer Descriptor List (BDL) i VMM-minne:
 */

#include "audio_driver.h"
#include "generell_io.h"
#include "memory_manager.h"
#include "idt.h"
#include "pic.h"
#include <stddef.h>

extern void     ac97_irq_handler_asm(void);
extern uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);

/* PCI Configuration Space porter */
#define PCI_CONFIG_ADDR  0xCF8
#define PCI_CONFIG_DATA  0xCFC

/* Native Audio Mixer (NAM - BAR0) registre */
#define AC97_NAM_RESET          0x00
#define AC97_NAM_MASTER_VOL     0x02
#define AC97_NAM_PCM_OUT_VOL    0x18
#define AC97_NAM_EXT_AUDIO_ID   0x28
#define AC97_NAM_EXT_AUDIO_CTRL 0x2A
#define AC97_NAM_FRONT_DAC_RATE 0x2C

/* Native Audio Bus Master (NABM - BAR1) registre for PCM Out (offset 0x10) */
#define AC97_NABM_PO_BDBAR      0x10 /* Buffer Descriptor List Base Address (32-bit phys) */
#define AC97_NABM_PO_CIV        0x14 /* Current Index Value (8-bit) */
#define AC97_NABM_PO_LVI        0x15 /* Last Valid Index (8-bit) */
#define AC97_NABM_PO_SR         0x16 /* Status Register (16-bit) */
#define AC97_NABM_PO_PICB       0x18 /* Position in Current Buffer (16-bit) */
#define AC97_NABM_PO_CR         0x1B /* Control Register (8-bit) */
#define AC97_NABM_GLOB_CNT      0x2C /* Global Control (32-bit) */
#define AC97_NABM_GLOB_STA      0x30 /* Global Status (32-bit) */

/* NABM Control / Status flagg */
#define AC97_CR_RPBM            0x01 /* Run/Pause Bus Master */
#define AC97_CR_RR              0x02 /* Reset Registers */
#define AC97_CR_IOCE            0x10 /* Interrupt On Completion Enable */
#define AC97_SR_LVBCI           0x04 /* Last Valid Buffer Completion Interrupt */
#define AC97_SR_BCIS            0x08 /* Buffer Completion Interrupt Status */
#define AC97_SR_FIFOE           0x10 /* FIFO Error */

/* 32 BDL-deskriptorer x 16 KB (4 sider per buffer) = 512 KB maks strømmekø */
#define AC97_BDL_ENTRIES        32
#define AC97_BUF_PAGES          4
#define AC97_BUF_BYTES          (AC97_BUF_PAGES * 4096)

typedef struct {
    uint32_t phys_addr;
    uint16_t sample_count; /* Antall 16-bit samples (ikke bytes) */
    uint16_t flags;        /* Bit 15: IOC (Interrupt on Completion), Bit 14: BUP */
} __attribute__((packed)) ac97_bdl_entry_t;

static uint16_t ac97_nam_base   = 0;
static uint16_t ac97_nabm_base  = 0;
static uint8_t  ac97_irq_line   = 0;
static bool     ac97_vra_avail  = false;
static volatile bool ac97_playing = false;

static ac97_bdl_entry_t* ac97_bdl = NULL;
static uint32_t ac97_bdl_phys     = 0;
static uint8_t* ac97_buffers[16 + 16];
static uint32_t ac97_buf_phys[16 + 16];

static uint8_t* stream_buf        = NULL;
static uint32_t stream_pages      = 0;
static uint32_t stream_total      = 0;
static uint32_t stream_pos        = 0;
static uint8_t  next_bdl_idx      = 0;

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

static bool ac97_find_pci_device(uint8_t* out_bus, uint8_t* out_slot, uint8_t* out_func) {
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            for (uint8_t func = 0; func < 8; func++) {
                uint32_t id = pci_read32((uint8_t)bus, slot, func, 0x00);
                uint16_t vendor = (uint16_t)(id & 0xFFFFU);
                if (vendor == 0xFFFFU || vendor == 0x0000U) {
                    if (func == 0) break;
                    continue;
                }

                uint32_t class_reg = pci_read32((uint8_t)bus, slot, func, 0x08);
                uint8_t base_class = (uint8_t)((class_reg >> 24) & 0xFFU);
                uint8_t sub_class  = (uint8_t)((class_reg >> 16) & 0xFFU);

                /* Multimedia Controller (0x04) + Audio Device (0x01) */
                if (base_class == 0x04 && sub_class == 0x01) {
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

static bool ac97_queue_next_descriptor(void) {
    if (!stream_buf || stream_pos >= stream_total) return false;

    uint32_t avail = stream_total - stream_pos;
    uint32_t chunk = (avail < AC97_BUF_BYTES) ? avail : AC97_BUF_BYTES;
    chunk &= ~3U; /* Juster til hele 16-bit stereo frames (4 bytes) */
    if (chunk == 0) return false;

    uint8_t idx = next_bdl_idx;
    uint8_t* dst = *(ac97_buffers + idx);
    for (uint32_t i = 0; i < chunk; i++) {
        *(dst + i) = *(stream_buf + stream_pos + i);
    }
    stream_pos += chunk;

    ac97_bdl_entry_t* ent = ac97_bdl + idx;
    ent->phys_addr    = *(ac97_buf_phys + idx);
    ent->sample_count = (uint16_t)(chunk / 2U);
    ent->flags        = 0x8000U; /* IOC: Interrupt on Completion */

    outb(ac97_nabm_base + AC97_NABM_PO_LVI, idx);
    next_bdl_idx = (uint8_t)((idx + 1U) % AC97_BDL_ENTRIES);
    return true;
}

void ac97_irq_handler(void) {
    if (ac97_nabm_base != 0) {
        uint16_t sr = inw(ac97_nabm_base + AC97_NABM_PO_SR);
        uint16_t flags = sr & (AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);
        if (flags != 0) {
            outw(ac97_nabm_base + AC97_NABM_PO_SR, flags);
        }
        /* Kvitter Global Status PCM Out Interrupt (bit 6) så QEMU slipper PCI IRQ-linjen */
        uint32_t gsta = inl(ac97_nabm_base + AC97_NABM_GLOB_STA);
        if (gsta & (1U << 6)) {
            outl(ac97_nabm_base + AC97_NABM_GLOB_STA, (1U << 6));
        }

        if (ac97_playing) {
            bool more = ac97_queue_next_descriptor();
            if (!more && ((flags & AC97_SR_LVBCI) ||
                inb(ac97_nabm_base + AC97_NABM_PO_CIV) == inb(ac97_nabm_base + AC97_NABM_PO_LVI))) {
                ac97_playing = false;
            outb(ac97_nabm_base + AC97_NABM_PO_CR, 0x00);
                }
        }
    }

    if (ac97_irq_line >= 8) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);
}

static void ac97_stop(void) {
    if (ac97_nabm_base == 0) return;

    uint64_t eflags = 0;
    asm volatile ("pushfq; popq %0; cli" : "=r"(eflags) :: "memory");

    ac97_playing = false;

    /* Pause Bus Master først, deretter utfør hardware register-reset */
    outb(ac97_nabm_base + AC97_NABM_PO_CR, 0x00);
    outb(ac97_nabm_base + AC97_NABM_PO_CR, AC97_CR_RR);

    uint32_t timeout = 100000U;
    while ((inb(ac97_nabm_base + AC97_NABM_PO_CR) & AC97_CR_RR) != 0 && timeout--) {}

    outb(ac97_nabm_base + AC97_NABM_PO_CR, 0x00);
    outw(ac97_nabm_base + AC97_NABM_PO_SR, AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);
    outl(ac97_nabm_base + AC97_NABM_GLOB_STA, (1U << 6));

    if (stream_buf) {
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)stream_buf, (uint64_t)stream_pages);
        stream_buf   = NULL;
        stream_pages = 0;
    }
    stream_total = 0;
    stream_pos   = 0;

    asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
}

static void ac97_set_volume(uint8_t left, uint8_t right) {
    if (ac97_nam_base == 0) return;
    uint16_t att_l = (uint16_t)((255U - left) >> 2);
    uint16_t att_r = (uint16_t)((255U - right) >> 2);
    uint16_t reg_val = (att_l << 8) | att_r;

    outw(ac97_nam_base + AC97_NAM_MASTER_VOL, reg_val);
    outw(ac97_nam_base + AC97_NAM_PCM_OUT_VOL, reg_val);
}

static void ac97_play_pcm(const uint8_t* pcm_data,
                          uint32_t size,
                          uint32_t sample_rate,
                          uint16_t channels,
                          uint16_t bits_per_sample) {
    (void)channels;
    (void)bits_per_sample;
    if (ac97_nabm_base == 0 || !ac97_bdl || !pcm_data || size == 0) return;

    ac97_stop();

    uint32_t pages = (size + PAGE_SIZE - 1U) / PAGE_SIZE;
    uint8_t* copy = (uint8_t*)(uintptr_t)vmm_alloker_sammenhengende_sider((uint64_t)pages);
    if (!copy) return;

    for (uint32_t i = 0; i < size; i++) {
        *(copy + i) = *(pcm_data + i);
    }

    uint64_t eflags = 0;
    asm volatile ("pushfq; popq %0; cli" : "=r"(eflags) :: "memory");

    stream_buf   = copy;
    stream_pages = pages;
    stream_total = size;
    stream_pos   = 0;

    /* Synkroniser med maskinvarens faktiske Current Index Value (CIV) */
    next_bdl_idx = (uint8_t)(inb(ac97_nabm_base + AC97_NABM_PO_CIV) & 0x1FU);

    if (ac97_vra_avail && sample_rate > 0) {
        outw(ac97_nam_base + AC97_NAM_FRONT_DAC_RATE, (uint16_t)sample_rate);
    }

    outl(ac97_nabm_base + AC97_NABM_PO_BDBAR, ac97_bdl_phys);

    uint32_t queued = 0;
    while (queued < 4 && ac97_queue_next_descriptor()) {
        queued++;
    }
    if (queued == 0) {
        asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
        ac97_stop();
        return;
    }

    ac97_playing = true;
    outb(ac97_nabm_base + AC97_NABM_PO_CR, AC97_CR_RPBM | AC97_CR_IOCE);

    asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
}

static bool ac97_is_playing(void) {
    return ac97_playing;
}

static void ac97_stream_pcm(const uint8_t* pcm_data,
                            uint32_t size,
                            uint32_t sample_rate,
                            uint16_t channels,
                            uint16_t bits_per_sample) {
    if (ac97_nabm_base == 0 || !ac97_bdl || !pcm_data || size == 0) return;

    uint16_t ch   = (channels == 1U) ? 1U : 2U;
    uint16_t bits = (bits_per_sample == 8U) ? 8U : 16U;
    uint32_t in_frame_bytes = (uint32_t)ch * ((bits == 8U) ? 1U : 2U);
    uint32_t total_frames   = size / in_frame_bytes;
    if (total_frames == 0U) return;

    uint64_t eflags = 0;
    asm volatile ("pushfq; popq %0; cli" : "=r"(eflags) :: "memory");

    if (!ac97_playing) {
        outb(ac97_nabm_base + AC97_NABM_PO_CR, 0x00);
        outb(ac97_nabm_base + AC97_NABM_PO_CR, AC97_CR_RR);
        uint32_t tmo = 100000U;
        while ((inb(ac97_nabm_base + AC97_NABM_PO_CR) & AC97_CR_RR) != 0 && tmo--) {}
        outb(ac97_nabm_base + AC97_NABM_PO_CR, 0x00);
        outw(ac97_nabm_base + AC97_NABM_PO_SR, AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);
        outl(ac97_nabm_base + AC97_NABM_GLOB_STA, (1U << 6));

        if (stream_buf) {
            vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)stream_buf, (uint64_t)stream_pages);
            stream_buf   = NULL;
            stream_pages = 0;
        }
        stream_total = 0;
        stream_pos   = 0;

        next_bdl_idx = (uint8_t)(inb(ac97_nabm_base + AC97_NABM_PO_CIV) & 0x1FU);
        if (ac97_vra_avail && sample_rate > 0) {
            outw(ac97_nam_base + AC97_NAM_FRONT_DAC_RATE, (uint16_t)sample_rate);
        }
        outl(ac97_nabm_base + AC97_NABM_PO_BDBAR, ac97_bdl_phys);
    }

    uint32_t frame_pos = 0U;
    uint32_t queued_any = 0U;
    uint8_t  last_queued_idx = next_bdl_idx;

    while (frame_pos < total_frames) {
        uint8_t civ = (uint8_t)(inb(ac97_nabm_base + AC97_NABM_PO_CIV) & 0x1FU);
        uint8_t next_after = (uint8_t)((next_bdl_idx + 1U) % AC97_BDL_ENTRIES);
        if (ac97_playing && next_after == civ) break;

        uint32_t max_out_frames = AC97_BUF_BYTES / 4U;
        uint32_t take_frames = total_frames - frame_pos;
        if (take_frames > max_out_frames) take_frames = max_out_frames;

        uint8_t  idx = next_bdl_idx;
        int16_t* dst16 = (int16_t*)(void*)(*(ac97_buffers + idx));

        for (uint32_t f = 0U; f < take_frames; f++) {
            const uint8_t* src = pcm_data + ((frame_pos + f) * in_frame_bytes);
            int16_t l = 0, r = 0;
            if (bits == 8U) {
                l = (int16_t)(((int32_t)(*(src + 0)) - 128) << 8);
                r = (ch == 2U) ? (int16_t)(((int32_t)(*(src + 1)) - 128) << 8) : l;
            } else {
                l = (int16_t)((uint16_t)(*(src + 0)) | ((uint16_t)(*(src + 1)) << 8));
                r = (ch == 2U) ? (int16_t)((uint16_t)(*(src + 2)) | ((uint16_t)(*(src + 3)) << 8)) : l;
            }
            dst16[(f * 2U) + 0U] = l;
            dst16[(f * 2U) + 1U] = r;
        }

        uint32_t out_bytes = take_frames * 4U;
        ac97_bdl_entry_t* ent = ac97_bdl + idx;
        ent->phys_addr    = *(ac97_buf_phys + idx);
        ent->sample_count = (uint16_t)(out_bytes / 2U);
        ent->flags        = 0x8000U;

        last_queued_idx = idx;
        next_bdl_idx    = next_after;
        frame_pos      += take_frames;
        queued_any++;
    }

    if (queued_any > 0U) {
        outb(ac97_nabm_base + AC97_NABM_PO_LVI, last_queued_idx);
        uint16_t sr = inw(ac97_nabm_base + AC97_NABM_PO_SR);
        if (!ac97_playing) {
            ac97_playing = true;
            outw(ac97_nabm_base + AC97_NABM_PO_SR, AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);
            outb(ac97_nabm_base + AC97_NABM_PO_CR, AC97_CR_RPBM | AC97_CR_IOCE);
        } else if ((sr & 0x0003U) != 0U) {
            /* Maskinvaren stanset på forrige LVI — start strømmen umiddelbart igjen */
            outw(ac97_nabm_base + AC97_NABM_PO_SR, AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);
            outb(ac97_nabm_base + AC97_NABM_PO_CR, AC97_CR_RPBM | AC97_CR_IOCE);
        }
    }

    asm volatile ("pushq %0; popfq" :: "r"(eflags) : "memory", "cc");
}

static const audio_driver_t ac97_driver = {
    .name       = "Intel AC'97 PCI Audio",
    .play_pcm   = ac97_play_pcm,
    .stream_pcm = ac97_stream_pcm,
    .stop       = ac97_stop,
    .set_volume = ac97_set_volume,
    .is_playing = ac97_is_playing
};

void init_ac97_audio_driver(void) {
    uint8_t bus = 0, slot = 0, func = 0;
    if (!ac97_find_pci_device(&bus, &slot, &func)) return;

    /* Aktiver PCI I/O Space (bit 0) og Bus Master DMA (bit 2) */
    uint32_t cmd = pci_read32(bus, slot, func, 0x04);
    pci_write32(bus, slot, func, 0x04, cmd | 0x05U);

    uint32_t bar0 = pci_read32(bus, slot, func, 0x10);
    uint32_t bar1 = pci_read32(bus, slot, func, 0x14);
    uint32_t irq_reg = pci_read32(bus, slot, func, 0x3C);

    ac97_nam_base  = (uint16_t)(bar0 & 0xFFFCU);
    ac97_nabm_base = (uint16_t)(bar1 & 0xFFFCU);
    ac97_irq_line  = (uint8_t)(irq_reg & 0xFFU);

    if (ac97_nam_base == 0 || ac97_nabm_base == 0) return;

    uint64_t k_cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r"(k_cr3));

    /* Alloker 1 fysisk side for 32-entry BDL + 32 DMA-buffere med ekte fysiske DMA-adresser */
    uint64_t bdl_phys64 = pmm_alloc_page();
    if (bdl_phys64 == 0 || bdl_phys64 > 0xFFFFFFFFULL) return;
    ac97_bdl_phys = (uint32_t)bdl_phys64;
    ac97_bdl      = (ac97_bdl_entry_t*)(uintptr_t)bdl_phys64;

    for (uint32_t i = 0; i < AC97_BDL_ENTRIES; i++) {
        uint64_t v = vmm_alloker_sammenhengende_sider(AC97_BUF_PAGES);
        if (v == 0) return;
        uint64_t phys64 = vmm_virtuell_til_fysisk(k_cr3, v);
        if (phys64 == 0 || phys64 > 0xFFFFFFFFULL) return;
        *(ac97_buf_phys + i) = (uint32_t)phys64;
        *(ac97_buffers + i)  = (uint8_t*)(uintptr_t)v;
    }

    /* Cold Reset av AC'97 link og kodek */
outl(ac97_nabm_base + AC97_NABM_GLOB_CNT, 0x02U);
for (volatile int i = 0; i < 10000; i++);
outw(ac97_nam_base + AC97_NAM_RESET, 0x0001U);
/* Aktiver Variable Rate Audio (VRA) hvis maskinvaren støtter det */
uint16_t ext_id = inw(ac97_nam_base + AC97_NAM_EXT_AUDIO_ID);
if (ext_id & 0x0001U) {
uint16_t ext_ctrl = inw(ac97_nam_base + AC97_NAM_EXT_AUDIO_CTRL);
outw(ac97_nam_base + AC97_NAM_EXT_AUDIO_CTRL, ext_ctrl | 0x0001U);
ac97_vra_avail = true;
}
/* Koble oppdaget PCI IRQ-linje dynamisk */
if (ac97_irq_line > 0 && ac97_irq_line < 16) {
idt_set_gate(PIC_MASTER_OFFSET + ac97_irq_line, (uint64_t)(uintptr_t)ac97_irq_handler_asm, 0x08, 0x8E);
if (ac97_irq_line < 8) {
outb(0x21, inb(0x21) & (uint8_t)~(1U << ac97_irq_line));
} else {
outb(0x21, inb(0x21) & (uint8_t)~(1U << 2));
outb(0xA1, inb(0xA1) & (uint8_t)~(1U << (ac97_irq_line - 8)));
}
}
ac97_set_volume(230, 230);
audio_driver_register(&ac97_driver);
}
