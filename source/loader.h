// SPDX-License-Identifier: MIT
// Diagnostic only. Examine a file path node inside an active, ordered
// EFI_LOAD_OPTION. Never trust the description or scan its OptionalData.
#ifndef C2_LOADER_H
#define C2_LOADER_H
#include "boot.h"
static int windows_path(const U8 *data,U32 length) {
    static const char target[]="\\efi\\microsoft\\boot\\bootmgfw.efi";
    if(!valid_option(data,length) || !(load32(data)&1)) return 0;
    U32 p=6;
    while(load16(data+p)) p+=2; // validated and bounded in valid_option
    p+=2;
    U32 end=p+load16(data+4);
    while(p<end) {
        U32 n=load16(data+p+2);
        if(data[p]==4 && data[p+1]==4 && n==4+2*sizeof target) {
            U32 j=0;
            for(;j<sizeof target;j++) {
                U32 c=load16(data+p+4+2*j);
                if(c>='A' && c<='Z') c+=32;
                if(c!=(U8)target[j]) break;
            }
            if(j==sizeof target) return 1;
        }
        p+=n;
    }
    return 0;
}
static const Item *windows_entry(const BootSet *set) {
    if(!boot_valid(set,1)) return 0;
    for(U32 j=0;j<set->order_len;j+=2) {
        const Item *x=lookup(set,load16(set->order+j));
        if(x && windows_path(set->payload+x->offset,x->length)) return x;
    }
    return 0;
}
#endif
