/* Dedicated toy library. Imported payloads are used verbatim.
 * Built-in YW4/YGY catalog restores the original archived virtual NTAG213 images.
 * NFC uses the same NTAG213 handler as Card Emulator, without saving slots. */
#include "app_yokai.h"
#include "yw4_catalog.h"
#include "mini_app_registry.h"
#include "mini_app_launcher.h"
#include "mui_include.h"
#include "mui_list_view.h"
#include "mui_text_input.h"
#include "amiidb_storage.h"
#include "mui_icons.h"
#include "vfs.h"
#include "nfc_mf0_ntag.h"
#include "hal_nfc_t2t.h"
#include "tag_emulation.h"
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
static const char *const ygy_names[]={"変身メダル","召喚メダル","コマンドメダル","アイテムメダル","ミステリアルメダル","学園メダル","宇宙人メダル","DXメダル"};
#define CATEGORY_COUNT ((int)(sizeof(names)/sizeof(names[0])))
#define YGY_CATEGORY_COUNT ((int)(sizeof(ygy_names)/sizeof(ygy_names[0])))
#define CATEGORY_SPECIAL_BASE YGY_CATEGORY_COUNT
#define CATEGORY_DAILY (CATEGORY_SPECIAL_BASE)
#define CATEGORY_SEARCH (CATEGORY_DAILY+1)
#define CATEGORY_FAVORITES (CATEGORY_DAILY+2)
#define CATEGORY_SAVED (CATEGORY_DAILY+3)
#define FAVORITE_BYTES 80
#define YOKAI_DATA_DIR "/yokai/data"
#define YOKAI_FAV_DIR "/yokai/fav"
#define YOKAI_AUTO_PATH "/yokai/auto_uid"
static uint32_t parent_app_id = MINI_APP_ID_AMIIDB;
static bool pending_ygy_mode = false;

static void open_with_mode(uint32_t parent_id, bool ygy) {
    if (parent_id != MINI_APP_ID_AMIIDB && parent_id != MINI_APP_ID_NFC_HUB) return;
    parent_app_id = parent_id;
    pending_ygy_mode = ygy;
    mini_app_launcher_run(mini_app_launcher(), MINI_APP_ID_YOKAI);
}
void app_yokai_open(uint32_t parent_id) { open_with_mode(parent_id, false); }
void app_yokai_open_ygy(uint32_t parent_id) { open_with_mode(parent_id, true); }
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
    bool ygy_mode, nfc_active, qr_active, external_only;
    bool catalog_active, auto_uid, saved_active, list_dirty, field_seen;
    uint16_t active_index;
    uint8_t favorites[FAVORITE_BYTES];
    char saved_path[VFS_MAX_PATH_LEN];
    uint8_t active_image[YW4_TAG_SIZE];
    char query[32];
    char title[64];
    char db_name[VFS_MAX_NAME_LEN];
    uint16_t root_page;
    char error[64];
    tag_data_buffer_t *borrowed;
    union { uint8_t qr[QR_CAPACITY]; uint8_t saved[NFC_STORAGE_SIZE]; };
} yokai_app_t;
static yokai_app_t *running_yokai;

typedef struct {
    uint8_t op;
    uint8_t a1;
    uint8_t a2;
    uint8_t flags;
} yokai_nfc_log_entry_t;

#define YOKAI_NFC_LOG_MAX 8
static volatile yokai_nfc_log_entry_t g_nfc_log[YOKAI_NFC_LOG_MAX];
static volatile uint16_t g_nfc_log_total = 0;
static volatile uint16_t g_nfc_reset_cnt = 0;
static volatile bool g_nfc_log_dirty = false;
static nfc_tag_14a_handler_t g_real_14a_handler;

static void yokai_nfc_log_clear(void) {
    g_nfc_log_total = 0;
    g_nfc_reset_cnt = 0;
    g_nfc_log_dirty = false;
}

static void yokai_wrapped_cb_reset(void) {
    if (running_yokai && running_yokai->nfc_active) {
        g_nfc_reset_cnt++;
        g_nfc_log_dirty = true;
    }
    if (g_real_14a_handler.cb_reset) g_real_14a_handler.cb_reset();
}

