// SPDX-License-Identifier: MIT
// Enumerate the global namespace, including options absent from BootOrder.
// Fixed, bounded buffers. Fail closed on unsupported encodings and read errors.
#ifndef C2_UEFI_BOOT_H
#define C2_UEFI_BOOT_H
#include "types.h"
static int read_bootset(BootSet *s);
#include "boot.h"
static EFI_GUID global_id=EFI_GLOBAL_VARIABLE;
static CHAR16 order_name[]=L"BootOrder";
static CHAR16 cursor[2048];
static U8 option[ITEM_MAX];
static int read_bootset(BootSet *s) {
    EFI_RUNTIME_SERVICES *rt=st->RuntimeServices;
    EFI_GUID guid={0};
    boot_clear(s);
    cursor[0]=0;
    if(!rt->GetNextVariableName) return 0;
    for(U32 i=0;i<4096;i++) {
        UINTN n=sizeof cursor;
        EFI_STATUS rc=rt->GetNextVariableName(&n,cursor,&guid);
        if(rc==EFI_NOT_FOUND) {
            n=sizeof s->order;
            UINT32 a=0;
            rc=rt->GetVariable(order_name,&global_id,&a,&n,s->order);
            if(rc==EFI_NOT_FOUND) return boot_valid(s,0);
            if(rc!=EFI_SUCCESS || a!=7 || !n || n>sizeof s->order) return 0;
            s->order_len=(U32)n;
            return boot_valid(s,0);
        }
        if(rc!=EFI_SUCCESS || n<4 || n>sizeof cursor || n%2 || cursor[n/2-1]) return 0;
        for(UINTN j=0;j<n/2-1;j++) if(!cursor[j]) return 0;
        if(n!=18 || !equal_bytes((U8*)&guid,(U8*)&global_id,16) ||
           !equal_bytes((U8*)cursor,(U8*)order_name,8)) continue;
        U8 key[4];
        for(unsigned j=0;j<4;j++) key[j]=cursor[j+4]<128?(U8)cursor[j+4]:0;
        if(boot_id(key)<0) continue; // e.g. BootNext
        CHAR16 name[9];
        copy_bytes((U8*)name,(U8*)cursor,18);
        n=sizeof option;
        UINT32 a=0;
        if(rt->GetVariable(name,&global_id,&a,&n,option)!=EFI_SUCCESS ||
           a!=7 || n>ITEM_MAX || !boot_add(s,key,option,(U32)n)) return 0;
    }
    return 0;
}
#endif
