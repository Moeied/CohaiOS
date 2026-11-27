#include "audio_driver.h"
#include "generell_io.h"
#include "memory_manager.h"
#include "idt.h"
#include "pic.h"
#include <stddef.h>

extern void     sb16_irq_handler_asm(void);
extern uint32_t vmm_alloker_sammenhengende_sider(uint32_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

/* SB16 DSP-porter (relativt til oppdaget base-port) */
#define SB16_MIXER_ADDR   0x04
#define SB16_MIXER_DATA   0x05
#define SB16_DSP_RESET    0x06
#define SB16_DSP_READ     0x0A
#define SB16_DSP_WRITE    0x0C
#define SB16_DSP_STATUS   0x0E
#define SB16_DSP_ACK_16   0x0F

/* SB16 DSP-kommandoer */
#define DSP_CMD_SET_RATE      0x41
#define DSP_CMD_SPEAKER_ON    0xD1
#define DSP_CMD_SPEAKER_OFF   0xD3
#define DSP_CMD_STOP_8        0xD0
#define DSP_CMD_STOP_16       0xD5

/* 16 KB (4 fysiske sider) DMA-buffer under 16 MB uten 64 KB-kryssing */
#define SB16_DMA_PAGES      8
#define SB16_DMA_BUF_BYTES  (SB16_DMA_PAGES * 4096)

static uint16_t sb16_base_port   = 0;
static uint8_t  sb16_irq_line    = 5;
static uint8_t  sb16_dma_ch_8    = 1;
static uint8_t  sb16_dma_ch_16   = 5;

static uint8_t* sb16_dma_buf     = NULL;
static uint32_t sb16_dma_phys    = 0;

static uint8_t* stream_copy_buf   = NULL;
static uint32_t stream_copy_pages = 0;
static uint32_t stream_total      = 0;
static uint32_t stream_pos        = 0;
static uint16_t stream_bits       = 16;
static uint16_t stream_channels   = 2;
static volatile bool stream_active = false;

static void dsp_write(uint8_t val) {
    for (uint32_t timeout = 0; timeout < 100000; timeout++) {
        if ((inb(sb16_base_port + SB16_DSP_WRITE) & 0x80) == 0) {
            outb(sb16_base_port + SB16_DSP_WRITE, val);
            return;
        }
    }
}

static bool dsp_reset(uint16_t base) {
    outb(base + SB16_DSP_RESET, 1);
    for (volatile int i = 0; i < 1000; i++);
    outb(base + SB16_DSP_RESET, 0);

    for (uint32_t timeout = 0; timeout < 100000; timeout++) {
        if (inb(base + SB16_DSP_STATUS) & 0x80) {
            if (inb(base + SB16_DSP_READ) == 0xAA) {
                return true;
            }
        }
    }
    return false;
}

static uint8_t mixer_read(uint8_t reg) {
    outb(sb16_base_port + SB16_MIXER_ADDR, reg);
    return inb(sb16_base_port + SB16_MIXER_DATA);
}

static void mixer_write(uint8_t reg, uint8_t val) {
    outb(sb16_base_port + SB16_MIXER_ADDR, reg);
    outb(sb16_base_port + SB16_MIXER_DATA, val);
}

static bool sb16_alloc_isa_dma_buffer(void) {
    if (sb16_dma_buf) return true;

    uint32_t rejected_addrs[16 + 16];
    uint32_t rejected_count = 0;

    while (rejected_count < 32) {
        uint32_t phys = vmm_alloker_sammenhengende_sider(SB16_DMA_PAGES);
        if (phys == 0) break;

        uint32_t end_phys = phys + SB16_DMA_BUF_BYTES - 1U;
        bool under_16mb   = (end_phys < 0x01000000U);
        bool same_64k_win = ((phys & 0xFFFF0000U) == (end_phys & 0xFFFF0000U));

        if (under_16mb && same_64k_win) {
            for (uint32_t i = 0; i < rejected_count; i++) {
                vmm_frigjor_sammenhengende_sider(*(rejected_addrs + i), SB16_DMA_PAGES);
            }
            sb16_dma_phys = phys;
            sb16_dma_buf  = (uint8_t*)(uintptr_t)phys;
            return true;
        }

        *(rejected_addrs + rejected_count) = phys;
        rejected_count++;
    }

    for (uint32_t i = 0; i < rejected_count; i++) {
        vmm_frigjor_sammenhengende_sider(*(rejected_addrs + i), SB16_DMA_PAGES);
    }
    return false;
}

static void sb16_program_dma_single(uint8_t channel, uint32_t phys_addr, uint32_t byte_len) {
    if (channel < 4) {
        static const uint8_t page_ports[] = { 0x87, 0x83, 0x81, 0x82 };
        uint16_t count = (uint16_t)(byte_len - 1U);

        outb(0x0A, 0x04 | channel);
        outb(0x0C, 0x00);
        outb(0x0B, 0x48 | channel); /* Single-Cycle Read (minne -> enhet) */
        outb(channel * 2, (uint8_t)(phys_addr & 0xFF));
        outb(channel * 2, (uint8_t)((phys_addr >> 8) & 0xFF));
        outb(*(page_ports + channel), (uint8_t)((phys_addr >> 16) & 0xFF));
        outb(channel * 2 + 1, (uint8_t)(count & 0xFF));
        outb(channel * 2 + 1, (uint8_t)((count >> 8) & 0xFF));
        outb(0x0A, channel);
    } else {
        static const uint8_t page_ports16[] = { 0x8F, 0x8B, 0x89, 0x8A };
        uint8_t ch = channel - 4;
        uint32_t word_addr = (phys_addr >> 1) & 0xFFFFU;
        uint16_t word_count = (uint16_t)((byte_len >> 1) - 1U);

        outb(0xD4, 0x04 | ch);
        outb(0xD8, 0x00);
        outb(0xD6, 0x48 | ch); /* Single-Cycle Read (minne -> enhet) */
        outb(0xC0 + ch * 4, (uint8_t)(word_addr & 0xFF));
        outb(0xC0 + ch * 4, (uint8_t)((word_addr >> 8) & 0xFF));
        outb(*(page_ports16 + ch), (uint8_t)((phys_addr >> 16) & 0xFE));
        outb(0xC2 + ch * 4, (uint8_t)(word_count & 0xFF));
        outb(0xC2 + ch * 4, (uint8_t)((word_count >> 8) & 0xFF));
        outb(0xD4, ch);
    }
}

static void sb16_start_next_block(void) {
    if (!stream_copy_buf || stream_pos >= stream_total) {
        stream_active = false;
        return;
    }

    uint32_t avail = stream_total - stream_pos;
    uint32_t chunk = (avail < SB16_DMA_BUF_BYTES) ? avail : SB16_DMA_BUF_BYTES;

    if (stream_bits == 16 && (chunk & 1U)) {
        chunk &= ~1U;
    }
    if (chunk == 0) {
        stream_active = false;
        return;
    }

    for (uint32_t i = 0; i < chunk; i++) {
        *(sb16_dma_buf + i) = *(stream_copy_buf + stream_pos + i);
    }
    stream_pos += chunk;

    bool is_stereo = (stream_channels >= 2);
    if (stream_bits == 16) {
        sb16_program_dma_single(sb16_dma_ch_16, sb16_dma_phys, chunk);
        uint16_t samples = (uint16_t)((chunk / 2U) - 1U);
        uint8_t mode = is_stereo ? 0x30 : 0x10;

        dsp_write(0xB0); /* 16-bit Single-Cycle DAC (stopper eksakt på siste sample) */
        dsp_write(mode);
        dsp_write((uint8_t)(samples & 0xFF));
        dsp_write((uint8_t)((samples >> 8) & 0xFF));
    } else {
        sb16_program_dma_single(sb16_dma_ch_8, sb16_dma_phys, chunk);
        uint16_t samples = (uint16_t)(chunk - 1U);
        uint8_t mode = is_stereo ? 0x20 : 0x00;

        dsp_write(0xC0); /* 8-bit Single-Cycle DAC */
        dsp_write(mode);
        dsp_write((uint8_t)(samples & 0xFF));
        dsp_write((uint8_t)((samples >> 8) & 0xFF));
    }
}

void sb16_irq_handler(void) {
    uint8_t irq_status = mixer_read(0x82);
    if ((irq_status & 0x02) || stream_bits == 16) {
        (void)inb(sb16_base_port + SB16_DSP_ACK_16);
    }
    if ((irq_status & 0x01) || stream_bits == 8) {
        (void)inb(sb16_base_port + SB16_DSP_STATUS);
    }

    if (stream_active) {
        sb16_start_next_block();
    }

    outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

static void sb16_stop(void) {
    if (sb16_base_port == 0) return;
    stream_active = false;
    dsp_write(DSP_CMD_STOP_8);
    dsp_write(DSP_CMD_STOP_16);
    dsp_write(DSP_CMD_SPEAKER_OFF);

    if (stream_copy_buf) {
        vmm_frigjor_virtuelle_sider(stream_copy_buf, stream_copy_pages);
        stream_copy_buf   = NULL;
        stream_copy_pages = 0;
    }
    stream_total = 0;
    stream_pos   = 0;
}

static void sb16_play_pcm(const uint8_t* pcm_data,
                          uint32_t size,
                          uint32_t sample_rate,
                          uint16_t channels,
                          uint16_t bits_per_sample) {
    if (sb16_base_port == 0 || !sb16_dma_buf || !pcm_data || size == 0) return;

    sb16_stop();

    uint32_t pages = (size + PAGE_SIZE - 1U) / PAGE_SIZE;
    uint8_t* copy = (uint8_t*)vmm_alloker_virtuelle_sider(pages);
    if (!copy) return;

    for (uint32_t i = 0; i < size; i++) {
        *(copy + i) = *(pcm_data + i);
    }

    stream_copy_buf   = copy;
    stream_copy_pages = pages;
    stream_total      = size;
    stream_pos        = 0;
    stream_bits       = (bits_per_sample == 8) ? 8 : 16;
    stream_channels   = (channels >= 2) ? 2 : 1;
    stream_active     = true;

    dsp_write(DSP_CMD_SPEAKER_ON);

    dsp_write(DSP_CMD_SET_RATE);
    dsp_write((uint8_t)((sample_rate >> 8) & 0xFF));
    dsp_write((uint8_t)(sample_rate & 0xFF));

    sb16_start_next_block();
                          }

                          static void sb16_set_volume(uint8_t left, uint8_t right) {
                              if (sb16_base_port == 0) return;
                              uint8_t val = ((left >> 3) << 4) | (right >> 3);
                              mixer_write(0x22, val);
                              mixer_write(0x04, val);
                          }

                          static bool sb16_is_playing(void) {
                              return stream_active;
                          }

                          static const audio_driver_t sb16_driver = {
                              .name       = "Sound Blaster 16",
                              .play_pcm   = sb16_play_pcm,
                              .stop       = sb16_stop,
                              .set_volume = sb16_set_volume,
                              .is_playing = sb16_is_playing
                          };

                          void init_sb16_audio_driver(void) {
                              static const uint16_t candidate_ports[] = { 0x220, 0x240, 0x260, 0x280 };
                              uint16_t detected_port = 0;

                              for (uint32_t i = 0; i < 4; i++) {
                                  uint16_t p = *(candidate_ports + i);
                                  if (dsp_reset(p)) {
                                      detected_port = p;
                                      break;
                                  }
                              }

                              if (detected_port == 0) return;
                              sb16_base_port = detected_port;

                              if (!sb16_alloc_isa_dma_buffer()) {
                                  sb16_base_port = 0;
                                  return;
                              }

                              mixer_write(0x80, 0x02);
                              sb16_irq_line = 5;

                              uint8_t dma_mask = mixer_read(0x81);
                              if (dma_mask & 0x01)      sb16_dma_ch_8 = 0;
                              else if (dma_mask & 0x08) sb16_dma_ch_8 = 3;
                              else                      sb16_dma_ch_8 = 1;

                              if (dma_mask & 0x20)      sb16_dma_ch_16 = 5;
                              else if (dma_mask & 0x40) sb16_dma_ch_16 = 6;
                              else if (dma_mask & 0x80) sb16_dma_ch_16 = 7;
                              else                      sb16_dma_ch_16 = 5;

                              static const uint8_t sb16_valid_irqs[] = { 5, 7, 10 };
                              for (uint32_t i = 0; i < 3; i++) {
                                  uint8_t irq = *(sb16_valid_irqs + i);
                                  idt_set_gate(PIC_MASTER_OFFSET + irq, (uint64_t)(uintptr_t)sb16_irq_handler_asm, 0x08, 0x8E);
                                  if (irq < 8) {
                                      outb(0x21, inb(0x21) & (uint8_t)~(1U << irq));
                                  } else {
                                      outb(0x21, inb(0x21) & (uint8_t)~(1U << 2));
                                      outb(0xA1, inb(0xA1) & (uint8_t)~(1U << (irq - 8)));
                                  }
                              }
                              sb16_set_volume(220, 220);
                              audio_driver_register(&sb16_driver);
                          }
