/* =======================================================================
 * FILE: LibSys/vev/vev_engine.c
 * DESCRIPTION: Vev Nettleser Hovedmotor (/LibSys/VEV_ENG.ELF).
 *              Orkestrerer de selvstendige modulene i /LibSys/:
 *                - VEV_NET.ELF  (Nettverk & HTTP/HTTPS)
 *                - VEV_HTML.ELF (HTML/DOM-parser)
 *                - VEV_JS.ELF   (JavaScript-tolker)
 *                - VEV_REND.ELF (2D-layout & klikk-hitboxes)
 * ======================================================================= */
#include "vev_engine.h"
#include "vev_mem.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

static vev_host_services_t* g_host   = NULL;
static vev_net_api_t*       g_net    = NULL;
static vev_html_api_t*      g_html   = NULL;
static vev_js_api_t*        g_js     = NULL;
static vev_render_api_t*    g_render = NULL;

static void eng_strcpy(char* dst, const char* src, uint32_t cap) {
    if (!dst || cap == 0U) return;
    uint32_t i = 0U;
    if (src) {
        while (*(src + i) != '\0' && (i + 1U) < cap) {
            *(dst + i) = *(src + i);
            i++;
        }
    }
    *(dst + i) = '\0';
}

static void eng_run_page_scripts(char* out_status, uint32_t status_cap) {
    if (!g_html || !g_js) return;
    if (g_js->reset_context) g_js->reset_context();

    uint32_t sc_count = g_html->get_script_count ? g_html->get_script_count() : 0U;
    for (uint32_t s = 0U; s < sc_count; s++) {
        uint32_t slen = 0U;
        const char* code = g_html->get_script_code(s, &slen);
        if (code && slen > 0U && slen < 2048U && g_js->eval) {
            g_js->eval(code, slen, g_html);
        }
    }

    if (out_status && status_cap > 0U && g_js->get_last_alert) {
        const char* alert_msg = g_js->get_last_alert();
        if (alert_msg && *alert_msg != '\0') {
            eng_strcpy(out_status, "[JS alert] ", status_cap);
            uint32_t d = 0U;
            while (*(out_status + d) != '\0') d++;
            uint32_t k = 0U;
            while (*(alert_msg + k) != '\0' && (d + k + 1U) < status_cap) {
                *(out_status + d + k) = *(alert_msg + k);
                k++;
            }
            *(out_status + d + k) = '\0';
        }
    }
}

static bool eng_navigate(const char* url,
                         uint32_t wrap_cols,
                         vev_eng_progress_cb_t progress_cb,
                         char* out_final_url,
                         uint32_t final_url_cap,
                         char* out_status,
                         uint32_t status_cap) {
    if (!url || *url == '\0') return false;

    /* Lokal fil dersom stien starter med '/' */
    if (*url == '/') {
        if (!g_host || !g_host->get_file_size_fn || !g_host->read_file_fn) return false;
        uint32_t fsize = g_host->get_file_size_fn(url);
        if (fsize == 0U) {
            if (out_status) eng_strcpy(out_status, "Lokal fil ikke funnet eller tom.", status_cap);
            return false;
        }
        uint8_t* raw = g_host->read_file_fn(url);
        if (!raw) {
            if (out_status) eng_strcpy(out_status, "Kunne ikke lese lokal fil.", status_cap);
            return false;
        }
        if (out_final_url) eng_strcpy(out_final_url, url, final_url_cap);
        if (out_status) eng_strcpy(out_status, "Lokal HTML-fil lastet.", status_cap);
        if (g_html && g_html->parse) {
            g_html->parse((const char*)raw, fsize, url, wrap_cols);
            eng_run_page_scripts(out_status, status_cap);
        }
        if (g_host->free_fn) g_host->free_fn(raw);
        return true;
    }

    if (!g_net || !g_net->fetch_url) {
        if (out_status) eng_strcpy(out_status, "VEV_NET.ELF er ikke lastet.", status_cap);
        return false;
    }

    uint8_t* body = NULL;
    uint32_t body_len = 0U;
    int32_t  http_status = 0;
    char     diag[VEV_ENG_MAX_STATUS_LEN];
    *diag = '\0';

    bool ok = g_net->fetch_url(url,
                               progress_cb,
                               &body,
                               &body_len,
                               &http_status,
                               out_final_url,
                               final_url_cap,
                               diag,
                               sizeof(diag));
    if (!ok) {
        const char* reason = (*diag != '\0') ? diag : "Nettverksfeil.";
        if (out_status) eng_strcpy(out_status, reason, status_cap);
        if (g_html && g_html->parse) {
            char err_html[1024];
            eng_strcpy(err_html,
                       "<html><head><title>Kunne ikke laste siden</title></head><body>"
                       "<h1>Kunne ikke vise nettsiden</h1><p>URL: ",
                       sizeof(err_html));
            uint32_t d = 0U;
            while (err_html[d] != '\0') d++;
            uint32_t k = 0U;
            while (url[k] != '\0' && d + k + 1U < sizeof(err_html)) { err_html[d + k] = url[k]; k++; }
            err_html[d + k] = '\0';

            const char* mid = "</p><p>Arsak: ";
            d += k; k = 0U;
            while (mid[k] != '\0' && d + k + 1U < sizeof(err_html)) { err_html[d + k] = mid[k]; k++; }
            err_html[d + k] = '\0';

            d += k; k = 0U;
            while (reason[k] != '\0' && d + k + 1U < sizeof(err_html)) { err_html[d + k] = reason[k]; k++; }
            err_html[d + k] = '\0';

            const char* tail = "</p><hr><li><a href=\"vev://start\">Tilbake til Vev Startside</a></li></body></html>";
            d += k; k = 0U;
            while (tail[k] != '\0' && d + k + 1U < sizeof(err_html)) { err_html[d + k] = tail[k]; k++; }
            err_html[d + k] = '\0';

            uint32_t elen = 0U;
            while (err_html[elen] != '\0') elen++;
            g_html->parse(err_html, elen, url, wrap_cols);
        }
        return false;
    }

    if (out_status) eng_strcpy(out_status, "Side lastet (HTTP OK).", status_cap);
    if (g_html && g_html->parse) {
        const char* base = (out_final_url && *out_final_url != '\0') ? out_final_url : url;
        g_html->parse((const char*)body, body_len, base, wrap_cols);
        eng_run_page_scripts(out_status, status_cap);
    }
    if (body && g_host && g_host->free_fn) g_host->free_fn(body);
    return true;
}

