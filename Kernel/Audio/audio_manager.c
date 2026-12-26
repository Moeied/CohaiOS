#include "audio_manager.h"
#include "memory_manager.h"
#include "lib_loader.h"
#include "libaudio.h"
#include "libaudio_codec.h"
#include "disk_manager.h"
#include <stddef.h>

static const audio_driver_t* active_audio_driver = NULL;
static libaudio_interface_t* cached_chief        = NULL;
static bool codecs_discovered                    = false;

typedef struct {
    uint32_t total_bytes;
    uint32_t magic;
} kaud_alloc_header_t;

#define KAUD_ALLOC_MAGIC 0x4B415544U /* "KAUD" */

extern uint32_t vmm_alloker_sammenhengende_sider(uint32_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

static void* kaud_alloc(uint64_t bytes) {
    if (bytes == 0) return NULL;
    uint32_t total = bytes + sizeof(kaud_alloc_header_t);
    kaud_alloc_header_t* hdr = NULL;

    if (total >= 4096) {
        uint32_t sider = (total + 4095) / 4096;
        hdr = (kaud_alloc_header_t*)(uintptr_t)vmm_alloker_sammenhengende_sider((uint64_t)sider);
        if (hdr) hdr->total_bytes = sider * 4096;
    } else {
        hdr = (kaud_alloc_header_t*)memory_manager_allocate(total);
        if (hdr) hdr->total_bytes = total;
    }

    if (!hdr) return NULL;
    hdr->magic = KAUD_ALLOC_MAGIC;
    return (void*)(hdr + 1);
}

static void kaud_free(void* ptr) {
    if (!ptr) return;
    kaud_alloc_header_t* hdr = ((kaud_alloc_header_t*)ptr) - 1;
    if (hdr->magic != KAUD_ALLOC_MAGIC) return;

    uint32_t total = hdr->total_bytes;
    hdr->magic = 0;

    if (total >= 4096) {
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)hdr, (uint64_t)(total / 4096));
    } else {
        memory_manager_free(hdr);
    }
}

/* Callback som fanger opp alle AUD_*.ELF fagbiblioteker i /LibSys/ */
static void audio_discover_codec_cb(const char* filename_83, uint8_t attr, uint32_t size_bytes, void* ctx) {
    (void)size_bytes;
    if ((attr & 0x10) != 0 || !filename_83 || !ctx) return;

    int len = 0;
    while (*(filename_83 + len) != '\0') len++;
    if (len < 9) return;

    bool is_aud   = (len >= 9 && filename_83[0] == 'A' && filename_83[1] == 'U' && filename_83[2] == 'D' && filename_83[3] == '_');
    bool is_codec = (len >= 11 && filename_83[0] == 'C' && filename_83[1] == 'O' && filename_83[2] == 'D' && filename_83[3] == 'E' && filename_83[4] == 'C' && filename_83[5] == '_');
    if (!is_aud && !is_codec) {
        return;
    }
    if (*(filename_83 + len - 4) != '.' || *(filename_83 + len - 3) != 'E' ||
        *(filename_83 + len - 2) != 'L' || *(filename_83 + len - 1) != 'F') {
        return;
    }

    char lib_name[16 + 16];
    int name_len = len - 4;
    if (name_len > 31) name_len = 31;
    for (int i = 0; i < name_len; i++) {
        *(lib_name + i) = *(filename_83 + i);
    }
    *(lib_name + name_len) = '\0';

    libaudio_interface_t* libaudio = (libaudio_interface_t*)ctx;
    libaudio_codec_t* codec = (libaudio_codec_t*)lib_loader_hent_bibliotek(lib_name, sizeof(libaudio_codec_t));
    if (codec && libaudio->register_codec) {
        libaudio_allocator_t alloc = { .alloc = kaud_alloc, .free = kaud_free };
        libaudio->register_codec(codec, &alloc);
    }
}