static void yokai_wrapped_cb_state(uint8_t *data, uint16_t szBits) {
    if (running_yokai && running_yokai->nfc_active && data && szBits >= 8) {
        uint16_t idx = g_nfc_log_total;
        if (idx < YOKAI_NFC_LOG_MAX) {
            uint8_t op = data[0];
            uint8_t a1 = (szBits >= 16) ? data[1] : 0;
            uint8_t a2 = (szBits >= 24) ? data[2] : 0;
            uint8_t fl = 0;
            if (op == 0x1B && szBits >= 40) {
                const uint8_t *pwd = running_yokai->active_image + 172;
                if (data[1] == pwd[0] && data[2] == pwd[1] &&
                    data[3] == pwd[2] && data[4] == pwd[3]) {
                    fl = 1;
                }
            }
            g_nfc_log[idx].op = op;
            g_nfc_log[idx].a1 = a1;
            g_nfc_log[idx].a2 = a2;
            g_nfc_log[idx].flags = fl;
        }
        g_nfc_log_total = idx + 1;
        g_nfc_log_dirty = true;
    }
    if (g_real_14a_handler.cb_state) g_real_14a_handler.cb_state(data, szBits);
}

void __real_nfc_tag_14a_set_handler(nfc_tag_14a_handler_t *handler);
void __wrap_nfc_tag_14a_set_handler(nfc_tag_14a_handler_t *handler) {
    if (!handler) {
        __real_nfc_tag_14a_set_handler(handler);
        return;
    }
    g_real_14a_handler = *handler;
    nfc_tag_14a_handler_t wrapped = *handler;
    wrapped.cb_reset = yokai_wrapped_cb_reset;
    wrapped.cb_state = yokai_wrapped_cb_state;
    __real_nfc_tag_14a_set_handler(&wrapped);
}

static void fmt_nfc_cmd(char *buf, size_t cap, yokai_nfc_log_entry_t e) {
    if (e.op == 0x3A) snprintf(buf, cap, "3A%02X%02X", e.a1, e.a2);
    else if (e.op == 0x1B) snprintf(buf, cap, "1B%c", e.flags ? '+' : '-');
    else if (e.op == 0x60) snprintf(buf, cap, "60");
    else snprintf(buf, cap, "%02X%02X", e.op, e.a1);
}

#define YOKAI_DIAG_VARIANTS 5
static uint8_t g_diag_variant = 0;

static void apply_diag_variant(uint8_t img[YW4_TAG_SIZE], uint8_t v) {
    if (v == 0 || v >= YOKAI_DIAG_VARIANTS) return;
    char code[3];
    memcpy(code, img + 34, 3);
    memset(img + 16, 0, 92);
    const bool use02 = (v == 1 || v == 2 || v == 4);
    const bool long_tok = (v == 2 || v == 3 || v == 4);
    const char *host = use02 ? "ywg.jp/" : "www.ywg.jp/";
    const char *suffix = long_tok ? "hnxgjFy1234567890" : "";
    size_t hlen = strlen(host), slen = strlen(suffix);
    size_t ulen = hlen + 3 + slen;
    uint8_t *p = img + 16;
    *p++ = 0x03;
    *p++ = (uint8_t)(5 + ulen);
    *p++ = 0xD1;
    *p++ = 0x01;
    *p++ = (uint8_t)(1 + ulen);
    *p++ = 0x55;
    *p++ = use02 ? 0x02 : 0x04;
    memcpy(p, host, hlen); p += hlen;
    memcpy(p, code, 3); p += 3;
    if (slen) { memcpy(p, suffix, slen); p += slen; }
    *p++ = 0xFE;
    if (v == 4) {
        img[10] = 0xFF;
        img[11] = 0xFF;
    }
}

