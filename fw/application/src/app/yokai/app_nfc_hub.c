/* Unified entry point. The original emulators retain ownership of their
 * data, NFC state and views; only one foreground application runs at a time. */
#include "app_nfc_hub.h"
#include "app_yokai.h"
#include "mini_app_registry.h"
#include "mini_app_launcher.h"
#include "mui_include.h"
#include "mui_list_view.h"
#include "mui_icons.h"
#include "i18n/language.h"
#include <stdint.h>

#define NFC_HUB_ITEM_YGY (0x10000u | MINI_APP_ID_YOKAI)

typedef struct {
    mui_view_dispatcher_t *dispatcher;
    mui_list_view_t *list;
} nfc_hub_t;

static void selected(mui_list_view_event_t event, mui_list_view_t *list, mui_list_item_t *item) {
    (void)list;
    if (event != MUI_LIST_VIEW_EVENT_SELECTED) return;
    uint32_t id = (uint32_t)(uintptr_t)item->user_data;
    switch (id) {
        case MINI_APP_ID_YOKAI:
            app_yokai_open(MINI_APP_ID_NFC_HUB);
            break;
        case NFC_HUB_ITEM_YGY:
            app_yokai_open_ygy(MINI_APP_ID_NFC_HUB);
            break;
        case MINI_APP_ID_AMIIDB:
#ifdef APP_LEGLAMIIBO_ENABLE
        case MINI_APP_ID_AMIIBO:
#endif
            mini_app_launcher_run(mini_app_launcher(), id);
            break;
        case MINI_APP_ID_DESKTOP:
            mini_app_launcher_kill(mini_app_launcher(), MINI_APP_ID_NFC_HUB);
            break;
        default:
            break;
    }
}

static void run(mini_app_inst_t *inst) {
    nfc_hub_t *a = mui_mem_malloc(sizeof(*a));
    inst->p_handle = a;
    a->dispatcher = mui_view_dispatcher_create();
    a->list = mui_list_view_create();
    mui_list_view_set_user_data(a->list, a);
    mui_list_view_set_selected_cb(a->list, selected);
    mui_list_view_add_item(a->list, ICON_FOLDER, getLangString(_L_APP_YOKAI), (void*)(uintptr_t)MINI_APP_ID_YOKAI);
    mui_list_view_add_item(a->list, ICON_FOLDER, "妖怪学園Y", (void*)(uintptr_t)NFC_HUB_ITEM_YGY);
    mui_list_view_add_item(a->list, ICON_FOLDER, "amiibo", (void*)(uintptr_t)MINI_APP_ID_AMIIDB);
#ifdef APP_LEGLAMIIBO_ENABLE
    mui_list_view_add_item(a->list, ICON_FOLDER, "外部ファイル", (void*)(uintptr_t)MINI_APP_ID_AMIIBO);
#endif
    mui_list_view_add_item(a->list, ICON_BACK, _T(BACK), (void*)(uintptr_t)MINI_APP_ID_DESKTOP);
    mui_view_dispatcher_add_view(a->dispatcher, 0, mui_list_view_get_view(a->list));
    mui_view_dispatcher_attach(a->dispatcher, MUI_LAYER_FULLSCREEN);
    mui_view_dispatcher_switch_to_view(a->dispatcher, 0);
}

static void kill(mini_app_inst_t *inst) {
    nfc_hub_t *a = inst->p_handle;
    mui_view_dispatcher_switch_to_view(a->dispatcher, VIEW_NONE);
    mui_view_dispatcher_detach(a->dispatcher, MUI_LAYER_FULLSCREEN);
    mui_view_dispatcher_free(a->dispatcher);
    mui_list_view_free(a->list);
    mui_mem_free(a);
    inst->p_handle = NULL;
}

static void event(mini_app_inst_t *inst, mini_app_event_t *event) {
    (void)inst;
    (void)event;
}

const mini_app_t app_nfc_hub_info = {
    .id = MINI_APP_ID_NFC_HUB,
    .name = "NFC Emulator",
    .name_i18n_key = _L_APP_AMIIBO,
    .icon = 0xe082,
    .icon_32x32 = &app_amiibo_emulator_32x32,
    .sys = true,
    .deamon = false,
    .hibernate_enabled = false,
    .run_cb = run,
    .kill_cb = kill,
    .on_event_cb = event
};
