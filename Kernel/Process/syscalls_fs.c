/* =======================================================================
 * COHAI-OS SYSCALL SLAVE: FILSYSTEM (UFS), EXEC & PRIVILEGIER
 * Fil: Kernel/Process/syscalls_fs.c
 * ======================================================================= */

typedef struct {
    ufs_entry_t* entries;
    uint32_t     max_entries;
    uint32_t     count;
} ufs_list_ctx_t;

static void ufs_list_dir_cb(const char* filename_83, uint8_t attr, uint32_t size_bytes, void* ctx) {
    ufs_list_ctx_t* lctx = (ufs_list_ctx_t*)ctx;
    if (!lctx || lctx->count >= lctx->max_entries || !filename_83) return;

    if (filename_83[0] == '.' &&
        (filename_83[1] == '\0' || (filename_83[1] == '.' && filename_83[2] == '\0'))) {
        return;
        }

        ufs_entry_t* ent = &lctx->entries[lctx->count++];
    int i = 0;
    while (filename_83[i] != '\0' && i < (UFS_MAX_NAME - 1)) {
        ent->name[i] = filename_83[i];
        i++;
    }
    ent->name[i]    = '\0';
    ent->size_bytes = size_bytes;
    ent->is_dir     = ((attr & 0x10) != 0);
}

static bool sys_er_beskyttet_systemsti(const char* path) {
    if (!path) return true;
    while (*path == '/') path++;

    const char* sys_dirs[3] = { "LIBSYS", "PROGRAMS", "CONFIG" };
    for (int d = 0; d < 3; d++) {
        const char* prefix = sys_dirs[d];
        int i = 0;
        bool match = true;
        while (prefix[i] != '\0') {
            char ca = path[i];
            if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
            if (ca != prefix[i]) {
                match = false;
                break;
            }
            i++;
        }
        if (match && (path[i] == '\0' || path[i] == '/')) return true;
    }
    return false;
}

static bool sys_verifiser_sudo_passord(const char* oppgitt_pw) {
    if (!oppgitt_pw || oppgitt_pw[0] == '\0') return false;

    char fasit[64];
    const char* default_pw = "cohai";
    int d = 0;
    while (default_pw[d] != '\0' && d < 63) {
        fasit[d] = default_pw[d];
        d++;
    }
    fasit[d] = '\0';

    uint32_t pages = 0;
    uint8_t* raw = disk_read_program_pages("/CONFIG/PASSWD.CFG", &pages);
    if (raw != NULL) {
        int pos = 0;
        while (pos < 63 && raw[pos] != '\0' && raw[pos] != '\r' && raw[pos] != '\n') {
            fasit[pos] = (char)raw[pos];
            pos++;
        }
        if (pos > 0) fasit[pos] = '\0';
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw, (uint64_t)pages);
    }

    int i = 0;
    while (fasit[i] != '\0' && oppgitt_pw[i] != '\0') {
        if (fasit[i] != oppgitt_pw[i]) return false;
        i++;
    }
    return (fasit[i] == '\0' && oppgitt_pw[i] == '\0');
}

