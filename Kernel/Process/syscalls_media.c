/* =======================================================================
 * COHAI-OS SYSCALL SLAVE: UNIFIED MEDIA & VIDEO CODECS
 * Fil: Kernel/Process/syscalls_media.c
 * ======================================================================= */

static bool syscall_handle_media(uint32_t syscall_num, thread_context_t* context) {
    switch (syscall_num) {
        case 60: {
            const char* path       = (const char*)vmm_oversett_bruker_peker(context->rbx);
            media_info_t* out_info = (media_info_t*)vmm_oversett_bruker_peker(context->rcx);
            if (!path || *path == '\0') {
                context->rax = (uint64_t)-1;
            } else {
                context->rax = (uint32_t)media_open(path, out_info);
            }
            return true;
        }
        case 61: {
            static uint32_t* k_video_frame_buf = NULL;
            if (k_video_frame_buf == NULL) {
                k_video_frame_buf = (uint32_t*)memory_manager_allocate(640U * 480U * 4U);
                if (!k_video_frame_buf) {
                    context->rax = (uint64_t)-1;
                    return true;
                }
            }
            uint64_t user_vaddr = context->rcx;
            uint64_t max_pixels = context->rdx;
            if (user_vaddr == 0ULL || max_pixels == 0ULL) {
                context->rax = (uint64_t)-1;
                return true;
            }
            uint64_t capped_pixels = (max_pixels > (640ULL * 480ULL)) ? (640ULL * 480ULL) : max_pixels;
            int res = media_read_next_frame((int)context->rbx, k_video_frame_buf, (uint32_t)capped_pixels);
            if (res > 0) {
                uint64_t total_bytes = capped_pixels * 4ULL;
                const uint8_t* src = (const uint8_t*)k_video_frame_buf;
                uint64_t copied = 0ULL;
                while (copied < total_bytes) {
                    uint64_t cur_vaddr = user_vaddr + copied;
                    uint8_t* dst_page = (uint8_t*)vmm_oversett_bruker_peker(cur_vaddr);
                    if (!dst_page) break;
                    uint64_t page_off = cur_vaddr & 0xFFFULL;
                    uint64_t chunk = 0x1000ULL - page_off;
                    if (chunk > (total_bytes - copied)) chunk = total_bytes - copied;
                    for (uint64_t b = 0ULL; b < chunk; b++) {
                        dst_page[b] = src[copied + b];
                    }
                    copied += chunk;
                }
            }
            context->rax = (uint32_t)res;
            return true;
        }
        case 62:
            media_close((int)context->rbx);
            context->rax = 1;
            return true;
        case 63: {
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            if (!path || *path == '\0') {
                context->rax = 0;
            } else {
                context->rax = media_play_audio(path) ? 1 : 0;
            }
            return true;
        }
    }
    return false;
}
