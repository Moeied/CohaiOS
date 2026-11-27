#ifndef WIDGET_H
#define WIDGET_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    WIDGET_TYPE_GENERIC = 0,
    WIDGET_TYPE_BUTTON = 1,
    WIDGET_TYPE_TEXTBOX = 2,
    WIDGET_TYPE_CHECKBOX = 3,
    WIDGET_TYPE_RADIO = 4,
    WIDGET_TYPE_LABEL = 5,
    WIDGET_TYPE_PROGRESSBAR = 6,
    WIDGET_TYPE_LIST = 7,
    WIDGET_TYPE_TREE = 8
} WidgetType;

// Forhåndsdeklarasjon slik at pekerne kan referere til structen selv
typedef struct Widget Widget;

/* Forward-deklarasjon av TreeNode */
typedef struct TreeNode TreeNode;

/* Forward-deklarasjon av Window */
struct Window;

/* ------------------------------------------------------------------
 *   👑 DEFINISJON AV WIDGET-METODER (FUNKSJONSPEKERE)
 * ------------------------------------------------------------------*/
typedef void (*WidgetDrawMethod)(Widget* self, uint32_t parent_x, uint32_t parent_y);
typedef void (*WidgetMouseMethod)(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
typedef void (*WidgetKeyMethod)(Widget* self, uint32_t key_code, char ascii);
typedef void (*WidgetDestroyMethod)(Widget* self);

/* Handlings-callbacks */
typedef void (*WidgetActionCallback)(Widget* self, void* user_data);
typedef void (*WidgetChangeCallback)(Widget* self, bool checked, void* user_data);

/* Callbacks for List / TreeView */
typedef void (*TreeNodeSelectCallback)(Widget* tree, TreeNode* node, void* user_data);
typedef void (*TreeNodeToggleCallback)(Widget* tree, TreeNode* node, bool expanded, void* user_data);
typedef void (*TreeNodeActivateCallback)(Widget* tree, TreeNode* node, void* user_data);

/* 👑 DYNAMISK HIERARKISK TREENODE FOR LISTER OG MAPPE-TRÆR */
struct TreeNode {
    char*               text;
    bool                is_folder;
    bool                is_expanded;
    uint32_t            icon_type;
    uint32_t            depth;          /* 0 = rot-nivå, 1 = barn, etc. */
    void*               user_data;      /* Egendefinert data (f.eks. filstørrelse eller full sti) */

    struct TreeNode*    parent;
    struct TreeNode*    first_child;
    struct TreeNode*    next_sibling;
    struct TreeNode*    prev_sibling;
};

typedef struct Widget {
    uint32_t    x, y, width, height;
    uint32_t    bakgrunns_farge;
    WidgetType  type;

    const char* tekst;

    /* 👑 DITT EKTE TO-SONE DESIGN: To fullstendig uavhengige, dynamiske heap-buffere! */

    /* Sone 1: Ledetekst-området (Allokeres og ekspanderes dynamisk via kjerne-heapen) */
    char*       ledetekst_buffer;
    uint32_t    ledetekst_lengde;
    uint32_t    ledetekst_kapasitet;

    /* Sone 2: Bruker-input-området (Ekspanderes dynamisk via realloc ved tasting) */
    char*       input_tekst;
    uint32_t    tekst_lengde;
    uint32_t    buffer_kapasitet;

    struct Widget* next_widget;
    Widget* this;

    WidgetDrawMethod    draw;
    WidgetMouseMethod   mouse_down;
    WidgetMouseMethod   mouse_up;
    WidgetKeyMethod     key_down;
    WidgetDestroyMethod destroy;

    /* 👑 KOMPONENT-SYSTEM UTVIDELSER */
    struct Window*      parent_window;
    uint32_t            forgrunns_farge;
    uint32_t            state;          /* 0=NORMAL, 1=HOVER, 2=PRESSED, 3=DISABLED */
    bool                is_pressed;
    bool                is_hover;
    bool                is_disabled;
    bool                checked;        /* For CheckBox og RadioButton */
    uint32_t            group_id;       /* For RadioButton grupper */
    uint32_t            value;          /* For ProgressBar (0 - max_value) */
    uint32_t            max_value;      /* For ProgressBar */
    uint32_t            id;             /* Knapp- eller komponent-ID */
    bool                transparent_bg; /* For Label */
    void*               user_data;      /* Brukerdata sendt til callbacks */

    WidgetActionCallback on_click;      /* Callback ved knapp-klikk */
    WidgetChangeCallback on_change;     /* Callback ved tilstandsendring */

    /* 👑 TILLEGG FOR LIST / TREEVIEW (FILUTFORSKER OG HIERARKIER) */
    TreeNode*                tree_root;
    TreeNode*                selected_node;
    uint32_t                 scroll_offset;
    uint32_t                 item_height;
    uint32_t                 total_items;
    TreeNodeSelectCallback   on_tree_select;
    TreeNodeToggleCallback   on_tree_toggle;
    TreeNodeActivateCallback on_tree_activate;
} Widget;


#ifdef __cplusplus
extern "C" {
    #endif

    /* Standard fallbacks for widgets som ikke overstyrer oppførselen sin */
    void default_widget_textbox_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
    void default_widget_button_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);

    void widget_draw(Widget* w, uint32_t parent_x, uint32_t parent_y);
    void widget_draw_textbox_multiline(Widget* w, uint32_t parent_x, uint32_t parent_y);

    #ifdef __cplusplus
}
#endif

#endif /* WIDGET_H */