static void eng_load_html_string(const char* html, uint32_t len, const char* base_url, uint32_t wrap_cols) {
    if (!g_html || !g_html->parse) return;
    g_html->parse(html, len, base_url, wrap_cols);
    eng_run_page_scripts(NULL, 0U);
}

static bool eng_exec_js(const char* code, uint32_t len) {
    if (!g_js || !g_js->eval) return false;
    return g_js->eval(code, len, g_html);
}

static void eng_set_viewport(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    if (g_render && g_render->set_viewport) g_render->set_viewport(x, y, w, h);
}

static void eng_render(const char* status_text, uint32_t scroll_line, uint32_t* out_total, uint32_t* out_vis) {
    if (!g_render || !g_render->draw) return;
    const char* title = (g_html && g_html->get_title) ? g_html->get_title() : "Vev";
    const char* doc   = (g_html && g_html->get_doc_buffer) ? g_html->get_doc_buffer() : "";
    uint32_t    dlen  = (g_html && g_html->get_doc_length) ? g_html->get_doc_length() : 0U;
    g_render->draw(title, status_text, doc, dlen, scroll_line, out_total, out_vis);
}

static int32_t eng_hit_test(int32_t mx, int32_t my) {
    if (!g_render || !g_render->hit_test_link) return -1;
    return g_render->hit_test_link(mx, my);
}

static const char* eng_get_title(void) {
    return (g_html && g_html->get_title) ? g_html->get_title() : "Vev Nettleser";
}

static uint32_t eng_get_link_count(void) {
    return (g_html && g_html->get_link_count) ? g_html->get_link_count() : 0U;
}

static bool eng_get_link(uint32_t idx, char* u, uint32_t ucap, char* l, uint32_t lcap) {
    if (!g_html || !g_html->get_link) return false;
    return g_html->get_link(idx, u, ucap, l, lcap);
}

static const char* eng_get_js_console(void) {
    return (g_js && g_js->get_console_log) ? g_js->get_console_log() : "";
}

static bool eng_has_js_engine(void) {
    return (g_js != NULL);
}

static void eng_shutdown(void) {
    if (!g_host || !g_host->dl_close_fn) return;
    if (g_js)     { g_host->dl_close_fn(g_js);     g_js = NULL; }
    if (g_render) { g_host->dl_close_fn(g_render); g_render = NULL; }
    if (g_html)   { g_host->dl_close_fn(g_html);   g_html = NULL; }
    if (g_net)    { g_host->dl_close_fn(g_net);    g_net = NULL; }
}

static vev_engine_api_t g_engine_api;

void* vev_engine_init(void* host_ctx) {
    g_host = (vev_host_services_t*)host_ctx;
    if (!g_host || g_host->abi_version != VEV_ENGINE_ABI_VERSION || !g_host->dl_open_fn) return NULL;

    g_net    = (vev_net_api_t*)g_host->dl_open_fn("/LibSys/VEV_NET.ELF", g_host);
    g_html   = (vev_html_api_t*)g_host->dl_open_fn("/LibSys/VEV_HTML.ELF", g_host);
    g_js     = (vev_js_api_t*)g_host->dl_open_fn("/LibSys/VEV_JS.ELF", g_host);
    g_render = (vev_render_api_t*)g_host->dl_open_fn("/LibSys/VEV_REND.ELF", g_host);

    if (!g_html || !g_render) {
        eng_shutdown();
        return NULL;
    }
    if (g_render->init) g_render->init();
    g_engine_api.abi_version = VEV_ENGINE_ABI_VERSION;
    g_engine_api.navigate = eng_navigate;
    g_engine_api.load_html_string = eng_load_html_string;
    g_engine_api.exec_js = eng_exec_js;
    g_engine_api.set_viewport = eng_set_viewport;
    g_engine_api.render = eng_render;
    g_engine_api.hit_test_link = eng_hit_test;
    g_engine_api.get_title = eng_get_title;
    g_engine_api.get_link_count = eng_get_link_count;
    g_engine_api.get_link = eng_get_link;
    g_engine_api.get_js_console = eng_get_js_console;
    g_engine_api.has_js_engine = eng_has_js_engine;
    g_engine_api.shutdown = eng_shutdown;
    return &g_engine_api;
}
