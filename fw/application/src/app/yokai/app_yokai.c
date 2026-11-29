/* Dedicated toy library. Imported payloads are used verbatim.
 * Built-in YW4 catalog restores the original archived virtual NTAG213 images.
 * NFC uses the same NTAG213 handler as Card Emulator, without saving slots. */
#include "app_yokai.h"
#include "yw4_catalog.h"
#include "mini_app_registry.h"
#include "mini_app_launcher.h"
#include "mui_include.h"
#include "mui_list_view.h"
#include "mui_text_input.h"
#include "mui_icons.h"
#include "vfs.h"
#include "nfc_mf0_ntag.h"
#include "hal_nfc_t2t.h"
#include "qrcodegen.h"
#include "i18n/language.h"
#include <string.h>
#include <stdio.h>

#define PAGE_ITEMS 16
#define QR_VERSION 6
#define QR_CAPACITY qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)
#define QR_MAX_PAYLOAD 128
#define QDB_SIZE 128
#define QDB_BASE 256
enum { VIEW_LIST, VIEW_DETAIL, VIEW_MENU, VIEW_SEARCH };
enum { BACK=1, NEXT, PREV, FILE_ITEM, DB_ITEM, CATALOG_IMPORT, SEARCH, CATEGORY_BASE=16, CATALOG_BASE=0x20000 };

static const char *const names[]={"妖怪アーク","妖聖剣","妖怪Yメダル","妖怪メダル","分類未確認","幻獣ディスク"};
static const char *const dirs[]={"/yokai/ark","/yokai/sword","/yokai/y","/yokai/medal","/yokai/unclassified","/yokai/disc"};
#define CATEGORY_COUNT (sizeof(names)/sizeof(names[0]))
#define CATEGORY_DAILY ((int)CATEGORY_COUNT)
#define CATEGORY_SEARCH (CATEGORY_DAILY+1)
static bool built_in_category(int category) {return category==0 || category==1 || category==2 || category==4 || category==5 || category==CATEGORY_DAILY || category==CATEGORY_SEARCH;}
static bool catalog_matches(const yw4_catalog_entry_t *entry, int category) {
    return category==CATEGORY_DAILY ? entry->daily != 0 : entry->category==category;
}
static uint32_t parent_app_id = MINI_APP_ID_NFC_HUB;

void app_yokai_open(uint32_t parent_id) {
    if (parent_id != MINI_APP_ID_NFC_HUB) return;
    parent_app_id = parent_id;
    mini_app_launcher_run(mini_app_launcher(), MINI_APP_ID_YOKAI);
}
/* Borrow the existing Chameleon HF buffer; restore every overwritten byte. */
#define NFC_STORAGE_SIZE (sizeof(nfc_tag_14a_coll_res_entity_t)+sizeof(nfc_tag_mf0_ntag_configure_t)+NTAG213_TOTAL_PAGES*4+4)
typedef struct {
    mui_view_dispatcher_t *dispatcher;
    mui_list_view_t *list;
    mui_list_view_t *menu;
    mui_text_input_t *search;
    mui_view_t *detail;
    int8_t category;
    uint16_t page;
    bool nfc_active, qr_active, external_only;
    bool catalog_active;
    uint8_t active_image[YW4_TAG_SIZE];
    char query[32];
    char title[64];
    char db_name[VFS_MAX_NAME_LEN];
    uint16_t root_page;
    char error[64];
    tag_data_buffer_t *borrowed;
    union { uint8_t qr[QR_CAPACITY]; uint8_t saved[NFC_STORAGE_SIZE]; };
} yokai_app_t;

