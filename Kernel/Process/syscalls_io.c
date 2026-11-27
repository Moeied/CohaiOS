/* =======================================================================
 * COHAI-OS SYSCALL SLAVE: I/O, LYD & NETTVERK
 * Fil: Kernel/Process/syscalls_io.c
 * ======================================================================= */

static bool syscall_handle_io(uint32_t syscall_num, uint32_t aktiv_pid,
                              volatile shared_bridge_t* box, bool er_root,
                              thread_context_t* context) {
    switch (syscall_num) {
        case 11: {
            if (box == NULL) return true;
            extern int32_t mouse_driver_get_x(void);
            extern int32_t mouse_driver_get_y(void);
            extern bool    mouse_driver_is_left_pressed(void);
            extern bool    mouse_driver_is_right_pressed(void);
            extern bool    mouse_driver_is_middle_pressed(void);
            extern int32_t mouse_driver_consume_wheel_delta(void);

            box->io.mouse_x           = mouse_driver_get_x();
            box->io.mouse_y           = mouse_driver_get_y();
            box->io.left_pressed      = mouse_driver_is_left_pressed() ? 1 : 0;
            box->io.right_pressed     = mouse_driver_is_right_pressed() ? 1 : 0;
            box->io.middle_pressed    = mouse_driver_is_middle_pressed() ? 1 : 0;
            box->io.mouse_wheel_delta += mouse_driver_consume_wheel_delta();

            Window* eier_win = syscall_finn_vindu_for_pid(aktiv_pid);
            if (eier_win != NULL) {
                box->io.win_width  = eier_win->width;
                box->io.win_height = eier_win->height;
            }

            uint32_t focused_pid = window_manager_get_focused_pid();
            if (aktiv_pid != 0 && (focused_pid == 0 || aktiv_pid == focused_pid) && box->io.nytt_tastetrykk == 0) {
                uint8_t sc = 0;
                if (keyboard_pop_user_scancode(&sc)) {
                    box->io.siste_scancode  = sc;
                    box->io.nytt_tastetrykk = 1;
                }
            }
            return true;
        }

        case 20: {
            const char* sti = (const char*)vmm_oversett_bruker_peker(context->rbx);
            context->rax = (sti != NULL && audio_play_file(sti)) ? 1 : 0;
            return true;
        }
        case 21:
            audio_stop();
            context->rax = 1;
            return true;
        case 22:
            audio_set_volume((uint8_t)context->rbx, (uint8_t)context->rcx);
            context->rax = 1;
            return true;
        case 30: {
            net_status_t* status_ptr = (net_status_t*)vmm_oversett_bruker_peker(context->rbx);
            if (status_ptr != NULL) {
                network_get_status(status_ptr);
                context->rax = 1;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 31:
            if (!er_root) {
                context->rax = 0;
                return true;
            }
            context->rax = network_dhcp_discover() ? 1 : 0;
            return true;
        case 32:
            context->rax = (uint32_t)network_ping(context->rbx, context->rcx);
            return true;

        case 33: { /* SYS_NET_HTTP_FETCH / GET:
            * Modus A (dynamisk): ebx=url, ecx=0, edx=0 -> laster ned dynamisk og returnerer eksakt byte-lengde
            * Modus B (legacy):   ebx=url, ecx=out_buf, edx=max_len -> kopierer opptil max_len */
            const char* url_user = (const char*)vmm_oversett_bruker_peker(context->rbx);
            uint64_t user_buf_vaddr = context->rcx;
            uint32_t max_len = (uint32_t)context->rdx;

            if (!url_user) {
                context->rax = (uint64_t)(int64_t)-1;
                return true;
            }

            char k_url[256];
            uint32_t u = 0;
            while (u + 1 < sizeof(k_url) && url_user[u] != '\0') {
                k_url[u] = url_user[u];
                u++;
            }
            k_url[u] = '\0';

            int32_t bytes = network_http_fetch_dynamic(k_url);
            if (bytes < 0) {
                context->rax = (uint64_t)(int64_t)bytes;
                return true;
            }

            /* Modus A: Kun hent og returner dynamisk størrelse (ingen 128 KB-begrensning) */
            if (user_buf_vaddr == 0) {
                context->rax = (uint64_t)(int64_t)bytes;
                return true;
            }

            /* Modus B: Bakoverkompatibel direkte kopiering hvis out_buf ble oppgitt */
            if (max_len < 2) {
                network_http_clear_staged();
                context->rax = (uint64_t)(int64_t)bytes;
                return true;
            }

            uint32_t staged_len = 0;
            uint8_t* staged_buf = network_http_get_staged(&staged_len);
            if (!staged_buf) {
                context->rax = (uint64_t)(int64_t)bytes;
                return true;
            }

            uint32_t copy_len = staged_len;
            if (copy_len > max_len - 1U) copy_len = max_len - 1U;

            uint32_t copied = 0;
            while (copied <= copy_len) {
                uint64_t cur_vaddr = user_buf_vaddr + copied;
                uint8_t* phys_dst  = (uint8_t*)vmm_oversett_bruker_peker(cur_vaddr);
                if (!phys_dst) {
                    copy_len = 0;
                    bytes = -1;
                    break;
                }
                uint32_t page_rem = 0x1000U - (cur_vaddr & 0x0FFFU);
                uint32_t chunk = (copy_len + 1U) - copied;
                if (chunk > page_rem) chunk = page_rem;

                for (uint32_t i = 0; i < chunk; i++) {
                    uint32_t idx = copied + i;
                    phys_dst[i] = (idx < copy_len) ? staged_buf[idx] : '\0';
                }
                copied += chunk;
            }

            network_http_clear_staged();
            context->rax = (uint64_t)(int64_t)((bytes < 0) ? -1 : (int32_t)copy_len);
            return true;
        }

        case 34: { /* SYS_NET_HTTP_READ_STAGED: ebx=out_buf, ecx=buf_cap -> eax=bytes_copied (-1 ved feil) */
            extern uint32_t network_http_get_staged_len(void);
            extern uint32_t network_http_copy_staged_range(uint32_t offset, uint8_t* dst, uint32_t len);

            uint64_t user_buf_vaddr = context->rbx;
            uint32_t buf_cap = (uint32_t)context->rcx;
            uint32_t staged_len = network_http_get_staged_len();

            if (user_buf_vaddr == 0 || buf_cap == 0 || staged_len == 0) {
                network_http_clear_staged();
                context->rax = (uint64_t)(int64_t)-1;
                return true;
            }

            uint32_t copy_len = staged_len;
            if (copy_len > buf_cap - 1U) copy_len = buf_cap - 1U;

            uint32_t copied = 0;
            int32_t result = (int32_t)copy_len;

            while (copied < copy_len) {
                uint64_t cur_vaddr = user_buf_vaddr + copied;
                uint8_t* phys_dst  = (uint8_t*)vmm_oversett_bruker_peker(cur_vaddr);
                if (!phys_dst) {
                    result = -1;
                    break;
                }
                uint32_t page_rem = 0x1000U - (cur_vaddr & 0x0FFFU);
                uint32_t chunk = copy_len - copied;
                if (chunk > page_rem) chunk = page_rem;

                network_http_copy_staged_range(copied, phys_dst, chunk);
                copied += chunk;
            }

            if (result >= 0) {
                uint8_t* term_dst = (uint8_t*)vmm_oversett_bruker_peker(user_buf_vaddr + copy_len);
                if (term_dst) *term_dst = '\0';
            }

            network_http_clear_staged();
            context->rax = (uint64_t)(int64_t)result;
            return true;
        }
    }
    return false;
}