static bool built_in_category(const yokai_app_t *a, int category) {
    if (category==CATEGORY_DAILY || category==CATEGORY_SEARCH || category==CATEGORY_FAVORITES) return true;
    if (a->ygy_mode) return category>=0 && category<YGY_CATEGORY_COUNT;
    return category==0 || category==1 || category==2 || category==4 || category==5;
}
static const char *folder_for_category(const yokai_app_t *a) {
    if (a->category==CATEGORY_SAVED) return YOKAI_DATA_DIR;
    if (a->ygy_mode) return (a->category>=0 && a->category<YGY_CATEGORY_COUNT) ? "/yokai/y" : NULL;
    return (a->category>=0 && a->category<CATEGORY_COUNT) ? dirs[a->category] : NULL;
}

static void show_list(yokai_app_t *a);
static int find_code(const char *code) {
    for(size_t i=0;i<yw4_catalog_count;i++)if(!memcmp(yw4_catalog[i].code,code,3))return (int)i;
    return -1;
}
static bool is_favorite(const yokai_app_t *a,size_t index) {
    return index<yw4_catalog_count && index<FAVORITE_BYTES*8 && (a->favorites[index/8] & (1u<<(index%8)));
}
static void load_preferences(yokai_app_t *a) {
    vfs_driver_t *d=amiidb_storage_driver();
    if(!d)return;
    vfs_dir_t dir;vfs_obj_t obj;
    if(d->open_dir(YOKAI_FAV_DIR,&dir)==VFS_OK) {
        while(d->read_dir(&dir,&obj)==VFS_OK) {
            if(obj.type!=VFS_TYPE_REG || strlen(obj.name)!=7 || strcmp(obj.name+3,".fav"))continue;
            int i=find_code(obj.name);
            if(i>=0 && i<FAVORITE_BYTES*8)a->favorites[i/8]|=1u<<(i%8);
        }
        d->close_dir(&dir);
    }
    uint8_t flag=0;
    a->auto_uid=amiidb_storage_read(d,YOKAI_AUTO_PATH,&flag,1)&&flag==1;
}
static vfs_driver_t *prepare_storage(void) {
    vfs_driver_t *d=amiidb_storage_driver();
    if(!d)return NULL;
    d->create_dir("/yokai");
    d->create_dir(YOKAI_FAV_DIR);
    d->create_dir(YOKAI_DATA_DIR);
    return d;
}
static bool toggle_favorite(yokai_app_t *a) {
    if(a->active_index>=yw4_catalog_count || a->active_index>=FAVORITE_BYTES*8)return false;
    vfs_driver_t *d=prepare_storage();
    char path[VFS_MAX_PATH_LEN];
    snprintf(path,sizeof(path),YOKAI_FAV_DIR "/%s.fav",yw4_catalog[a->active_index].code);
    uint8_t marker=1;
    bool ok=is_favorite(a,a->active_index) ? amiidb_storage_remove(d,path) : amiidb_storage_write(d,path,&marker,1);
    if(ok) {
        a->favorites[a->active_index/8]^=1u<<(a->active_index%8);
        a->list_dirty=a->category==CATEGORY_FAVORITES;
    }
    return ok;
}
static bool toggle_auto(yokai_app_t *a) {
    uint8_t flag=!a->auto_uid;
    if(!amiidb_storage_write(prepare_storage(),YOKAI_AUTO_PATH,&flag,1))return false;
    a->auto_uid=flag;
    return true;
}
static bool save_active(yokai_app_t *a) {
    if(!a->catalog_active || a->active_index>=yw4_catalog_count)return false;
    vfs_driver_t *d=prepare_storage();
    if(!d)return false;
    const uint8_t *b=a->active_image;
    char path[VFS_MAX_PATH_LEN];vfs_obj_t obj;
    int n=snprintf(path,sizeof(path),YOKAI_DATA_DIR "/%s-%02X%02X%02X%02X%02X%02X.bin",
        yw4_catalog[a->active_index].code,b[1],b[2],b[4],b[5],b[6],b[7]);
    if(n<0 || n>=sizeof(path))return false;
    int32_t res=d->stat_file(path,&obj);
    uint8_t check[YW4_TAG_SIZE];
    if(res==VFS_OK)
        return amiidb_storage_read(d,path,check,sizeof(check))&&!memcmp(check,b,sizeof(check));
    if(res!=VFS_ERR_NOOBJ)return false;
    if(!amiidb_storage_write(d,path,a->active_image,sizeof(a->active_image)) ||
       !amiidb_storage_read(d,path,check,sizeof(check)) || memcmp(check,b,sizeof(check))) {
        d->remove_file(path);
        return false;
    }
    if(a->category==CATEGORY_SAVED)a->list_dirty=true;
    return true;
}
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
    uint8_t patched[YW4_TAG_SIZE];
    memcpy(patched, dump, YW4_TAG_SIZE);
    if (a->catalog_active) apply_diag_variant(patched, g_diag_variant);
    nfc_tag_mf0_ntag_information_t *info=(void*)buffer->buffer;
    memcpy(info->memory,patched,NTAG213_PAGES*4);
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
    a->field_seen=false;
    return true;
}
/* Poll the stock Chameleon field state in the main loop, never rekey in an
 * NFC interrupt. A field loss is not proof of a successful game reward. */