static bool syscall_handle_fs(uint32_t syscall_num, uint32_t aktiv_pid,
                              bool er_root, thread_context_t* context) {
    switch (syscall_num) {
        case 40: { /* SYS_UFS_LIST_DIR */
            const char* path         = (const char*)vmm_oversett_bruker_peker(context->rbx);
            ufs_entry_t* out_entries = (ufs_entry_t*)vmm_oversett_bruker_peker(context->rcx);
            uint32_t max_entries     = context->rdx;

            if (path != NULL && out_entries != NULL && max_entries > 0) {
                ufs_list_ctx_t lctx = { out_entries, max_entries, 0 };
                int res = fat32_list_directory(path, ufs_list_dir_cb, &lctx);
                context->rax = (res >= 0) ? lctx.count : (uint64_t)-1;
            } else {
                context->rax = (uint64_t)-1;
            }
            return true;
        }
        case 41: { /* SYS_UFS_FILE_SIZE (eksakt byte-storrelse uten page-padding) */
            extern int fat32_get_file_size(const char *rel_path);
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            if (path != NULL) {
                int exact_sz = fat32_get_file_size(path);
                context->rax = (exact_sz >= 0) ? (uint64_t)(uint32_t)exact_sz : (uint64_t)-1;
            } else {
                context->rax = (uint64_t)-1;
            }
            return true;
        }
        case 42: { /* SYS_UFS_READ_FILE (eksakt byte-lengde + side-sikker kopiering) */
            extern int fat32_get_file_size(const char *rel_path);
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            uint64_t user_dst_vaddr = context->rcx;
            uint32_t max_b = context->rdx;

            if (path != NULL && user_dst_vaddr != 0 && max_b > 0) {
                int exact_sz = fat32_get_file_size(path);
                if (exact_sz == 0) {
                    context->rax = 0;
                    return true;
                }
                uint32_t pages = 0;
                uint8_t* raw = disk_read_program_pages(path, &pages);
                if (raw != NULL) {
                    uint32_t file_b  = (exact_sz > 0) ? (uint32_t)exact_sz : (pages * 4096U);
                    uint32_t to_copy = (file_b < max_b) ? file_b : max_b;
                    uint32_t copied  = 0;
                    int32_t  res     = (int32_t)to_copy;

                    while (copied < to_copy) {
                        uint64_t cur_vaddr = user_dst_vaddr + copied;
                        uint8_t* phys_dst  = (uint8_t*)vmm_oversett_bruker_peker(cur_vaddr);
                        if (!phys_dst) {
                            res = -1;
                            break;
                        }
                        uint32_t page_rem = 0x1000U - (cur_vaddr & 0x0FFFU);
                        uint32_t chunk = to_copy - copied;
                        if (chunk > page_rem) chunk = page_rem;

                        for (uint32_t i = 0; i < chunk; i++) {
                            phys_dst[i] = raw[copied + i];
                        }
                        copied += chunk;
                    }

                    vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw, (uint64_t)pages);
                    context->rax = (uint64_t)(int64_t)res;
                } else {
                    context->rax = (uint64_t)-1;
                }
            } else {
                context->rax = (uint64_t)-1;
            }
            return true;
        }
        case 43: { /* SYS_UFS_MAKE_DIR */
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            if (!path || (!er_root && sys_er_beskyttet_systemsti(path))) {
                context->rax = 0;
                return true;
            }
            context->rax = (make_dir(path) >= 0) ? 1 : 0;
            return true;
        }
        case 44: { /* SYS_UFS_DELETE_FILE */
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            if (!path || (!er_root && sys_er_beskyttet_systemsti(path))) {
                context->rax = 0;
                return true;
            }
            context->rax = (delete_file(path) >= 0) ? 1 : 0;
            return true;
        }
        case 45: { /* SYS_UFS_WRITE_FILE (side-for-side sikker VMM-kopiering) */
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            uint64_t user_vaddr = context->rcx;
            uint32_t size = (uint32_t)context->rdx;

            if (!path || (user_vaddr == 0 && size > 0) || (!er_root && sys_er_beskyttet_systemsti(path))) {
                context->rax = 0;
                return true;
            }

            uint8_t* kbuf = (uint8_t*)memory_manager_allocate((size > 0) ? size : 4U);
            if (!kbuf) {
                context->rax = 0;
                return true;
            }

            uint32_t copied = 0;
            bool ok_copy = true;
            while (copied < size) {
                uint64_t cur_vaddr = user_vaddr + copied;
                uint8_t* phys_src  = (uint8_t*)vmm_oversett_bruker_peker(cur_vaddr);
                if (!phys_src) {
                    ok_copy = false;
                    break;
                }
                uint32_t page_rem = 0x1000U - (cur_vaddr & 0x0FFFU);
                uint32_t chunk = size - copied;
                if (chunk > page_rem) chunk = page_rem;

                for (uint32_t i = 0; i < chunk; i++) {
                    kbuf[copied + i] = phys_src[i];
                }
                copied += chunk;
            }

            if (!ok_copy) {
                memory_manager_free(kbuf);
                context->rax = 0;
                return true;
            }

            int wr = write_file(path, kbuf, size);
            memory_manager_free(kbuf);
            context->rax = (wr >= 0) ? 1 : 0;
            return true;
        }
        case 50: { /* SYS_EXEC */
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rbx);
            bool want_root   = (context->rcx != 0);
            const char* pw   = (const char*)vmm_oversett_bruker_peker(context->rdx);

            if (want_root && !er_root && !sys_verifiser_sudo_passord(pw)) {
                context->rax = (uint64_t)-2;
                return true;
            }
            context->rax = process_request_launch(path, want_root) ? 1 : 0;
            return true;
        }
        case 51:
            context->rax = er_root ? 1 : 0;
            return true;
        case 52: {
            const char* pw = (const char*)vmm_oversett_bruker_peker(context->rbx);
            if (er_root) {
                context->rax = 1;
            } else if (sys_verifiser_sudo_passord(pw)) {
                context->rax = process_set_privileged(aktiv_pid, true) ? 1 : 0;
            } else {
                context->rax = 0;
            }
            return true;
        }
    }
    return false;
}
