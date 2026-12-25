// SPDX-License-Identifier: MIT
#ifndef C2_ARCHIVE_H
#define C2_ARCHIVE_H
#include "snapshot.h"
#include "boot.h"
#include "sha256.h"

static const U8 signature[8]={'C','2','B','O','O','T','0','1'};
static void store32(U8 *out,U32 n) {
    for(unsigned i=0;i<4;++i) out[i]=(U8)(n>>(i*8));
}
static U32 encode_full(U8 *out,const U8 *settings,const U8 *id,const BootSet *boot) {
    if(settings[PRIORITY]!=1 || !boot_valid(boot,1)) return 0;
    pack(out,settings,id);
    copy_bytes(out+368,signature,8);
    store32(out+376,boot->count);
    store32(out+380,boot->order_len);
    copy_bytes(out+384,boot->order,boot->order_len);
    U32 p=384+boot->order_len;
    for(U32 i=0;i<boot->count;i++) {
        const Item *x=boot->items+i;
        copy_bytes(out+p,x->key,4);
        store32(out+p+4,x->length);
        copy_bytes(out+p+8,boot->payload+x->offset,x->length);
        p+=8+x->length;
    }
    sha256(out,p,out+p);
    return p+32;
}
static int decode_full(BootSet *dst,const U8 *raw,U32 len,const U8 *id) {
    boot_clear(dst);
    if(len<416 || len>FULL_MAX || !valid_backup(raw,id) ||
       !equal_bytes(raw+368,signature,8)) return 0;
    U32 end=len-32, count=load32(raw+376), order=load32(raw+380);
    if(!count || count>BOOT_MAX || !order || (order&1) ||
       order>2*BOOT_MAX || order>end-384) return 0;
    U8 sum[32];
    sha256(raw,end,sum);
    if(!equal_bytes(sum,raw+end,32)) return 0;
    dst->order_len=order;
    copy_bytes(dst->order,raw+384,order);
    U32 p=384+order;
    int prev=-1;
    for(U32 i=0;i<count;i++) {
        if(end-p<8) return 0;
        int number=boot_id(raw+p);
        U32 n=load32(raw+p+4);
        if(number<=prev || n>end-p-8 || !boot_add(dst,raw+p,raw+p+8,n)) return 0;
        prev=number;
        p+=8+n;
    }
    return p==end && boot_valid(dst,1);
}
#endif
