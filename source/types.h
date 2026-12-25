// SPDX-License-Identifier: MIT
#ifndef C2_TYPES_H
#define C2_TYPES_H
typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned int U32;
typedef unsigned long long U64;
_Static_assert(sizeof(U8)==1 && sizeof(U16)==2 && sizeof(U32)==4 && sizeof(U64)==8,
               "Unsupported integer widths");
enum { SETUP_LEN=311, PRIORITY=0x4D, SETUP_ATTR=7, FILE_LEN=368, PAYLOAD=48 };
// EC87D643-EBA4-4BB5-A1E5-3F3E36B20DA9, x64 UEFI in-memory order.
#define SETUP_ID_BYTES 0x43,0xd6,0x87,0xec,0xa4,0xeb,0xb5,0x4b,0xa1,0xe5,0x3f,0x3e,0x36,0xb2,0x0d,0xa9

static inline void copy_bytes(U8 *to,const U8 *from,U32 n) {
    for (U32 i=0; i<n; ++i) to[i]=from[i];
}
static inline int equal_bytes(const U8 *a,const U8 *b,U32 n) {
    for (U32 i=0; i<n; ++i) if(a[i]!=b[i]) return 0;
    return 1;
}
static inline U32 load16(const U8 *p) {return p[0] | ((U32)p[1]<<8);}
static inline U32 load32(const U8 *p) {return load16(p) | (load16(p+2)<<16);}
#endif

#ifndef C2_BOOT_TYPES_H
#define C2_BOOT_TYPES_H
enum { BOOT_MAX=64, BOOT_BYTES=65536, ITEM_MAX=8192, FULL_MAX=384+128+64*8+65536+32 };
typedef struct {U8 key[4]; U32 offset,length;} Item;
typedef struct {U32 count,order_len,used; U8 order[2*BOOT_MAX]; Item items[BOOT_MAX]; U8 payload[BOOT_BYTES];} BootSet;
#endif