static void show_list(yokai_app_t *a);
static bool suffix(const char *s, const char *end) {
    size_t n=strlen(s), m=strlen(end);
    return n>=m && !strcmp(s+n-m,end);
}
static bool valid_dump(const uint8_t *d) {
    return d[0]==0x04 && d[4]!=0x88 && d[3]==(uint8_t)(0x88^d[0]^d[1]^d[2]) &&
           d[8]==(uint8_t)(d[4]^d[5]^d[6]^d[7]);
}
static void stop_nfc(yokai_app_t *a) {
    if (a->nfc_active) {
        nfc_tag_14a_sense_switch(false);
        hal_nfc_set_nrfx_irq_enable(false);
        a->nfc_active=false;
    }
    if(a->borrowed) {
        memcpy(a->borrowed->buffer,a->saved,NFC_STORAGE_SIZE);
        a->borrowed=NULL;
    }
}
static bool start_nfc(yokai_app_t *a, const uint8_t *dump) {
    if (!valid_dump(dump)) return false;
    stop_nfc(a);
    tag_data_buffer_t *buffer=get_buffer_by_tag_type(TAG_TYPE_NTAG_213);
    if(!buffer || buffer->length<NFC_STORAGE_SIZE)return false;
    a->borrowed=buffer;
    memcpy(a->saved,buffer->buffer,NFC_STORAGE_SIZE);
    memset(buffer->buffer,0,NFC_STORAGE_SIZE);
    nfc_tag_mf0_ntag_information_t *info=(void*)buffer->buffer;
    memcpy(info->memory,dump,NTAG213_PAGES*4);
    info->res_coll.size=NFC_TAG_14A_UID_DOUBLE_SIZE;
    info->res_coll.atqa[0]=0x44;
    info->res_coll.atqa[1]=0;
    info->res_coll.sak[0]=0;
    memcpy(info->res_coll.uid,dump,3);
    memcpy(info->res_coll.uid+3,dump+4,4);
    static const uint8_t ver[]={0,4,4,2,1,0,0x0f,3};
    memcpy(info->memory[NTAG213_PAGES+NTAG_NUM_CTRS],ver,sizeof(ver));
    /* Keep the original memory and authentication bytes; writes are RAM-only. */
    if (nfc_tag_mf0_ntag_data_loadcb(TAG_TYPE_NTAG_213,buffer)<=0) {stop_nfc(a);return false;}
    hal_nfc_stop();
    hal_nfc_done();
    hal_nfc_set_nrfx_irq_enable(true);
    nfc_tag_14a_sense_switch(true);
    a->nfc_active=true;
    return true;
}
static void draw_detail(mui_view_t *v,mui_canvas_t *c) {
    yokai_app_t *a=v->user_data;
    mui_canvas_set_font(c,u8g2_font_wqy12_t_gb2312a);
    mui_canvas_set_draw_color(c,1);
    if (a->qr_active) {
        unsigned n=qrcodegen_getSize(a->qr), size=n+8;
        unsigned w=mui_canvas_get_width(c), h=mui_canvas_get_height(c);
        unsigned scale=(w<h?w:h)/size;
        if (!scale) return;
        unsigned x0=(w-size*scale)/2+4*scale, y0=(h-size*scale)/2+4*scale;
        for(unsigned y=0;y<n;y++) for(unsigned x=0;x<n;x++)
            if(qrcodegen_getModule(a->qr,x,y))
                mui_canvas_draw_box(c,x0+x*scale,y0+y*scale,scale,scale);
        return;
    }
    mui_canvas_draw_utf8_truncate(c,0,12,mui_canvas_get_width(c),a->title);
    mui_canvas_draw_utf8(c,0,29,a->error[0]?a->error:"NFC");
    mui_canvas_draw_utf8(c,0,44,a->nfc_active?"読み取り待機":"戻る");
    if(a->catalog_active) mui_canvas_draw_utf8(c,0,61,"中央: メニュー");
}
static void show_detail_menu(yokai_app_t *a);
static void detail_input(mui_view_t *v,mui_input_event_t *e) {
    yokai_app_t *a=v->user_data;
    if(e->key==INPUT_KEY_CENTER && e->type==INPUT_TYPE_SHORT) {
        stop_nfc(a); a->qr_active=false;
        if(a->catalog_active) show_detail_menu(a);
        else mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_LIST);
    }
}
enum { MENU_RESET=1, MENU_RESUME, MENU_BACK };
static void detail_menu_selected(mui_list_view_event_t event,mui_list_view_t *list,mui_list_item_t *item) {
    if(event!=MUI_LIST_VIEW_EVENT_SELECTED)return;
    yokai_app_t *a=mui_list_view_get_user_data(list);
    uintptr_t action=(uintptr_t)item->user_data;
    if(action==MENU_BACK){a->catalog_active=false;mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_LIST);return;}
    a->error[0]=0;
    if(action==MENU_RESET && !yw4_catalog_reset_uid(a->active_image)) strcpy(a->error,"IDリセット失敗");
    if(!start_nfc(a,a->active_image))strcpy(a->error,"NFC起動失敗");
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);
}
static void show_detail_menu(yokai_app_t *a) {
    mui_list_view_clear_items(a->menu);
    mui_list_view_add_item(a->menu,0xe1c5,"IDリセット",(void*)MENU_RESET);
    mui_list_view_add_item(a->menu,ICON_FILE,"詳細に戻る",(void*)MENU_RESUME);
    mui_list_view_add_item(a->menu,ICON_BACK,"一覧に戻る",(void*)MENU_BACK);
    mui_list_view_set_focus(a->menu,0);
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_MENU);
}
/* QDB1 header: magic, LE count, LE record size. Record: label[64], length, payload[63]. */
static bool qdb_open(yokai_app_t *a,vfs_driver_t **driver,vfs_file_t *fd,uint16_t *count) {
    char path[VFS_MAX_PATH_LEN];uint8_t h[8];vfs_obj_t obj;
    int len=snprintf(path,sizeof(path),"%s/%s",dirs[3],a->db_name);
    vfs_driver_t *d=vfs_get_default_driver();
    if(len<0 || len>=sizeof(path)||!d||d->stat_file(path,&obj)!=VFS_OK||obj.type!=VFS_TYPE_REG||
       obj.size<8||d->open_file(path,fd,VFS_MODE_READONLY)!=VFS_OK)return false;
    if(d->read_file(fd,h,8)!=8||memcmp(h,"QDB1",4)||h[6]!=QDB_SIZE||h[7]!=0){d->close_file(fd);return false;}
    *count=h[4]|((uint16_t)h[5]<<8);
    if(!*count||obj.size!=8u+(uint32_t)*count*QDB_SIZE){d->close_file(fd);return false;}
    *driver=d;return true;
}
static bool qdb_valid(const uint8_t *r){return r[0]&&memchr(r,0,64)&&r[64]>0&&r[64]<=63;}
static void qdb_record(yokai_app_t *a,uint16_t index){
    uint8_t r[QDB_SIZE],temp[QR_CAPACITY];vfs_driver_t *d;vfs_file_t fd;uint16_t count;
    a->catalog_active=false;
    a->error[0]=0;a->title[0]=0;a->qr_active=false;
    if(qdb_open(a,&d,&fd,&count)){
        if(index<count)for(uint32_t i=0;i<=index;i++){
            if(d->read_file(&fd,r,QDB_SIZE)!=QDB_SIZE)break;
            if(i==index&&qdb_valid(r)){
                snprintf(a->title,sizeof(a->title),"%s",(const char*)r);
                memcpy(temp,r+65,r[64]);
                a->qr_active=qrcodegen_encodeBinary(temp,r[64],a->qr,qrcodegen_Ecc_LOW,1,QR_VERSION,qrcodegen_Mask_AUTO,true);
            }
        }
        d->close_file(&fd);
    }
    if(!a->qr_active)strcpy(a->error,"QRデータ読み込み失敗");
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);
}
static void qdb_page(yokai_app_t *a){
    uint8_t r[QDB_SIZE];vfs_driver_t *d;vfs_file_t fd;uint16_t count=0;
    uint32_t start=(uint32_t)a->page*PAGE_ITEMS,added=0;
    if(qdb_open(a,&d,&fd,&count)){
        for(uint32_t i=0;i<count&&i<start+PAGE_ITEMS;i++){
            if(d->read_file(&fd,r,QDB_SIZE)!=QDB_SIZE)break;
            if(i<start||!qdb_valid(r))continue;
            mui_list_view_add_item(a->list,ICON_FILE,(const char*)r,(void*)(uintptr_t)(QDB_BASE+i));added++;
        }
        d->close_file(&fd);
    }
    if(!added)mui_list_view_add_item(a->list,ICON_ERROR,"データなし",(void*)0);
    if(a->page)mui_list_view_add_item(a->list,ICON_FOLDER,"前のページ",(void*)PREV);
    if(start+PAGE_ITEMS<count)mui_list_view_add_item(a->list,ICON_FOLDER,"次のページ",(void*)NEXT);
}
static void open_payload(yokai_app_t *a,const char *name) {
    char path[VFS_MAX_PATH_LEN];
    int len=snprintf(path,sizeof(path),"%s/%s",dirs[a->category],name);
    uint8_t data[NTAG213_PAGES*4];
    vfs_driver_t *d=vfs_get_default_driver();
    vfs_obj_t obj;
    a->catalog_active=false;
    a->error[0]=0; a->qr_active=false;
    snprintf(a->title,sizeof(a->title),"%s",name);
    if(len<0 || len>=sizeof(path) || !d || d->stat_file(path,&obj)<0 ||
       obj.type!=VFS_TYPE_REG || obj.size==0 || obj.size>sizeof(data) ||
       d->read_file_data(path,data,obj.size)!=(int32_t)obj.size) {
        strcpy(a->error,"読み込み失敗");
    } else if (a->category==3 && suffix(name,".qr")) {
        uint8_t temp[QR_CAPACITY];
        if(obj.size>QR_MAX_PAYLOAD) strcpy(a->error,"QRデータが長すぎます");
        else {
            memcpy(temp,data,obj.size);
            a->qr_active=qrcodegen_encodeBinary(temp,obj.size,a->qr,qrcodegen_Ecc_LOW,
                       1,QR_VERSION,qrcodegen_Mask_AUTO,true);
            if(!a->qr_active) strcpy(a->error,"QR変換失敗");
        }
    } else if(obj.size!=sizeof(data) || !start_nfc(a,data)) {
        strcpy(a->error,"無効なNFCデータ");
    }
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);
}
static void catalog_label(char *buf,size_t size,const yw4_catalog_entry_t *entry) {
    if(entry->name[0])snprintf(buf,size,"%s %s",entry->code,entry->name);
    else snprintf(buf,size,"%s",entry->code);
}
static bool search_match(const yw4_catalog_entry_t *entry,const char *query) {
    return !query[0] || strstr(entry->code,query)!=NULL || strstr(entry->name,query)!=NULL;
}
static bool entry_matches(yokai_app_t *a,const yw4_catalog_entry_t *entry) {
    return a->category==CATEGORY_SEARCH ? search_match(entry,a->query) : catalog_matches(entry,a->category);
}
static void open_catalog(yokai_app_t *a,unsigned index) {
    if(index>=yw4_catalog_count || !entry_matches(a,&yw4_catalog[index]))return;
    a->error[0]=0;a->qr_active=false;stop_nfc(a);
    catalog_label(a->title,sizeof(a->title),&yw4_catalog[index]);
    a->catalog_active=yw4_catalog_image(index,a->active_image);
    if(!a->catalog_active)strcpy(a->error,"BIN未収録");
    else if(!start_nfc(a,a->active_image))strcpy(a->error,"NFC起動失敗");
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);
}

