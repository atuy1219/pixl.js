/* Dedicated toy library. Imported payloads are used verbatim.
 * Built-in sword entries generate virtual NTAG213 data on selection.
 * NFC uses the same NTAG213 handler as Card Emulator, without saving slots. */
#include "app_yokai.h"
#include "yokai_sword.h"
#include "nrf.h"
#include "mini_app_registry.h"
#include "mini_app_launcher.h"
#include "mui_include.h"
#include "mui_list_view.h"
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
enum { VIEW_LIST, VIEW_DETAIL };
enum { BACK=1, NEXT, PREV, FILE_ITEM, DB_ITEM, SWORD_IMPORT, CATEGORY_BASE=16, SWORD_BASE=64 };

/* Product labels from Bandai; type codes from Mt. Wildwood game research.
 * Missing codes are intentionally not guessed. */
static const struct { const char *name; char code[4]; } sword_catalog[]={
    {"フドウ雷鳴剣（不動明王）",""},
    {"フドウ雷鳴剣（不動明王・天）","MBU"},
    {"フドウ雷鳴剣（不動明王・界）","MC1"},
    {"スザク蒼天斬","MBV"},
    {"ゲンブ法典斧","MBX"},
    {"アシュラ豪炎丸","MBW"},
    {"ビャッコ大霊槍","MBY"},
    {"エンマブレード",""},
    {"邪王剣",""},
};
#define SWORD_COUNT (sizeof(sword_catalog)/sizeof(sword_catalog[0]))

static const char *const names[]={"妖怪アーク","妖聖剣","妖怪Yメダル","妖怪メダル"};
static const char *const dirs[]={"/yokai/ark","/yokai/sword","/yokai/y","/yokai/medal"};
/* Borrow the existing Chameleon HF buffer; restore every overwritten byte. */
#define NFC_STORAGE_SIZE (sizeof(nfc_tag_14a_coll_res_entity_t)+sizeof(nfc_tag_mf0_ntag_configure_t)+NTAG213_TOTAL_PAGES*4+4)
typedef struct {
    mui_view_dispatcher_t *dispatcher;
    mui_list_view_t *list;
    mui_view_t *detail;
    int8_t category;
    uint16_t page;
    bool nfc_active, qr_active, sword_external;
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
    return d[0]==0x04 && d[3]==(uint8_t)(0x88^d[0]^d[1]^d[2]) &&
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
}
static void detail_input(mui_view_t *v,mui_input_event_t *e) {
    yokai_app_t *a=v->user_data;
    if(e->key==INPUT_KEY_CENTER && e->type==INPUT_TYPE_SHORT) {
        stop_nfc(a); a->qr_active=false; show_list(a);
    }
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
static void open_sword(yokai_app_t *a,unsigned index) {
    if(index>=SWORD_COUNT)return;
    a->error[0]=0;a->qr_active=false;
    stop_nfc(a);
    snprintf(a->title,sizeof(a->title),"%s",sword_catalog[index].name);
    if(!sword_catalog[index].code[0]){
        strcpy(a->error,"種別ID未確認");
    }else{
        uint8_t seed[8],data[180];
        for(unsigned i=0;i<2;i++){
            uint32_t id=NRF_FICR->DEVICEID[i];
            for(unsigned j=0;j<4;j++)seed[4*i+j]=(uint8_t)(id>>(8*j));
        }
        if(!yokai_sword_generate(sword_catalog[index].code,seed,data))
            strcpy(a->error,"NFCデータ生成失敗");
        else if(!start_nfc(a,data))
            strcpy(a->error,"NFC起動失敗");
    }
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);
}

static void on_select(mui_list_view_event_t e,mui_list_view_t *list,mui_list_item_t *item) {
    if(e!=MUI_LIST_VIEW_EVENT_SELECTED) return;
    yokai_app_t *a=mui_list_view_get_user_data(list);
    uintptr_t action=(uintptr_t)item->user_data;
    if(action==BACK) {
        if(a->category<0) {mini_app_launcher_kill(mini_app_launcher(),MINI_APP_ID_YOKAI);return;}
        if(a->db_name[0]){a->db_name[0]=0;a->page=a->root_page;}
        else if(a->category==1&&a->sword_external){a->sword_external=false;a->page=0;}
        else{a->category=-1;a->page=0;}
    } else if(action==NEXT) ++a->page;
    else if(action==PREV && a->page) --a->page;
    else if(action>=QDB_BASE && a->db_name[0]){qdb_record(a,action-QDB_BASE);return;}
    else if(action==DB_ITEM && a->category==3){snprintf(a->db_name,sizeof(a->db_name),"%s",string_get_cstr(item->text));a->root_page=a->page;a->page=0;}
    else if(action==SWORD_IMPORT && a->category==1){a->sword_external=true;a->page=0;}
    else if(action>=SWORD_BASE && action<SWORD_BASE+SWORD_COUNT && a->category==1 && !a->sword_external){open_sword(a,action-SWORD_BASE);return;}
    else if(action==FILE_ITEM && a->category>=0) {
        open_payload(a,string_get_cstr(item->text)); return;
    } else if(action>=CATEGORY_BASE && action<CATEGORY_BASE+4) {
        a->category=action-CATEGORY_BASE;a->page=0;a->sword_external=false;
    }
    show_list(a);
}
static void show_list(yokai_app_t *a) {
    mui_list_view_clear_items(a->list);
    if(a->category<0) {
        for(unsigned i=0;i<4;i++) mui_list_view_add_item(a->list,ICON_FOLDER,names[i],(void*)(uintptr_t)(CATEGORY_BASE+i));
    } else if(a->category==1&&!a->sword_external){
        for(unsigned i=0;i<SWORD_COUNT;i++)
            mui_list_view_add_item(a->list,sword_catalog[i].code[0]?ICON_FILE:ICON_ERROR,sword_catalog[i].name,(void*)(uintptr_t)(SWORD_BASE+i));
        mui_list_view_add_item(a->list,ICON_FOLDER,"外部データ",(void*)SWORD_IMPORT);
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
    mui_list_view_set_user_data(a->list,a);
    mui_list_view_set_selected_cb(a->list,on_select);
    a->detail->user_data=a;a->detail->draw_cb=draw_detail;a->detail->input_cb=detail_input;
    mui_view_dispatcher_add_view(a->dispatcher,VIEW_LIST,mui_list_view_get_view(a->list));
    mui_view_dispatcher_add_view(a->dispatcher,VIEW_DETAIL,a->detail);
    mui_view_dispatcher_attach(a->dispatcher,MUI_LAYER_FULLSCREEN);
    show_list(a);
}
static void kill(mini_app_inst_t *inst) {
    yokai_app_t *a=inst->p_handle;stop_nfc(a);
    mui_view_dispatcher_detach(a->dispatcher,MUI_LAYER_FULLSCREEN);
    mui_view_dispatcher_free(a->dispatcher);
    mui_list_view_free(a->list);mui_view_free(a->detail);
    mui_mem_free(a);inst->p_handle=NULL;
}
static void event(mini_app_inst_t *i,mini_app_event_t *e){(void)i;(void)e;}
const mini_app_t app_yokai_info={
    .id=MINI_APP_ID_YOKAI,.name="Yo-kai Watch",.name_i18n_key=_L_APP_YOKAI,
    .icon=0xe0ba,.icon_32x32=&app_card_emulator_32x32,
    .sys=false,.deamon=false,.hibernate_enabled=false,.run_cb=run,.kill_cb=kill,.on_event_cb=event
};
