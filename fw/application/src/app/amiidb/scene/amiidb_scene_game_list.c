#include "amiidb_scene.h"
#include "app_amiidb.h"
#include "mui_list_view.h"
#include "mui_icons.h"
#include "db_header.h"
#include "i18n/language.h"
#include <stdio.h>

#define CATALOG_PAGE_SIZE 20
enum { PAGE_PREV=1, PAGE_NEXT=2 };
static void reload(app_amiidb_t *app);
static void on_selected(mui_list_view_event_t e,mui_list_view_t *v,mui_list_item_t *item) {
    if(e!=MUI_LIST_VIEW_EVENT_SELECTED)return;
    app_amiidb_t *app=mui_list_view_get_user_data(v);
    if(item->icon==ICON_EXIT) {
        if(app->game_id_index==0) {
            mui_scene_dispatcher_previous_scene(app->p_scene_dispatcher);
            return;
        }
        app->game_id_index=0;app->game_page=0;
    } else if(item->icon==ICON_FOLDER) {
        const db_game_t *g=item->user_data;
        app->game_id_index=1;app->game_id_path[1]=g->game_id;app->game_page=0;
    } else if(item->icon==ICON_ERROR) {
        uintptr_t action=(uintptr_t)item->user_data;
        if(action==PAGE_PREV && app->game_page)app->game_page--;
        else if(action==PAGE_NEXT)app->game_page++;
    } else if(item->icon==ICON_FILE) {
        const db_amiibo_t *a=item->user_data;
        if(!a)return;
        if(is_valid_amiibo_v3(a->head,a->tail)) {
            mui_toast_view_show(app->p_toast_view,_T(APP_AMIIDB_NOT_SUPPORT_V3));
            return;
        }
        app->cur_amiibo=a;
        app->cur_focus_index=mui_list_view_get_focus(v);
        app->cur_scroll_offset=mui_list_view_get_scroll_offset(v);
        app->prev_scene_id=AMIIDB_SCENE_GAME_LIST;
        mui_scene_dispatcher_next_scene(app->p_scene_dispatcher,AMIIDB_SCENE_AMIIBO_DETAIL);
        return;
    }
    reload(app);
}
static void reload(app_amiidb_t *app) {
    mui_list_view_clear_items(app->p_list_view);
    uint16_t seen=0,added=0;
    uint32_t start=(uint32_t)app->game_page*CATALOG_PAGE_SIZE;
    bool more=false;
    if(app->game_id_index==0) {
        for(const db_game_t *g=game_list;g->game_id;g++) {
            if(seen++<start)continue;
            if(added==CATALOG_PAGE_SIZE){more=true;break;}
            char txt[96];snprintf(txt,sizeof(txt),"%s (%u)",g->name_en,g->link_cnt);
            mui_list_view_add_item(app->p_list_view,ICON_FOLDER,txt,(void*)g);
            ++added;
        }
    } else {
        uint8_t id=app->game_id_path[1];
        for(const db_link_t *l=link_list;l->game_id;l++) {
            if(l->game_id!=id)continue;
            const db_amiibo_t *a=get_amiibo_by_id(l->head,l->tail);
            if(!a)continue;
            if(seen++<start)continue;
            if(added==CATALOG_PAGE_SIZE){more=true;break;}
            mui_list_view_add_item(app->p_list_view,ICON_FILE,get_amiibo_display_name(a),(void*)a);
            ++added;
        }
    }
    if(app->game_page)mui_list_view_add_item(app->p_list_view,ICON_ERROR,"前のページ",(void*)PAGE_PREV);
    if(more)mui_list_view_add_item(app->p_list_view,ICON_ERROR,"次のページ",(void*)PAGE_NEXT);
    mui_list_view_add_item(app->p_list_view,ICON_EXIT,_T(APP_AMIIDB_BACK),NULL);
    mui_list_view_set_selected_cb(app->p_list_view,on_selected);
    mui_list_view_set_focus(app->p_list_view,0);
    mui_list_view_set_scroll_offset(app->p_list_view,0);
    mui_view_dispatcher_switch_to_view(app->p_view_dispatcher,AMIIDB_VIEW_ID_LIST);
}
void amiidb_scene_game_list_on_enter(void *data) {
    app_amiidb_t *app=data;
    reload(app);
    if(app->cur_focus_index<mui_list_view_item_size(app->p_list_view))
        mui_list_view_set_focus(app->p_list_view,app->cur_focus_index);
    mui_list_view_set_scroll_offset(app->p_list_view,app->cur_scroll_offset);
}
void amiidb_scene_game_list_on_exit(void *data) {
    app_amiidb_t *app=data;
    mui_list_view_clear_items(app->p_list_view);
}