static void catalog_page(yokai_app_t *a) {
    uint32_t start=(uint32_t)a->page*PAGE_ITEMS,seen=0,added=0;
    bool more=false;
    for(size_t i=0;i<yw4_catalog_count;i++) {
        const yw4_catalog_entry_t *entry=&yw4_catalog[i];
        if(!entry_matches(a,entry))continue;
        if(seen++<start)continue;
        if(added==PAGE_ITEMS){more=true;break;}
        char label[64];catalog_label(label,sizeof(label),entry);
        mui_list_view_add_item(a->list,entry->payload_index==YW4_MISSING?ICON_ERROR:ICON_FILE,
                               label,(void*)(uintptr_t)(CATALOG_BASE+i));
        ++added;
    }
    if(!added)mui_list_view_add_item(a->list,ICON_ERROR,"データなし",(void*)0);
    if(a->page)mui_list_view_add_item(a->list,ICON_FOLDER,"前のページ",(void*)PREV);
    if(more)mui_list_view_add_item(a->list,ICON_FOLDER,"次のページ",(void*)NEXT);
    if(a->category!=CATEGORY_DAILY && a->category!=CATEGORY_SEARCH) mui_list_view_add_item(a->list,ICON_FOLDER,"外部データ",(void*)CATALOG_IMPORT);
}

