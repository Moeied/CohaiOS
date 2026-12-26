/* =======================================================================
 * COHAI-OS SYSCALL SLAVE: GUI, VINDUER, KOMPONENTER & TREEVIEW (DEL 1/2)
 * Fil: Kernel/Process/syscalls_gui.c
 * ======================================================================= */


static char* syscall_dup_user_str(uint64_t user_ptr, uint32_t max_len) {
const char* src = (const char*)vmm_oversett_bruker_peker(user_ptr);
if (!src) return NULL;
uint32_t len = 0;
while (src[len] != 0 && len < max_len) len++;
char* dst = (char*)memory_manager_allocate(len + 1U);
if (!dst) return NULL;
for (uint32_t i = 0; i < len; i++) dst[i] = src[i];
dst[len] = 0;
return dst;
}


static void userland_win_bar_event(Window* win, uint32_t event_type, uint32_t item_id) {
    if (!win || win->owner_pid == 0U) return;
    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(win->owner_pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = event_type;
        pbox->io.win_alloc_id   = item_id;
    }
}

static Widget* finn_tekstwidget_for_pid(uint32_t pid) {
    Window* win = syscall_finn_vindu_for_pid(pid);
    if (win != NULL && win->children_head != NULL) {
        ChildNode* child = win->children_head;
        while (child != NULL) {
            if (child->type == CHILD_TYPE_WIDGET && child->ptr != NULL) {
                Widget* w = (Widget*)child->ptr;
                if (w->type == WIDGET_TYPE_TEXTBOX || w->type == WIDGET_TYPE_GENERIC) {
                    return w;
                }
            }
            child = child->next;
        }
    }
    if (window_manager_aktiv_widget != NULL) return window_manager_aktiv_widget;
    return NULL;
}

static void textbox_append_char(Widget* w, char c) {
    if (!w) return;
    uint32_t len = w->tekst_lengde;

    if (c == '\b') {
        if (len > 0 && w->input_tekst != NULL) {
            w->input_tekst[len - 1] = '\0';
            w->tekst_lengde = len - 1;
            window_manager_needs_update = true;
        }
        return;
    }

    if (w->input_tekst == NULL || len + 4 >= w->buffer_kapasitet) {
        uint32_t ny_kapasitet = (w->buffer_kapasitet == 0) ? 512 : (w->buffer_kapasitet * 2);
        char* nytt_buffer = (char*)memory_manager_allocate(ny_kapasitet);
        if (nytt_buffer != NULL) {
            if (w->input_tekst != NULL) {
                for (uint32_t i = 0; i < len; i++) nytt_buffer[i] = w->input_tekst[i];
                memory_manager_free(w->input_tekst);
            }
            w->input_tekst = nytt_buffer;
            w->buffer_kapasitet = ny_kapasitet;
        }
    }

    if (w->input_tekst != NULL) {
        w->input_tekst[len] = c;
        w->input_tekst[len + 1] = '\0';
        w->tekst_lengde = len + 1;
        window_manager_needs_update = true;
    }
}

/* Callbacks som rapporterer widget-hendelser tilbake til Ring 3 prosessbro */
static void userland_btn_click(Widget* self, void* user_data) {
    if (!self) return;
    uint32_t pid = (uint32_t)(uintptr_t)user_data;
    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = 1; /* Button Click */
        pbox->io.win_alloc_id   = self->id;
    }
}

static void userland_tree_select(Widget* self, TreeNode* node, void* user_data) {
    (void)node;
    if (!self) return;
    uint32_t pid = (uint32_t)(uintptr_t)user_data;
    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = 2; /* Tree/List Select */
        pbox->io.win_alloc_id   = self->id;
    }
}

static void userland_tree_activate(Widget* self, TreeNode* node, void* user_data) {
    (void)node;
    if (!self) return;
    uint32_t pid = (uint32_t)(uintptr_t)user_data;
    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = 3; /* Tree/List Double-Click / Activate */
        pbox->io.win_alloc_id   = self->id;
    }
}