void app_yokai_tick(void) {
    yokai_app_t *a=running_yokai;
    if(a && a->nfc_active && g_nfc_log_dirty) {
        g_nfc_log_dirty=false;
        mui_update(mui());
    }
    if(!a || !a->nfc_active || !a->catalog_active || !a->auto_uid || a->saved_active)return;
    if(*(volatile bool*)&g_is_tag_emulating) {a->field_seen=true;return;}
    if(!a->field_seen)return;
    a->field_seen=false;
    uint8_t next[YW4_TAG_SIZE];
    memcpy(next,a->active_image,sizeof(next));
    if(!yw4_catalog_reset_uid(next)){
        strcpy(a->error,"IDリセット失敗");
        mui_update(mui());
        return;
    }
    if(*(volatile bool*)&g_is_tag_emulating){a->field_seen=true;return;}
    if(start_nfc(a,next)){
        memcpy(a->active_image,next,sizeof(next));
        a->error[0]=0;
    } else {
        strcpy(a->error,"NFC起動失敗");
    }
    mui_update(mui());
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
    char hdr[96];
    if (a->catalog_active) snprintf(hdr, sizeof(hdr), "V%u %s", (unsigned)g_diag_variant, a->title);
    else snprintf(hdr, sizeof(hdr), "%s", a->title);
    mui_canvas_draw_utf8_truncate(c,0,12,mui_canvas_get_width(c),hdr);
    if(a->catalog_active) {
        uint16_t tot = g_nfc_log_total;
        uint16_t rst = g_nfc_reset_cnt;
        if (tot > 0 || rst > 0) {
            uint16_t shown = tot < YOKAI_NFC_LOG_MAX ? tot : YOKAI_NFC_LOG_MAX;
            char tok[YOKAI_NFC_LOG_MAX][8];
            for (uint16_t i = 0; i < shown; i++) {
                yokai_nfc_log_entry_t e = g_nfc_log[i];
                fmt_nfc_cmd(tok[i], sizeof(tok[i]), e);
            }
            char l1[32], l2[32], l3[32];
            int n1 = snprintf(l1, sizeof(l1), "R%u N%u", (unsigned)rst, (unsigned)tot);
            for (uint16_t i = 0; i < shown && i < 2; i++)
                n1 += snprintf(l1 + n1, sizeof(l1) - n1, " %s", tok[i]);
            l2[0] = 0;
            int n2 = 0;
            for (uint16_t i = 2; i < shown && i < 5; i++)
                n2 += snprintf(l2 + n2, sizeof(l2) - n2, "%s%s", n2 ? " " : "", tok[i]);
            l3[0] = 0;
            int n3 = 0;
            for (uint16_t i = 5; i < shown && i < 8; i++)
                n3 += snprintf(l3 + n3, sizeof(l3) - n3, "%s%s", n3 ? " " : "", tok[i]);
            mui_canvas_draw_utf8(c, 0, 25, l1);
            mui_canvas_draw_utf8(c, 0, 41, l2[0] ? l2 : "(ログ消去: 左右)");
            mui_canvas_draw_utf8(c, 0, 57, l3[0] ? l3 : "左右:クリア 中央:Menu");
        } else {
            char uid[24];const uint8_t *b=a->active_image;
            snprintf(uid,sizeof(uid),"%02X:%02X:%02X:%02X:%02X:%02X:%02X",b[0],b[1],b[2],b[4],b[5],b[6],b[7]);
            mui_canvas_draw_utf8(c,0,25,uid);
            mui_canvas_draw_utf8(c,0,41,a->error[0]?a->error:(a->auto_uid&&!a->saved_active?"自動IDリセット ON":"読み取り待機"));
            mui_canvas_draw_utf8(c,0,57,"中央: メニュー");
        }
    } else {
        mui_canvas_draw_utf8(c,0,29,a->error[0]?a->error:"NFC");
        mui_canvas_draw_utf8(c,0,44,a->nfc_active?"読み取り待機":"戻る");
    }
}
static void show_detail_menu(yokai_app_t *a);
static void detail_input(mui_view_t *v,mui_input_event_t *e) {
    yokai_app_t *a=v->user_data;
    if((e->key==INPUT_KEY_LEFT || e->key==INPUT_KEY_RIGHT) && e->type==INPUT_TYPE_SHORT) {
        if (a->catalog_active) {
            if (e->key == INPUT_KEY_RIGHT) g_diag_variant = (uint8_t)((g_diag_variant + 1) % YOKAI_DIAG_VARIANTS);
            else g_diag_variant = (uint8_t)((g_diag_variant + YOKAI_DIAG_VARIANTS - 1) % YOKAI_DIAG_VARIANTS);
            yokai_nfc_log_clear();
            if (!start_nfc(a, a->active_image)) strcpy(a->error, "NFC起動失敗");
            else a->error[0] = 0;
        } else {
            yokai_nfc_log_clear();
        }
        mui_update(mui());
        return;
    }
    if(e->key==INPUT_KEY_CENTER && e->type==INPUT_TYPE_SHORT) {
        stop_nfc(a); a->qr_active=false;
        if(a->catalog_active) show_detail_menu(a);
        else mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_LIST);
    }
}
enum { MENU_RESET=1, MENU_AUTO, MENU_FAV, MENU_SAVE, MENU_DELETE, MENU_RESUME, MENU_BACK };
static void detail_menu_selected(mui_list_view_event_t event,mui_list_view_t *list,mui_list_item_t *item) {
    if(event!=MUI_LIST_VIEW_EVENT_SELECTED)return;
    yokai_app_t *a=mui_list_view_get_user_data(list);
    uintptr_t action=(uintptr_t)item->user_data;
    if(action==MENU_BACK){
        a->catalog_active=false;
        if(a->list_dirty){a->list_dirty=false;a->page=0;show_list(a);}
        else mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_LIST);
        return;
    }
    if(action==MENU_DELETE){
        if(a->saved_active && amiidb_storage_remove(amiidb_storage_driver(),a->saved_path)){
            a->catalog_active=false;a->saved_active=false;a->page=0;show_list(a);return;
        }
        strcpy(a->error,"削除失敗");
    } else {
        a->error[0]=0;
        if(action==MENU_RESET && !yw4_catalog_reset_uid(a->active_image))strcpy(a->error,"IDリセット失敗");
        if(action==MENU_AUTO && !toggle_auto(a))strcpy(a->error,"設定保存失敗");
        if(action==MENU_FAV && !toggle_favorite(a))strcpy(a->error,"お気に入り保存失敗");
        if(action==MENU_SAVE) {
            if(!save_active(a))strcpy(a->error,"保存失敗");
            else strcpy(a->error,"保存しました");
        }
    }
    if(!start_nfc(a,a->active_image))strcpy(a->error,"NFC起動失敗");
    mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);
}
static void show_detail_menu(yokai_app_t *a) {
    mui_list_view_clear_items(a->menu);
    mui_list_view_add_item(a->menu,0xe1c5,"IDリセット",(void*)MENU_RESET);
    mui_list_view_add_item_ext(a->menu,0xe1c6,"自動IDリセット",a->auto_uid?_T(ON_F):_T(OFF_F),(void*)MENU_AUTO);
    mui_list_view_add_item_ext(a->menu,ICON_FAVORITE,"お気に入り",is_favorite(a,a->active_index)?_T(ON_F):_T(OFF_F),(void*)MENU_FAV);
    mui_list_view_add_item(a->menu,ICON_DATA,"個体データ保存",(void*)MENU_SAVE);
    if(a->saved_active)mui_list_view_add_item(a->menu,ICON_DELETE,"保存データ削除",(void*)MENU_DELETE);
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
    const char *folder=folder_for_category(a);
    int len=folder?snprintf(path,sizeof(path),"%s/%s",folder,name):-1;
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
    } else if (!a->ygy_mode && a->category==3 && suffix(name,".qr")) {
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
static bool entry_matches(const yokai_app_t *a,const yw4_catalog_entry_t *entry) {
    if(a->ygy_mode) {
        if(!YGY_SUBCAT(entry->flags))return false;
        if(a->category==CATEGORY_FAVORITES)return is_favorite(a,(size_t)(entry-yw4_catalog));
        if(a->category==CATEGORY_SEARCH)return search_match(entry,a->query);
        if(a->category==CATEGORY_DAILY)return (entry->flags & YGY_FLAG_DAILY)!=0;
        return YGY_SUBCAT(entry->flags)==(uint8_t)(a->category+1);
    }
    if(entry->category==YW4_CAT_YGY)return false;
    if(a->category==CATEGORY_FAVORITES)return is_favorite(a,(size_t)(entry-yw4_catalog));
    if(a->category==CATEGORY_SEARCH)return search_match(entry,a->query);
    if(a->category==CATEGORY_DAILY)return (entry->flags & YW4_FLAG_DAILY)!=0;
    return entry->category==(uint8_t)a->category;
}
static void open_catalog(yokai_app_t *a,unsigned index) {
    if(index>=yw4_catalog_count || !entry_matches(a,&yw4_catalog[index]))return;
    a->error[0]=0;a->qr_active=false;stop_nfc(a);yokai_nfc_log_clear();
    catalog_label(a->title,sizeof(a->title),&yw4_catalog[index]);
    a->active_index=index;a->saved_active=false;a->list_dirty=false;
    a->catalog_active=yw4_catalog_image(index,a->active_image);
    if(!a->catalog_active)strcpy(a->error,"BIN未収録");
    else {
        if(a->auto_uid && !yw4_catalog_reset_uid(a->active_image))strcpy(a->error,"IDリセット失敗");
        if(!start_nfc(a,a->active_image))strcpy(a->error,"NFC起動失敗");
    }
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
    if(a->category!=CATEGORY_DAILY && a->category!=CATEGORY_SEARCH && a->category!=CATEGORY_FAVORITES) mui_list_view_add_item(a->list,ICON_FOLDER,"外部データ",(void*)CATALOG_IMPORT);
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
        else if(built_in_category(a,a->category)&&a->external_only){a->external_only=false;a->page=a->root_page;}
        else{a->category=-1;a->page=0;}
    } else if(action==SEARCH){
        mui_text_input_set_header(a->search,"種別ID検索");
        mui_text_input_set_input_text(a->search,"");
        mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_SEARCH);return;
    } else if(action==NEXT) ++a->page;
    else if(action==PREV && a->page) --a->page;
    else if(action>=QDB_BASE && !a->ygy_mode && a->category==3 && a->db_name[0]){qdb_record(a,action-QDB_BASE);return;}
    else if(action==DB_ITEM && !a->ygy_mode && a->category==3){snprintf(a->db_name,sizeof(a->db_name),"%s",string_get_cstr(item->text));a->root_page=a->page;a->page=0;}
    else if(action==CATALOG_IMPORT && built_in_category(a,a->category) && a->category!=CATEGORY_DAILY && a->category!=CATEGORY_SEARCH && a->category!=CATEGORY_FAVORITES){a->root_page=a->page;a->external_only=true;a->page=0;}
    else if(action>=CATALOG_BASE && action-CATALOG_BASE<yw4_catalog_count && built_in_category(a,a->category) && !a->external_only){open_catalog(a,action-CATALOG_BASE);return;}
    else if(action==FILE_ITEM && a->category==CATEGORY_SAVED) {
        const char *name=string_get_cstr(item->text);
        int i=strlen(name)==20 && name[3]=='-' && suffix(name,".bin") ? find_code(name) : -1;
        a->catalog_active=false;a->saved_active=false;a->list_dirty=false;a->qr_active=false;a->error[0]=0;
        snprintf(a->title,sizeof(a->title),"%s",name);
        if(i<0)strcpy(a->error,"無効な保存データ");
        else {
            snprintf(a->saved_path,sizeof(a->saved_path),YOKAI_DATA_DIR "/%s",name);
            if(!amiidb_storage_read(amiidb_storage_driver(),a->saved_path,a->active_image,sizeof(a->active_image)) ||
               !valid_dump(a->active_image)||memcmp(a->active_image+34,yw4_catalog[i].code,3))
                strcpy(a->error,"無効な保存データ");
            else {
                a->active_index=i;a->catalog_active=true;a->saved_active=true;
                catalog_label(a->title,sizeof(a->title),&yw4_catalog[i]);
                if(!start_nfc(a,a->active_image))strcpy(a->error,"NFC起動失敗");
            }
        }
        mui_view_dispatcher_switch_to_view(a->dispatcher,VIEW_DETAIL);return;
    } else if(action==FILE_ITEM && folder_for_category(a)!=NULL) {
        open_payload(a,string_get_cstr(item->text)); return;
    } else if(action>=CATEGORY_BASE && action<=CATEGORY_BASE+CATEGORY_SAVED) {
        a->category=action-CATEGORY_BASE;a->page=0;a->external_only=false;
    }
    show_list(a);
}
static void show_list(yokai_app_t *a) {
    mui_list_view_clear_items(a->list);
    if(a->category<0) {
        mui_list_view_add_item(a->list,ICON_FOLDER,a->ygy_mode?"毎日連動 (36)":"毎日連動 (40)",(void*)(uintptr_t)(CATEGORY_BASE+CATEGORY_DAILY));
        mui_list_view_add_item(a->list,ICON_SEARCH,"種別ID検索",(void*)SEARCH);
        mui_list_view_add_item(a->list,ICON_FAVORITE,"お気に入り",(void*)(uintptr_t)(CATEGORY_BASE+CATEGORY_FAVORITES));
        mui_list_view_add_item(a->list,ICON_DATA,"マイ妖怪",(void*)(uintptr_t)(CATEGORY_BASE+CATEGORY_SAVED));
        if(a->ygy_mode) {
            for(int i=0;i<YGY_CATEGORY_COUNT;i++) mui_list_view_add_item(a->list,ICON_FOLDER,ygy_names[i],(void*)(uintptr_t)(CATEGORY_BASE+i));
        } else {
            for(int i=0;i<CATEGORY_COUNT;i++) mui_list_view_add_item(a->list,ICON_FOLDER,names[i],(void*)(uintptr_t)(CATEGORY_BASE+i));
        }
    } else if(built_in_category(a,a->category)&&!a->external_only){
        catalog_page(a);
    } else if(a->db_name[0]){qdb_page(a);
    } else {
        vfs_driver_t *d=vfs_get_default_driver();
        vfs_dir_t dir;vfs_obj_t obj;unsigned seen=0,added=0;bool more=false;
        const char *folder=folder_for_category(a);
        if(d && folder && d->open_dir(folder,&dir)==VFS_OK) {
            while(d->read_dir(&dir,&obj)==VFS_OK) {
                if(obj.type!=VFS_TYPE_REG) continue;
                bool qr=!a->ygy_mode && a->category==3 && suffix(obj.name,".qr") && obj.size<=QR_MAX_PAYLOAD && obj.size>0;
                bool bin=suffix(obj.name,".bin") && obj.size==NTAG213_PAGES*4;
                bool db=!a->ygy_mode && a->category==3&&suffix(obj.name,".qdb")&&obj.size>=8+QDB_SIZE;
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
    memset(a,0,sizeof(*a));a->category=-1;a->ygy_mode=pending_ygy_mode;inst->p_handle=a;
    load_preferences(a);
    running_yokai=a;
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
    yokai_app_t *a=inst->p_handle;running_yokai=NULL;stop_nfc(a);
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