static void search_done(mui_text_input_event_t event,mui_text_input_t *input) {
    yokai_app_t *a=input->user_data;
    if(event==MUI_TEXT_INPUT_EVENT_CONFIRMED){
        snprintf(a->query,sizeof(a->query),"%s",mui_text_input_get_input_text(input));
        for(char *p=a->query;*p;p++)if(*p>='a' && *p<='z')*p-=('a'-'A');
        a->category=CATEGORY_SEARCH;a->page=0;a->external_only=false;
    }
    show_list(a);
}
static void on_select(mui_list_view_event_t e,mui_list_view_t *list,mui_list_item_t *item) {
    if(e!=MUI_LIST_VIEW_EVENT_SELECTED) return;
    yokai_app_t *a=mui_list_view_get_user_data(list);
    uintptr_t action=(uintptr_t)item->user_data;
    if(action==BACK) {
        if(a->category<0) {mini_app_launcher_run(mini_app_launcher(),parent_app_id);return;}
        if(a->db_name[0]){a->db_name[0]=0;a->page=a->root_page;}
        else if(built_in_category(a->category)&&a->external_only){a->external_only=false;a->page=a->root_page;}
        else{a->category=-1;a->page=0;}
    } else if(action==SEARCH){
        mui_text_input_set_header(a->search,"種別ID検索");
        mui_text_input_set_input_text(a->search,"");
        mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_SEARCH);return;
    } else if(action==NEXT) ++a->page;
    else if(action==PREV && a->page) --a->page;
    else if(action>=QDB_BASE && a->category==3 && a->db_name[0]){qdb_record(a,action-QDB_BASE);return;}
    else if(action==DB_ITEM && a->category==3){snprintf(a->db_name,sizeof(a->db_name),"%s",string_get_cstr(item->text));a->root_page=a->page;a->page=0;}
    else if(action==CATALOG_IMPORT && built_in_category(a->category) && a->category!=CATEGORY_DAILY && a->category!=CATEGORY_SEARCH){a->root_page=a->page;a->external_only=true;a->page=0;}
    else if(action>=CATALOG_BASE && action-CATALOG_BASE<yw4_catalog_count && built_in_category(a->category) && !a->external_only){open_catalog(a,action-CATALOG_BASE);return;}
    else if(action==FILE_ITEM && a->category>=0) {
        open_payload(a,string_get_cstr(item->text)); return;
    } else if(action>=CATEGORY_BASE && action<=CATEGORY_BASE+CATEGORY_COUNT) {
        a->category=action-CATEGORY_BASE;a->page=0;a->external_only=false;
    }
    show_list(a);
}
static void show_list(yokai_app_t *a) {
    mui_list_view_clear_items(a->list);
    if(a->category<0) {
        mui_list_view_add_item(a->list,ICON_FOLDER,"毎日連動 (40)",(void*)(uintptr_t)(CATEGORY_BASE+CATEGORY_DAILY));
        mui_list_view_add_item(a->list,ICON_SEARCH,"種別ID検索",(void*)SEARCH);
        for(unsigned i=0;i<CATEGORY_COUNT;i++) mui_list_view_add_item(a->list,ICON_FOLDER,names[i],(void*)(uintptr_t)(CATEGORY_BASE+i));
    } else if(built_in_category(a->category)&&!a->external_only){
        catalog_page(a);
    } else if(a->db_name[0]){qdb_page(a);
    } else {
        vfs_driver_t *d=vfs_get_default_driver();
        vfs_dir_t dir;vfs_obj_t obj;unsigned seen=0,added=0;bool more=false;
        if(d && d->open_dir(dirs[a->category],&dir)==VFS_OK) {
            while(d->read_dir(&dir,&obj)==VFS_OK) {
                if(obj.type!=VFS_TYPE_REG) continue;
                bool qr=a->category==3 && suffix(obj.name,".qr") && obj.size<=QR_MAX_PAYLOAD && obj.size>0;
                bool bin=suffix(obj.name,".bin") && obj.size==NTAG213_PAGES*4;
                bool db=a->category==3&&suffix(obj.name,".qdb")&&obj.size>=8+QDB_SIZE;
                if(!qr&&!bin&&!db)continue;
                if(seen++<(uint32_t)a->page*PAGE_ITEMS)continue;
                if(added==PAGE_ITEMS){more=true;break;}
                mui_list_view_add_item(a->list,db?ICON_FOLDER:ICON_FILE,obj.name,(void*)(uintptr_t)(db?DB_ITEM:FILE_ITEM));++added;
            }
            d->close_dir(&dir);
        }
        if(!added) mui_list_view_add_item(a->list,ICON_ERROR,"データなし",(void*)0);
        if(a->page) mui_list_view_add_item(a->list,ICON_FOLDER,"前のページ",(void*)PREV);
        if(more) mui_list_view_add_item(a->list,ICON_FOLDER,"次のページ",(void*)NEXT);
    }
    mui_list_view_add_item(a->list,ICON_BACK,_T(BACK),(void*)BACK);
    mui_list_view_set_focus(a->list,0);
    mui_list_view_set_scroll_offset(a->list,0);
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_LIST);
}
static void run(mini_app_inst_t *inst) {
    yokai_app_t *a=mui_mem_malloc(sizeof(*a));
    memset(a,0,sizeof(*a));a->category=-1;inst->p_handle=a;
    a->dispatcher=mui_view_dispatcher_create();a->list=mui_list_view_create();a->detail=mui_view_create();
    a->menu=mui_list_view_create();a->search=mui_text_input_create();
    mui_list_view_set_user_data(a->menu,a);
    mui_list_view_set_selected_cb(a->menu,detail_menu_selected);
    mui_text_input_set_user_data(a->search,a);
    mui_text_input_set_event_cb(a->search,search_done);
    mui_list_view_set_user_data(a->list,a);
    mui_list_view_set_selected_cb(a->list,on_select);
    a->detail->user_data=a;a->detail->draw_cb=draw_detail;a->detail->input_cb=detail_input;
    mui_view_dispatcher_add_view(a->dispatcher,VIEW_LIST,mui_list_view_get_view(a->list));
    mui_view_dispatcher_add_view(a->dispatcher,VIEW_DETAIL,a->detail);
    mui_view_dispatcher_add_view(a->dispatcher,VIEW_MENU,mui_list_view_get_view(a->menu));
    mui_view_dispatcher_add_view(a->dispatcher,VIEW_SEARCH,mui_text_input_get_view(a->search));
    mui_view_dispatcher_attach(a->dispatcher,MUI_LAYER_FULLSCREEN);
    show_list(a);
}
static void kill(mini_app_inst_t *inst) {
    yokai_app_t *a=inst->p_handle;stop_nfc(a);
    mui_view_dispatcher_detach(a->dispatcher,MUI_LAYER_FULLSCREEN);
    mui_view_dispatcher_free(a->dispatcher);
    mui_list_view_free(a->list);mui_view_free(a->detail);
    mui_list_view_free(a->menu);mui_text_input_free(a->search);
    mui_mem_free(a);inst->p_handle=NULL;
}
static void event(mini_app_inst_t *i,mini_app_event_t *e){(void)i;(void)e;}
const mini_app_t app_yokai_info={
    .id=MINI_APP_ID_YOKAI,.name="Yo-kai Watch",.name_i18n_key=_L_APP_YOKAI,
    .icon=0xe0ba,.icon_32x32=&app_card_emulator_32x32,
    .sys=true,.deamon=false,.hibernate_enabled=false,.run_cb=run,.kill_cb=kill,.on_event_cb=event
};