/* Bygg full VFS-sti fra valgt TreeNode oppover via parent-pekere */
static void syscall_bygg_node_sti(TreeNode* node, char* out_buf, uint32_t max_len) {
    if (!node || !out_buf || max_len == 0) return;

    TreeNode* chain[32];
    int depth = 0;
    TreeNode* cur = node;
    while (cur != NULL && depth < 32) {
        chain[depth++] = cur;
        cur = cur->parent;
    }

    uint32_t pos = 0;
    if (pos + 1 < max_len) out_buf[pos++] = '/';

    for (int i = depth - 1; i >= 0; i--) {
        const char* name = chain[i]->text;
        if (!name || name[0] == '\0' || (name[0] == '/' && name[1] == '\0')) continue;

        if (pos > 1 && pos + 1 < max_len) {
            out_buf[pos++] = '/';
        }
        int j = 0;
        while (name[j] != '\0' && pos + 1 < max_len) {
            out_buf[pos++] = name[j++];
        }
    }
    out_buf[pos] = '\0';
}

/* Frigjør alle noder i en TreeView / ListView rekursivt */
static void syscall_tree_free_recursive(TreeNode* node) {
    if (!node) return;
    syscall_tree_free_recursive(node->first_child);
    syscall_tree_free_recursive(node->next_sibling);
    if (node->text != NULL) {
        memory_manager_free(node->text);
    }
    memory_manager_free(node);
}

static void syscall_tree_clear(Widget* w) {
    if (!w) return;
    syscall_tree_free_recursive(w->tree_root);
    w->tree_root     = NULL;
    w->selected_node = NULL;
    w->scroll_offset = 0;
    w->total_items   = 0;
}


static void mb_user_result_cb(uint32_t res, void* user_data) {
    uint32_t pid = (uint32_t)(uintptr_t)user_data;
    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = 8U; /* WIDGET_EVENT_MSGBOX_RESULT */
        pbox->io.win_alloc_id   = res;
    }
}

