/* SPDX-License-Identifier: GPL-3.0-or-later */
/* YW4 NFC layout and cryptographic derivation independently implemented from
 * https://github.com/mar1mo-41414/switch-youkaiwatch4-medal (MIT).
 * This constructs a virtual NTAG213, not a byte-exact physical toy dump. */
#include "yokai_sword.h"
#include "mbedtls/md.h"
#include "mbedtls/aes.h"
#include <string.h>

static bool valid_code(const char code[4]) {
    for (unsigned i=0;i<3;i++) {
        char c=code[i];
        if (!((c>='0'&&c<='9')||(c>='A'&&c<='Z'))) return false;
    }
    return code[3]==0;
}

bool yokai_sword_generate(const char code[4], const uint8_t seed[8], uint8_t tag[180]) {
    if (!valid_code(code)) return false;
    const mbedtls_md_info_t *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md) return false;
    /* Stable per device and product: selecting again does not rotate UID. */
    uint8_t identity[11], digest[32], uid[7]={4};
    memcpy(identity,seed,8);
    memcpy(identity+8,code,3);
    if (mbedtls_md(md,identity,sizeof(identity),digest)!=0) return false;
    memcpy(uid+1,digest,6);

    static const uint8_t k1[]="DKtjn3JAZc", k2[]="5g9D63n8Mt";
    static const uint8_t sbox[16]={4,9,15,0,5,10,14,1,6,11,13,2,7,12,3,8};
    if (mbedtls_md_hmac(md,k1,sizeof(k1)-1,uid,sizeof(uid),digest)!=0) return false;
    for (unsigned i=0;i<sizeof(digest);i++) digest[i]=(sbox[digest[i]>>4]<<4)|sbox[digest[i]&15];
    uint8_t h[32];
    if (mbedtls_md_hmac(md,k2,sizeof(k2)-1,digest,sizeof(digest),h)!=0) return false;
    uint8_t counter[16]={0}, stream[16]={0}, plain[48]={0};
    memcpy(counter,h+24,8);
    memcpy(counter+8,uid,7);
    for(unsigned i=0;i<15;i++) counter[i]^=h[i];
    unsigned number=0;
    for(unsigned i=0;i<3;i++) number=number*36+(code[i]<='9'?code[i]-'0':code[i]-'A'+10);
    number=number>=28652?number-28652:0;
    if(number>9999)return false;
    for(int i=3;i>=0;i--){plain[i]=(uint8_t)('0'+number%10);number/=10;}
    memcpy(plain+4,code,3);
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<15;j++)plain[i*16+15]+=plain[i*16+j];

    uint8_t encrypted[48];
    mbedtls_aes_context aes;
    size_t pos=0;
    mbedtls_aes_init(&aes);
    int rc=mbedtls_aes_setkey_enc(&aes,h,128);
    if(rc==0)rc=mbedtls_aes_crypt_ctr(&aes,sizeof(plain),&pos,counter,stream,plain,encrypted);
    mbedtls_aes_free(&aes);
    if(rc!=0)return false;

    memset(tag,0,180);
    memcpy(tag,uid,3);
    tag[3]=0x88^uid[0]^uid[1]^uid[2];
    memcpy(tag+4,uid+3,4);
    tag[8]=uid[3]^uid[4]^uid[5]^uid[6];
    tag[9]=0x48; // virtual NTAG213 internal byte
    memcpy(tag+12,(const uint8_t[]){0xe1,0x11,0x12,0x0f},4);
    /* Minimal URI record containing the published type code. The original
     * toy-specific URL token and silicon originality signature are unknown. */
    static const char host[]="www.ywg.jp/";
    const unsigned uri_len=sizeof(host)-1+3;
    tag[16]=0x03; tag[17]=5+uri_len;
    tag[18]=0xd1; tag[19]=1; tag[20]=1+uri_len;
    tag[21]='U'; tag[22]=0x04; // https://
    memcpy(tag+23,host,sizeof(host)-1);
    memcpy(tag+23+sizeof(host)-1,code,3);
    tag[23+uri_len]=0xfe;
    memcpy(tag+108,(const uint8_t[]){0xba,0xb0,0x01,0x01},4);
    memcpy(tag+112,encrypted,sizeof(encrypted));
    tag[167]=0x1c; // AUTH0, page 41 byte 3
    tag[168]=0x80; // ACCESS: protected reads
    memcpy(tag+172,h+28,4);
    tag[176]=0xbe;tag[177]=0xef;
    return true;
}
