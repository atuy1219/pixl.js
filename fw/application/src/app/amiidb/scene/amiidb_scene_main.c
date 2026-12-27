#include "amiibo_helper.h"
#include "app_yokai.h"
#include "app_error.h"
#include "ntag_emu.h"
#include "hal_nfc_t2t.h"
#include "amiidb_scene.h"
#include "app_amiidb.h"
#include "mui_list_view.h"
#include "nrf_log.h"
#include "vfs.h"

#include "mini_app_launcher.h"
#include "mini_app_registry.h"

#include "settings.h"

#include "mui_icons.h"

#define UNIFIED_ITEM_YGY (0x10000u | MINI_APP_ID_YOKAI)

typedef enum {
    AMIIDB_MAIN_MENU_VIEW,
    AMIIDB_MAIN_MENU_SEARCH,
    AMIIDB_MAIN_MENU_SETTINGS,
    AMIIDB_MAIN_MENU_DATA,
    AMIIDB_MAIN_MENU_FAVORITE,
    AMIIDB_MAIN_MENU_EXIT,
} amiidb_main_menu_t;

static void amiidb_scene_main_list_view_on_selected(mui_list_view_event_t event, mui_list_view_t *p_list_view,
                                                    mui_list_item_t *p_item) {
    amiidb_main_menu_t menu = (amiidb_main_menu_t)p_item->user_data;
    app_amiidb_t *app = mui_list_view_get_user_data(p_list_view);
    switch (menu) {
    case AMIIDB_MAIN_MENU_VIEW:
        app->game_id_index=0;
        app->game_id_path[0]=0;
        app->game_page=0;
        app->cur_focus_index=0;
        app->cur_scroll_offset=0;
        mui_scene_dispatcher_next_scene(app->p_scene_dispatcher, AMIIDB_SCENE_GAME_LIST);
        break;

    case AMIIDB_MAIN_MENU_SEARCH:
        mui_scene_dispatcher_next_scene(app->p_scene_dispatcher, AMIIDB_SCENE_AMIIBO_SEARCH);
        break;

    case AMIIDB_MAIN_MENU_FAVORITE:
        mui_scene_dispatcher_next_scene(app->p_scene_dispatcher, AMIIDB_SCENE_FAV_LIST);
        break;

    case AMIIDB_MAIN_MENU_DATA:
        mui_scene_dispatcher_next_scene(app->p_scene_dispatcher, AMIIDB_SCENE_DATA_LIST);
        break;

    case AMIIDB_MAIN_MENU_SETTINGS:
        mui_scene_dispatcher_next_scene(app->p_scene_dispatcher, AMIIDB_SCENE_SETTINGS);
        break;

    case AMIIDB_MAIN_MENU_EXIT:
        mui_scene_dispatcher_back_scene(app->p_scene_dispatcher, UINT32_MAX);
        break;
    }
}

void amiidb_scene_main_on_enter(void *user_data) {
    app_amiidb_t *app = (app_amiidb_t *)user_data;
    if (!app->nfc_initialized) {
        extern const ntag_t default_ntag215;
        hal_nfc_set_nrfx_irq_enable(false);
        APP_ERROR_CHECK(ntag_emu_init(&default_ntag215));
        app->nfc_initialized = true;
    }
    mui_list_view_add_item(app->p_list_view, ICON_VIEW,  getLangString(_L_APP_AMMIDB_BROWSER), (void *)AMIIDB_MAIN_MENU_VIEW);
    mui_list_view_add_item(app->p_list_view, ICON_SEARCH, getLangString(_L_APP_AMIIDB_SEARCH), (void *)AMIIDB_MAIN_MENU_SEARCH);
    mui_list_view_add_item(app->p_list_view, ICON_FAVORITE, getLangString(_L_APP_AMIIDB_MY_FAVORITES), (void *)AMIIDB_MAIN_MENU_FAVORITE);
    mui_list_view_add_item(app->p_list_view, ICON_DATA, getLangString(_L_APP_AMIIDB_MY_TAGS), (void *)AMIIDB_MAIN_MENU_DATA);
    mui_list_view_add_item(app->p_list_view, ICON_SETTINGS, getLangString(_L_APP_AMIIDB_SETTINGS), (void *)AMIIDB_MAIN_MENU_SETTINGS);
    mui_list_view_add_item(app->p_list_view, ICON_EXIT, getLangString(_L_APP_AMIIDB_BACK), (void *)AMIIDB_MAIN_MENU_EXIT);
    mui_list_view_set_selected_cb(app->p_list_view, amiidb_scene_main_list_view_on_selected);

    mui_view_dispatcher_switch_to_view(app->p_view_dispatcher, AMIIDB_VIEW_ID_LIST);
}

void amiidb_scene_main_on_exit(void *user_data) {
    app_amiidb_t *app = (app_amiidb_t *)user_data;
    mui_list_view_clear_items(app->p_list_view);
}
static void unified_selected(mui_list_view_event_t event,mui_list_view_t *list,mui_list_item_t *item) {
    if(event!=MUI_LIST_VIEW_EVENT_SELECTED)return;
    app_amiidb_t *app=mui_list_view_get_user_data(list);
    switch((uintptr_t)item->user_data) {
    case MINI_APP_ID_YOKAI: app_yokai_open(MINI_APP_ID_AMIIDB);break;
    case UNIFIED_ITEM_YGY: app_yokai_open_ygy(MINI_APP_ID_AMIIDB);break;
    case MINI_APP_ID_AMIIDB: mui_scene_dispatcher_next_scene(app->p_scene_dispatcher,AMIIDB_SCENE_MAIN);break;
#ifdef APP_LEGLAMIIBO_ENABLE
    case MINI_APP_ID_AMIIBO: mini_app_launcher_run(mini_app_launcher(),MINI_APP_ID_AMIIBO);break;
#endif
    case MINI_APP_ID_DESKTOP: mini_app_launcher_kill(mini_app_launcher(),MINI_APP_ID_AMIIDB);break;
    }
}
void amiidb_scene_unified_on_enter(void *user_data) {
    app_amiidb_t *app=user_data;
    if(app->nfc_initialized) {
        ntag_emu_set_update_cb(NULL,NULL);
        hal_nfc_stop();hal_nfc_done();
        app->nfc_initialized=false;
    }
    mui_list_view_clear_items(app->p_list_view);
    mui_list_view_add_item(app->p_list_view,ICON_FOLDER,getLangString(_L_APP_YOKAI),(void*)MINI_APP_ID_YOKAI);
    mui_list_view_add_item(app->p_list_view,ICON_FOLDER,"妖怪学園Y",(void*)UNIFIED_ITEM_YGY);
    mui_list_view_add_item(app->p_list_view,ICON_FOLDER,"amiibo",(void*)MINI_APP_ID_AMIIDB);
#ifdef APP_LEGLAMIIBO_ENABLE
    mui_list_view_add_item(app->p_list_view,ICON_FOLDER,"外部ファイル",(void*)MINI_APP_ID_AMIIBO);
#endif
    mui_list_view_add_item(app->p_list_view,ICON_BACK,_T(BACK),(void*)MINI_APP_ID_DESKTOP);
    mui_list_view_set_selected_cb(app->p_list_view,unified_selected);
    mui_view_dispatcher_switch_to_view(app->p_view_dispatcher,AMIIDB_VIEW_ID_LIST);
}
void amiidb_scene_unified_on_exit(void *user_data) {
    app_amiidb_t *app=user_data;
    mui_list_view_clear_items(app->p_list_view);
}
