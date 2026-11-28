/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "yw4_catalog.h"
#include <string.h>
#include "yw4_catalog.generated.inc"

bool yw4_catalog_image(size_t index, uint8_t out[YW4_TAG_SIZE]) {
    if (!out || index >= yw4_catalog_count) return false;
    const yw4_catalog_entry_t *entry = &yw4_catalog[index];
    if (entry->payload_index >= sizeof(yw4_payloads)/sizeof(yw4_payloads[0])) return false;
    const uint8_t *p = yw4_payloads[entry->payload_index];
    static const uint8_t ndef_prefix[] = {0x03,0x13,0xd1,0x01,0x0f,0x55,0x04,
        'w','w','w','.','y','w','g','.','j','p','/'};
    static const uint8_t config[] = {0,0,0,0xbd,4,0,0,0x1c,0xc0,0,0,0};
    memset(out,0,YW4_TAG_SIZE);
    out[0]=4;out[1]=p[0];out[2]=p[1];out[3]=0x88^4^p[0]^p[1];
    memcpy(out+4,p+2,4);
    out[8]=p[2]^p[3]^p[4]^p[5];out[9]=0x48;
    memcpy(out+12,(const uint8_t[]){0xe1,0x11,0x12,0x0f},4);
    memcpy(out+16,ndef_prefix,sizeof(ndef_prefix));
    memcpy(out+16+sizeof(ndef_prefix),entry->code,3);out[37]=0xfe;
    memcpy(out+108,(const uint8_t[]){0xba,0xb0,1,1},4);
    memcpy(out+112,p+6,48);
    memcpy(out+160,config,sizeof(config));
    memcpy(out+172,p+54,4);out[176]=0xbe;out[177]=0xef;
    return true;
}