static libaudio_interface_t* audio_get_chief(void) {
    if (cached_chief) return cached_chief;

    libaudio_interface_t* libaudio = (libaudio_interface_t*)lib_loader_hent_bibliotek("libaudio", sizeof(libaudio_interface_t));
    if (!libaudio || libaudio->abi_version != LIBAUDIO_ABI_VERSION) return NULL;

    cached_chief = libaudio;

    if (!codecs_discovered) {
        codecs_discovered = true;
        fat32_list_directory("/LibSys", audio_discover_codec_cb, cached_chief);
    }
    return cached_chief;
}

void audio_driver_register(const audio_driver_t* driver) {
    if (driver) {
        active_audio_driver = driver;
    }
}

const audio_driver_t* audio_driver_get_active(void) {
    return active_audio_driver;
}

void audio_manager_init(void) {
    (void)audio_get_chief();
}

bool audio_play_pcm(const uint8_t* pcm_data,
                    uint32_t size,
                    uint32_t sample_rate,
                    uint16_t channels,
                    uint16_t bits_per_sample) {
    if (!active_audio_driver || !active_audio_driver->play_pcm) return false;
    if (!pcm_data || size == 0 || sample_rate == 0) return false;

    active_audio_driver->play_pcm(pcm_data, size, sample_rate, channels, bits_per_sample);
    return true;
}

bool audio_stream_pcm(const uint8_t* pcm_data,
                      uint32_t size,
                      uint32_t sample_rate,
                      uint16_t channels,
                      uint16_t bits_per_sample) {
    if (!active_audio_driver || !pcm_data || size == 0 || sample_rate == 0) return false;
    if (active_audio_driver->stream_pcm) {
        active_audio_driver->stream_pcm(pcm_data, size, sample_rate, channels, bits_per_sample);
        return true;
    }
    if (active_audio_driver->play_pcm) {
        active_audio_driver->play_pcm(pcm_data, size, sample_rate, channels, bits_per_sample);
        return true;
    }
    return false;
}

bool audio_play_buffer(const uint8_t* file_data, uint32_t file_size) {
    if (!active_audio_driver || !file_data || file_size == 0) return false;

    libaudio_interface_t* libaudio = audio_get_chief();
    if (!libaudio || !libaudio->decode_auto || !libaudio->free_clip) return false;

    libaudio_allocator_t alloc = {
        .alloc = kaud_alloc,
        .free  = kaud_free
    };

    libaudio_clip_t* clip = libaudio->decode_auto(file_data, file_size, &alloc);
    if (!clip) return false;

    libaudio_clip_t* play_clip = clip;
    if (clip->bits_per_sample != 8 && clip->bits_per_sample != 16) {
        if (!libaudio->convert_pcm) {
            libaudio->free_clip(clip, &alloc);
            return false;
        }
        play_clip = libaudio->convert_pcm(clip, clip->sample_rate, clip->channels, 16, &alloc);
        libaudio->free_clip(clip, &alloc);
        if (!play_clip) return false;
    }

    bool ok = audio_play_pcm(play_clip->pcm_data,
                             play_clip->data_bytes,
                             play_clip->sample_rate,
                             play_clip->channels,
                             play_clip->bits_per_sample);

    libaudio->free_clip(play_clip, &alloc);
    return ok;
}

bool audio_play_file(const char* filepath) {
    if (!filepath || *filepath == '\0') return false;

    uint32_t pages = 0;
    uint8_t* file_buf = disk_read_program_pages(filepath, &pages);
    if (!file_buf) return false;

    bool ok = audio_play_buffer(file_buf, pages * 4096);
    vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)file_buf, (uint64_t)pages);
    return ok;
}

void audio_stop(void) {
    if (active_audio_driver && active_audio_driver->stop) {
        active_audio_driver->stop();
    }
}

void audio_set_volume(uint8_t left, uint8_t right) {
    if (active_audio_driver && active_audio_driver->set_volume) {
        active_audio_driver->set_volume(left, right);
    }
}

bool audio_is_playing(void) {
    if (active_audio_driver && active_audio_driver->is_playing) {
        return active_audio_driver->is_playing();
    }
    return false;
}