bool syscall_handle_gui(uint32_t syscall_num, uint32_t aktiv_pid,
                               volatile shared_bridge_t* box, thread_context_t* context) {
    static uint32_t next_user_widget_id = 1;

    switch (syscall_num) {
        case 1:
            if (box) sys_draw_pixel(box->gfx.x, box->gfx.y, box->gfx.color);
            return true;
        case 92: { /* SYS_GFX_BLIT_RECT: bulk-blit av RGBA-videoramme i ett eneste syscall */
            if (!box) return true;
            const uint32_t* src = (const uint32_t*)vmm_oversett_bruker_peker(context->rbx);
            uint32_t dx     = box->gfx.x;
            uint32_t dy     = box->gfx.y;
            uint32_t w      = box->gfx.size;
            uint32_t h      = box->gfx.y2;
            uint32_t stride = box->gfx.color;
            if (!src || w == 0U || h == 0U || w > 1024U || h > 768U || stride < w) return true;
            for (uint32_t row = 0U; row < h; row++) {
                const uint32_t* rptr = src + (row * stride);
                for (uint32_t col = 0U; col < w; col++) {
                    sys_draw_pixel(dx + col, dy + row, *(rptr + col));
                }
            }
            return true;
        }
        case 2:
            if (box) draw_rect(box->gfx.x, box->gfx.y, box->gfx.size, box->gfx.size, box->gfx.color);
            return true;
        case 3:
            if (box) draw_line((int32_t)box->gfx.x, (int32_t)box->gfx.y, (int32_t)box->gfx.size, (int32_t)box->gfx.y2, box->gfx.color);
            return true;
        case 93: { /* SYS_WIN_BLIT_CANVAS: valgfritt offscreen-canvas per vindu (side-for-side trygg) */
            if (!box || !aktivt_vindu) return true;
            uint64_t user_vaddr = context->rbx;
            uint32_t rel_x = box->gfx.x;
            uint32_t rel_y = box->gfx.y;
            uint32_t w     = box->gfx.size;
            uint32_t h     = box->gfx.y2;

            if (user_vaddr == 0ULL || w == 0U || h == 0U || w > 1024U || h > 768U) {
                if (aktivt_vindu->canvas_buf != NULL) {
                    memory_manager_free(aktivt_vindu->canvas_buf);
                    aktivt_vindu->canvas_buf = NULL;
                }
                aktivt_vindu->canvas_w = 0U;
                aktivt_vindu->canvas_h = 0U;
                window_manager_needs_update = true;
                return true;
            }

            uint32_t total_px = w * h;
            if (aktivt_vindu->canvas_buf == NULL || aktivt_vindu->canvas_w != w || aktivt_vindu->canvas_h != h) {
                if (aktivt_vindu->canvas_buf != NULL) {
                    memory_manager_free(aktivt_vindu->canvas_buf);
                    aktivt_vindu->canvas_buf = NULL;
                }
                aktivt_vindu->canvas_buf = (uint32_t*)memory_manager_allocate(total_px * 4U);
                if (!aktivt_vindu->canvas_buf) {
                    aktivt_vindu->canvas_w = 0U;
                    aktivt_vindu->canvas_h = 0U;
                    return true;
                }
                aktivt_vindu->canvas_w = w;
                aktivt_vindu->canvas_h = h;
            }

            aktivt_vindu->canvas_x = rel_x;
            aktivt_vindu->canvas_y = rel_y;

            uint8_t* dst = (uint8_t*)aktivt_vindu->canvas_buf;
            uint64_t total_bytes = (uint64_t)total_px * 4ULL;
            uint64_t copied = 0ULL;
            while (copied < total_bytes) {
                uint64_t cur_vaddr = user_vaddr + copied;
                const uint8_t* src_page = (const uint8_t*)vmm_oversett_bruker_peker(cur_vaddr);
                if (!src_page) break;
                uint64_t page_off = cur_vaddr & 0xFFFULL;
                uint64_t chunk = 0x1000ULL - page_off;
                if (chunk > (total_bytes - copied)) chunk = total_bytes - copied;
                for (uint64_t b = 0ULL; b < chunk; b++) {
                    dst[copied + b] = src_page[b];
                }
                copied += chunk;
            }
            window_manager_needs_update = true;
            return true;
        }
        case 5: { /* SYS_GFX_FLUSH */
            extern void vga_backbuffer_flush(void);
            vga_backbuffer_flush();
            return true;
        }
        case 4: {
            const char* str = (const char*)vmm_oversett_bruker_peker(context->rbx);
            if (str != NULL) print_streng(context->rcx, context->rdx, str, context->rsi);
            return true;
        }
        case 6: {
            if (!box) return true;
            const char* title = (const char*)vmm_oversett_bruker_peker(box->gfx.str_ptr);
            if (!title) title = "Terminal";

            Window* nytt_vindu = window_manager_create_window(box->gfx.x, box->gfx.y, box->gfx.size, box->gfx.y2, box->gfx.color, title);
            if (nytt_vindu != NULL) {
                aktivt_vindu = nytt_vindu;
                box->io.win_alloc_x = nytt_vindu->x;
                box->io.win_alloc_y = nytt_vindu->y;
                window_manager_needs_update = true;
            }
            return true;
        }
        case 7: { /* SYS_WIDGET_ADD_BUTTON */
            if (!box) return true;
            const char* btn_text = (const char*)vmm_oversett_bruker_peker(box->gfx.str_ptr);
            if (!btn_text) btn_text = "Knapp";

            uint32_t current_id = next_user_widget_id++;
            Widget* btn = component_create_button(box->gfx.x, box->gfx.y, box->gfx.size, box->gfx.y2, btn_text, box->gfx.color, userland_btn_click);
            if (btn != NULL) {
                btn->id = current_id;
                btn->user_data = (void*)(uintptr_t)aktiv_pid;
                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, btn);
                context->rax = current_id;
                box->io.win_alloc_id = current_id;
                window_manager_needs_update = true;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 8: { /* SYS_WIDGET_ADD_TEXTBOX */
            if (!box) return true;
            Widget* tb = (Widget*)memory_manager_allocate(sizeof(Widget));
            if (tb != NULL) {
                uint8_t* z = (uint8_t*)tb;
                for (uint32_t i = 0; i < sizeof(Widget); i++) z[i] = 0;

                tb->this            = tb;
                tb->mouse_up        = default_widget_textbox_mouse_up;
                tb->x               = box->gfx.x;
                tb->y               = box->gfx.y;
                tb->width           = box->gfx.size;
                tb->height          = box->gfx.y2;
                tb->bakgrunns_farge = box->gfx.color;
                tb->type            = WIDGET_TYPE_TEXTBOX;

                const char* start_str = (const char*)vmm_oversett_bruker_peker(box->gfx.str_ptr);
                if (start_str != NULL) {
                    for (int idx = 0; start_str[idx] != '\0'; idx++) textbox_append_char(tb, start_str[idx]);
                }

                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, tb);
                window_manager_aktiv_widget = tb;
                window_manager_needs_update = true;
            }
            return true;
        }
        case 9: {
            Widget* w = finn_tekstwidget_for_pid(aktiv_pid);
            textbox_append_char(w, (char)context->rbx);
            return true;
        }
        case 12:
            window_manager_needs_update = true;
            return true;
        case 15: {
            Widget* w = finn_tekstwidget_for_pid(aktiv_pid);
            if (w != NULL && w->input_tekst != NULL) {
                w->input_tekst[0] = '\0';
                w->tekst_lengde   = 0;
                window_manager_needs_update = true;
            }
            return true;
        }
        case 18: {
            const char* src = (const char*)vmm_oversett_bruker_peker(context->rdx);
            if (src != NULL) {
                Widget* w = finn_tekstwidget_for_pid(aktiv_pid);
                if (w != NULL) {
                    for (int i = 0; src[i] != '\0'; i++) textbox_append_char(w, src[i]);
                }
            }
            return true;
        }
        case 70: { /* SYS_WIDGET_ADD_CHECKBOX */
            if (!box) return true;
            const char* label = (const char*)vmm_oversett_bruker_peker(box->gfx.str_ptr);
            if (!label) label = "";
            uint32_t current_id = next_user_widget_id++;

            Widget* cb = component_create_checkbox(box->gfx.x, box->gfx.y, label, (box->gfx.y2 != 0), NULL);
            if (cb != NULL) {
                cb->id = current_id;
                cb->user_data = (void*)(uintptr_t)aktiv_pid;
                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, cb);
                context->rax = current_id;
                box->io.win_alloc_id = current_id;
                window_manager_needs_update = true;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 71: { /* SYS_WIDGET_ADD_LABEL */
            if (!box) return true;
            const char* text = (const char*)vmm_oversett_bruker_peker(box->gfx.str_ptr);
            if (!text) text = "";

            Widget* lbl = component_create_label(box->gfx.x, box->gfx.y, text, box->gfx.color, true);
            if (lbl != NULL) {
                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, lbl);
                context->rax = 1;
                window_manager_needs_update = true;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 72: { /* SYS_WIDGET_ADD_PROGRESSBAR */
            if (!box) return true;
            uint32_t max_v = context->rcx ? context->rcx : 100;
            uint32_t current_id = next_user_widget_id++;

            Widget* pb = component_create_progressbar(box->gfx.x, box->gfx.y, box->gfx.size, box->gfx.y2, context->rbx, max_v, box->gfx.color);
            if (pb != NULL) {
                pb->id = current_id;
                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, pb);
                context->rax = current_id;
                box->io.win_alloc_id = current_id;
                window_manager_needs_update = true;
            } else {
                context->rax = 0;
            }
            return true;
        }
case 73: { /* SYS_WIDGET_SHOW_MESSAGEBOX */
            const char* t = (const char*)vmm_oversett_bruker_peker(context->rbx);
            const char* m = (const char*)vmm_oversett_bruker_peker(context->rcx);
            uint32_t mb_type = context->rdx ? context->rdx : MB_TYPE_INFO;
            uint32_t buttons = context->rsi ? context->rsi : MB_OK;
            Window* mb_win = component_messagebox_create(t, m, mb_type, buttons, mb_user_result_cb, (void*)(uintptr_t)aktiv_pid);
            context->rax = (mb_win != NULL) ? 1 : 0;
            return true;
        }
        case 74: { /* SYS_WIDGET_SET_PROGRESS */
            Widget* w = syscall_finn_widget_med_id(aktiv_pid, context->rbx);
            if (w != NULL && w->type == WIDGET_TYPE_PROGRESSBAR) {
                component_set_progress(w, context->rcx);
                context->rax = 1;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 75: { /* SYS_WIDGET_ADD_TREE: box->gfx (x, y, size=w, y2=h, color) -> eax = widget_id */
            if (!box) return true;
            uint32_t current_id = next_user_widget_id++;

            Widget* tree = component_create_tree(box->gfx.x, box->gfx.y, box->gfx.size, box->gfx.y2, userland_tree_select);
            if (tree != NULL) {
                if (box->gfx.color != 0) tree->bakgrunns_farge = box->gfx.color;
                tree->id               = current_id;
                tree->user_data        = (void*)(uintptr_t)aktiv_pid;
                tree->on_tree_activate = userland_tree_activate;

                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, tree);

                context->rax = current_id;
                box->io.win_alloc_id = current_id;
                window_manager_needs_update = true;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 76: { /* SYS_WIDGET_ADD_LIST: box->gfx (x, y, size=w, y2=h, color) -> eax = widget_id */
            if (!box) return true;
            uint32_t current_id = next_user_widget_id++;

            Widget* list = component_create_list(box->gfx.x, box->gfx.y, box->gfx.size, box->gfx.y2, userland_tree_select);
            if (list != NULL) {
                if (box->gfx.color != 0) list->bakgrunns_farge = box->gfx.color;
                list->id               = current_id;
                list->user_data        = (void*)(uintptr_t)aktiv_pid;
                list->on_tree_activate = userland_tree_activate;

                Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
                if (win != NULL) window_add_widget(win, list);

                context->rax = current_id;
                box->io.win_alloc_id = current_id;
                window_manager_needs_update = true;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 77: { /* SYS_WIDGET_TREE_POPULATE: ebx = widget_id, ecx = path_ptr -> eax = 1/0 */
            Widget* w = syscall_finn_widget_med_id(aktiv_pid, context->rbx);
            const char* path = (const char*)vmm_oversett_bruker_peker(context->rcx);
            if (!path) path = "/";

            if (w != NULL && (w->type == WIDGET_TYPE_TREE || w->type == WIDGET_TYPE_LIST)) {
                syscall_tree_clear(w);
                int res = component_tree_populate_from_dir(w, NULL, path);
                window_manager_needs_update = true;
                context->rax = (res >= 0) ? 1 : 0;
            } else {
                context->rax = 0;
            }
            return true;
        }

        case 78: { /* SYS_WIDGET_TREE_GET_SELECTED: ebx=id, ecx=out_buf, edx=max_len -> eax = 1(dir)/0(file)/-1 */
            Widget* w = syscall_finn_widget_med_id(aktiv_pid, context->rbx);
            char* out_buf = (char*)vmm_oversett_bruker_peker(context->rcx);
            uint32_t max_len = context->rdx;

            if (w != NULL && w->selected_node != NULL && out_buf != NULL && max_len > 0) {
                syscall_bygg_node_sti(w->selected_node, out_buf, max_len);
                context->rax = w->selected_node->is_folder ? 1 : 0;
            } else {
                context->rax = (uint64_t)-1;
            }
            return true;
        }

        case 80: { /* SYS_WIDGET_SET_TEXT: ebx = widget_id, box->gfx.str_ptr = tekst */
            if (!box) return true;
            Widget* w = syscall_finn_widget_med_id(aktiv_pid, context->rbx);
            const char* txt = (const char*)vmm_oversett_bruker_peker(box->gfx.str_ptr);
            if (w != NULL && txt != NULL) {
                uint32_t len = 0;
                while (txt[len] != '\0' && len < 255U) len++;
                char* copy = (char*)memory_manager_allocate(len + 1U);
                if (copy != NULL) {
                    for (uint32_t i = 0; i < len; i++) copy[i] = txt[i];
                    copy[len] = '\0';
                    w->tekst = copy;
                    window_manager_needs_update = true;
                    context->rax = 1;
                } else {
                    context->rax = 0;
                }
            } else {
                context->rax = 0;
            }
            return true;
        }

case 81: { // SYS_WIN_ATTACH_MENUBAR: ebx=bg, ecx=fg /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win) { context->rax = 0; return true; }
win->owner_pid = aktiv_pid;
            win->on_bar_event = userland_win_bar_event;
if (!win->menu_bar) {
WindowMenuBar* mb = (WindowMenuBar*)memory_manager_allocate(sizeof(WindowMenuBar));
if (!mb) { context->rax = 0; return true; }
mb->height = 22U;
mb->bg_color = (uint32_t)context->rbx;
mb->fg_color = (uint32_t)context->rcx;
mb->active_bg = 0x002F4F75U;
mb->active_menu_id = 0U;
mb->next_id = 1U;
mb->menus_head = NULL;
win->menu_bar = mb;
}
window_manager_needs_update = true;
context->rax = 1;
return true;
}
case 82: { // SYS_WIN_MENUBAR_ADD_MENU: ebx=title_ptr -> eax=menu_id /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win || !win->menu_bar) { context->rax = 0; return true; }
char* title = syscall_dup_user_str(context->rbx, 64U);
WindowMenu* m = (WindowMenu*)memory_manager_allocate(sizeof(WindowMenu));
if (!m) { context->rax = 0; return true; }
m->id = win->menu_bar->next_id++;
m->title = title;
m->x_offset = 0;
m->width = 0;
m->items_head = NULL;
m->next = NULL;
if (!win->menu_bar->menus_head) {
win->menu_bar->menus_head = m;
} else {
WindowMenu* cur = win->menu_bar->menus_head;
while (cur->next) cur = cur->next;
cur->next = m;
}
window_manager_needs_update = true;
context->rax = m->id;
return true;
}
case 83: { // SYS_WIN_MENUBAR_ADD_ITEM: ebx=menu_id, ecx=label_ptr -> eax=item_id /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win || !win->menu_bar) { context->rax = 0; return true; }
WindowMenu* m = win->menu_bar->menus_head;
while (m && m->id != (uint32_t)context->rbx) m = m->next;
if (!m) { context->rax = 0; return true; }
char* label = syscall_dup_user_str(context->rcx, 64U);
WindowMenuItem* it = (WindowMenuItem*)memory_manager_allocate(sizeof(WindowMenuItem));
if (!it) { context->rax = 0; return true; }
it->id = win->menu_bar->next_id++;
it->label = label;
it->next = NULL;
if (!m->items_head) {
m->items_head = it;
} else {
WindowMenuItem* cur = m->items_head;
while (cur->next) cur = cur->next;
cur->next = it;
}
window_manager_needs_update = true;
context->rax = it->id;
return true;
}
case 84: { // SYS_WIN_ATTACH_TOOLBAR: ebx=bg /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win) { context->rax = 0; return true; }
win->owner_pid = aktiv_pid;
            win->on_bar_event = userland_win_bar_event;
if (!win->tool_bar) {
WindowToolBar* tb = (WindowToolBar*)memory_manager_allocate(sizeof(WindowToolBar));
if (!tb) { context->rax = 0; return true; }
tb->height = 28U;
tb->bg_color = (uint32_t)context->rbx;
tb->next_id = 100U;
tb->items_head = NULL;
win->tool_bar = tb;
}
window_manager_needs_update = true;
context->rax = 1;
return true;
}
case 85: { // SYS_WIN_TOOLBAR_ADD_BTN: ebx=label_ptr, ecx=bg, edx=fg -> eax=tool_id /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win || !win->tool_bar) { context->rax = 0; return true; }
char* label = syscall_dup_user_str(context->rbx, 64U);
WindowToolItem* it = (WindowToolItem*)memory_manager_allocate(sizeof(WindowToolItem));
if (!it) { context->rax = 0; return true; }
it->id = win->tool_bar->next_id++;
it->label = label;
it->bg_color = (uint32_t)context->rcx;
it->fg_color = (uint32_t)context->rdx;
it->x_offset = 0;
it->width = 0;
it->next = NULL;
if (!win->tool_bar->items_head) {
win->tool_bar->items_head = it;
} else {
WindowToolItem* cur = win->tool_bar->items_head;
while (cur->next) cur = cur->next;
cur->next = it;
}
window_manager_needs_update = true;
context->rax = it->id;
return true;
}
case 86: { // SYS_WIN_ATTACH_STATUSBAR: ebx=bg, ecx=fg /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win) { context->rax = 0; return true; }
win->owner_pid = aktiv_pid;
            win->on_bar_event = userland_win_bar_event;
if (!win->status_bar) {
WindowStatusBar* sb = (WindowStatusBar*)memory_manager_allocate(sizeof(WindowStatusBar));
if (!sb) { context->rax = 0; return true; }
sb->height = 22U;
sb->bg_color = (uint32_t)context->rbx;
sb->fg_color = (uint32_t)context->rcx;
sb->left_text = NULL;
sb->right_text = NULL;
win->status_bar = sb;
}
window_manager_needs_update = true;
context->rax = 1;
return true;
}
case 87: { // SYS_WIN_STATUSBAR_SET_TEXT: ebx=left_ptr, ecx=right_ptr /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
if (!win || !win->status_bar) { context->rax = 0; return true; }
if (context->rbx != 0ULL) {
char* l = syscall_dup_user_str(context->rbx, 160U);
if (l) {
if (win->status_bar->left_text) memory_manager_free(win->status_bar->left_text);
win->status_bar->left_text = l;
}
}
if (context->rcx != 0ULL) {
char* r = syscall_dup_user_str(context->rcx, 96U);
if (r) {
if (win->status_bar->right_text) memory_manager_free(win->status_bar->right_text);
win->status_bar->right_text = r;
}
}
window_manager_needs_update = true;
context->rax = 1;
return true;
}
case 88: { // SYS_WIN_GET_CLIENT_BOUNDS: ebx=out_top_ptr, ecx=out_bot_ptr /
Window* win = syscall_finn_vindu_for_pid(aktiv_pid);
uint32_t* out_top = (uint32_t*)vmm_oversett_bruker_peker(context->rbx);
uint32_t* out_bot = (uint32_t*)vmm_oversett_bruker_peker(context->rcx);
if (win && out_top) *out_top = window_get_client_top(win);
if (win && out_bot) *out_bot = window_get_client_bottom(win);
context->rax = win ? 1 : 0;
return true;
}

        case 79: { // SYS_WIDGET_SET_BOUNDS: ebx = widget_id (0=textbox), box->gfx (x, y, size=w, y2=h) */
            if (!box) return true;
            Widget* w = (context->rbx == 0)
            ? finn_tekstwidget_for_pid(aktiv_pid)
            : syscall_finn_widget_med_id(aktiv_pid, context->rbx);
            if (w != NULL) {
                w->x      = box->gfx.x;
                w->y      = box->gfx.y;
                w->width  = box->gfx.size;
                w->height = box->gfx.y2;
                window_manager_needs_update = true;
                context->rax = 1;
            } else {
                context->rax = 0;
            }
            return true;
        }
        case 89: { /* SYS_WIDGET_SHOW_FILEDIALOG */
            const char* tittel     = context->rbx ? (const char*)vmm_oversett_bruker_peker(context->rbx) : NULL;
            const char* start_dir  = context->rcx ? (const char*)vmm_oversett_bruker_peker(context->rcx) : "/";
            const char* def_name   = context->rdx ? (const char*)vmm_oversett_bruker_peker(context->rdx) : "";
            bool is_save           = (context->rsi != 0);
            Window* fd_win = component_filedialog_create(aktiv_pid, tittel, start_dir, def_name, is_save);
            context->rax = (fd_win != NULL) ? 1 : 0;
            return true;
        }
        case 91: { /* SYS_WIDGET_SHOW_CUSTOM_DIALOG */
            if (!box) return true;
            const char* t  = (const char*)vmm_oversett_bruker_peker(context->rbx);
            const char* m  = (const char*)vmm_oversett_bruker_peker(context->rcx);
            uint32_t mb_type = context->rdx ? context->rdx : MB_TYPE_INFO;
            const char* b1 = context->rsi ? (const char*)vmm_oversett_bruker_peker(context->rsi) : NULL;
            const char* b2 = context->rdi ? (const char*)vmm_oversett_bruker_peker(context->rdi) : NULL;
            const char* b3 = context->r8  ? (const char*)vmm_oversett_bruker_peker(context->r8)  : NULL;

            char kb1[31 + 1], kb2[31 + 1], kb3[31 + 1];
            const char* pb1 = NULL;
            const char* pb2 = NULL;
            const char* pb3 = NULL;
            if (b1 && *b1 != '\0') {
                uint32_t i = 0; while (b1[i] && i < 31) { kb1[i] = b1[i]; i++; } kb1[i] = '\0';
                pb1 = kb1;
            }
            if (b2 && *b2 != '\0') {
                uint32_t i = 0; while (b2[i] && i < 31) { kb2[i] = b2[i]; i++; } kb2[i] = '\0';
                pb2 = kb2;
            }
            if (b3 && *b3 != '\0') {
                uint32_t i = 0; while (b3[i] && i < 31) { kb3[i] = b3[i]; i++; } kb3[i] = '\0';
                pb3 = kb3;
            }

            Window* mb_win = component_messagebox_custom_create(
                t, m, mb_type,
                pb1, box->gfx.color,
                pb2, box->gfx.x,
                pb3, box->gfx.y,
                mb_user_result_cb, (void*)(uintptr_t)aktiv_pid
            );
            context->rax = (mb_win != NULL) ? 1 : 0;
            return true;
        }
        case 94: { /* SYS_WIDGET_PASSWORD_DIALOG */
            const char* t = (const char*)vmm_oversett_bruker_peker(context->rbx);
            const char* m = (const char*)vmm_oversett_bruker_peker(context->rcx);
            Window* pw_win = component_password_dialog_create(aktiv_pid, t, m);
            context->rax = (pw_win != NULL) ? 1 : 0;
            return true;
        }
        case 90: { /* SYS_WIDGET_FILEDIALOG_GET_PATH */
            char* out_buf = (char*)vmm_oversett_bruker_peker(context->rbx);
            uint32_t max_len = (uint32_t)context->rcx;
            context->rax = component_filedialog_get_result_path(aktiv_pid, out_buf, max_len);
            return true;
        }
        case 95: { /* SYS_MOUSE_SET_CURSOR */
            extern void mouse_driver_set_cursor_type(uint32_t type);
            mouse_driver_set_cursor_type((uint32_t)context->rbx);
            context->rax = 1;
            return true;
        }
        case 96: { /* SYS_MOUSE_SET_CUSTOM_CURSOR */
            extern void mouse_driver_set_custom_cursor(uint32_t w, uint32_t h, const uint32_t* argb_pixels);
            uint32_t cw = (uint32_t)context->rbx;
            uint32_t ch = (uint32_t)context->rcx;
            const uint32_t* px = (const uint32_t*)vmm_oversett_bruker_peker(context->rdx);
            mouse_driver_set_custom_cursor(cw, ch, px);
            context->rax = 1;
            return true;
        }
    }
    return false;
}
