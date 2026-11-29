/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "yw4_catalog.h"
#include <string.h>
#include "mbedtls/md.h"
#include "mbedtls/aes.h"
#include "utils2.h"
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

/* Same format as the existing offline generator. Keep the complete plaintext
 * and all non-UID-dependent pages intact. No persistent write is performed. */
static bool derive(const uint8_t uid[7], uint8_t digest[32], uint8_t iv[16]) {
    static const uint8_t k1[] = "DKtjn3JAZc";
    static const uint8_t k2[] = "5g9D63n8Mt";
    static const uint8_t nibble[] = {4,9,15,0,5,10,14,1,6,11,13,2,7,12,3,8};
    uint8_t h[32];
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md || mbedtls_md_hmac(md,k1,sizeof(k1)-1,uid,7,h)) return false;
    for (unsigned i=0;i<32;i++) h[i]=(nibble[h[i]>>4]<<4)|nibble[h[i]&15];
    if (mbedtls_md_hmac(md,k2,sizeof(k2)-1,h,32,digest)) return false;
    memcpy(iv,digest+24,8);
    memcpy(iv+8,uid,7);
    iv[15]=0;
    for (unsigned i=0;i<15;i++) iv[i]^=digest[i];
    return true;
}
static bool transform(const uint8_t key[32],uint8_t iv[16],const uint8_t in[48],uint8_t out[48]) {
    mbedtls_aes_context ctx;
    uint8_t stream[16]={0};
    size_t offset=0;
    mbedtls_aes_init(&ctx);
    int err=mbedtls_aes_setkey_enc(&ctx,key,128);
    if (!err) err=mbedtls_aes_crypt_ctr(&ctx,48,&offset,iv,stream,in,out);
    mbedtls_aes_free(&ctx);
    return err==0;
}
bool yw4_catalog_reset_uid(uint8_t image[YW4_TAG_SIZE]) {
    if(!image || image[0]!=4 || image[4]==0x88 ||
       image[3]!=(uint8_t)(0x88^image[0]^image[1]^image[2]) ||
       image[8]!=(uint8_t)(image[4]^image[5]^image[6]^image[7])) return false;
    uint8_t old_uid[7],uid[7],key[32],iv[16],plain[48],cipher[48];
    memcpy(old_uid,image,3);memcpy(old_uid+3,image+4,4);
    if(!derive(old_uid,key,iv) || memcmp(key+28,image+172,4) ||
       !transform(key,iv,image+112,plain)) return false;
    for(unsigned block=0;block<48;block+=16) {
        uint8_t sum=0;
        for(unsigned j=0;j<15;j++)sum+=plain[block+j];
        if(sum!=plain[block+15])return false;
    }
    if(memcmp(plain+4,image+34,3)) return false;
    bool found=false;
    for(unsigned tries=0;tries<8;tries++) {
        uid[0]=4;
        if(utils_rand_bytes(uid+1,6)!=0) return false;
        if(uid[3]!=0x88 && memcmp(uid,old_uid,7)){found=true;break;}
    }
    if(!found || !derive(uid,key,iv) || !transform(key,iv,plain,cipher))return false;
    memcpy(image,uid,3);
    image[3]=0x88^uid[0]^uid[1]^uid[2];
    memcpy(image+4,uid+3,4);
    image[8]=uid[3]^uid[4]^uid[5]^uid[6];
    memcpy(image+112,cipher,48);
    memcpy(image+172,key+28,4);
    return true;
}
