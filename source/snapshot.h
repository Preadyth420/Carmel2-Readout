// SPDX-License-Identifier: MIT
#ifndef C2_SNAPSHOT_H
#define C2_SNAPSHOT_H
#include "types.h"
_Static_assert(PRIORITY < SETUP_LEN && PAYLOAD+SETUP_LEN+5+4==FILE_LEN,"format");

static U32 crc32(const U8 *p,U32 n) {
    U32 c=0xffffffffu;
    for(U32 i=0;i<n;++i) {
        c^=p[i];
        for(unsigned b=0;b<8;++b) c=(c>>1)^((c&1u)?0xedb88320u:0u);
    }
    return ~c;
}
static const U8 header[32]={
    'C','2','B','A','K','0','0','1', SETUP_LEN&255,SETUP_LEN>>8,0,0,
    SETUP_ATTR,0,0,0, SETUP_ID_BYTES
};
static void pack(U8 *out,const U8 *settings,const U8 *id) {
    copy_bytes(out,header,32);
    copy_bytes(out+32,id,16);
    copy_bytes(out+PAYLOAD,settings,SETUP_LEN);
    for(unsigned i=PAYLOAD+SETUP_LEN;i<FILE_LEN-4;++i) out[i]=0;
    U32 c=crc32(out,FILE_LEN-4);
    for(unsigned i=0;i<4;++i) out[FILE_LEN-4+i]=(U8)(c>>(8*i));
}
static int valid_backup(const U8 *file,const U8 *id) {
    if(!equal_bytes(file,header,32) || !equal_bytes(file+32,id,16) ||
       file[PAYLOAD+PRIORITY]!=1 || load32(file+FILE_LEN-4)!=crc32(file,FILE_LEN-4))
        return 0;
    for(unsigned i=PAYLOAD+SETUP_LEN;i<FILE_LEN-4;++i) if(file[i]!=0) return 0;
    return 1;
}
#endif
