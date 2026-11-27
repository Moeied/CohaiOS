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
            uint32_t* out_rgba_buf = (uint32_t*)vmm_oversett_bruker_peker(context->rcx);
            if (!out_rgba_buf || context->rdx == 0) {
                context->rax = (uint64_t)-1;
            } else {
                context->rax = (uint32_t)media_read_next_frame((int)context->rbx, out_rgba_buf, context->rdx);
            }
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
