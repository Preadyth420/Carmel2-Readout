// SPDX-License-Identifier: MIT
// Deliberately narrow. Firmware supplies the SMBIOS pointers and device path.
// Like all UEFI apps this trusts the firmware to provide readable memory.
#ifndef C2_HARDWARE_H
#define C2_HARDWARE_H
#include "types.h"

static int checksum_ok(const U8 *bytes,U32 size) {
    U8 sum=0;
    for(U32 i=0;i<size;i++) sum=(U8)(sum+bytes[i]);
    return sum==0;
}
static int string_is(const U8 *s,const U8 *end,U8 index,const char *expected) {
    if(index==0) return 0;
    while(--index) {
        while(s<end && *s) ++s;
        if(s==end) return 0;
        ++s;
    }
    while(s<end && *s==' ') ++s;
    while(*expected) {
        if(s>=end || *s++!=(U8)*expected++) return 0;
    }
    while(s<end && *s==' ') ++s;
    return s<end && !*s;
}
static int valid_id(const U8 *p) {
    U8 all=255,any=0;
    for(unsigned i=0;i<16;i++) {all&=p[i];any|=p[i];}
    return all!=255 && any!=0;
}
static int identify(const EFI_SYSTEM_TABLE *st,U8 *id) {
    static const EFI_GUID guid=SMBIOS_TABLE_GUID;
    const U8 *ep=0;
    if(!st->ConfigurationTable || st->NumberOfTableEntries>4096) return 0;
    for(UINTN i=0;i<st->NumberOfTableEntries;i++) {
        const EFI_CONFIGURATION_TABLE *t=st->ConfigurationTable+i;
        if(equal_bytes((const U8*)&t->VendorGuid,(const U8*)&guid,16)) {
            if(ep || !t->VendorTable) return 0;
            ep=t->VendorTable;
        }
    }
    if(!ep || load32(ep)!=0x5f4d535f || ep[5]!=31 || ep[6]!=2 ||
       !checksum_ok(ep,31) || load32(ep+16)!=0x494d445f ||
       ep[20]!='_' || !checksum_ok(ep+16,15)) return 0;
    U64 base=load32(ep+24), len=load16(ep+22);
    if(base<4096 || len<6 || base+len>0x100000000ULL) return 0;
    const U8 *p=(const U8*)base,*end=p+len;
    U32 seen=0;
    for(U32 i=0;i<load16(ep+28);i++) {
        if(end-p<6 || p[1]<4 || p[1]>end-p-2) return 0;
        const U8 *s=p+p[1],*q=s;
        while(end-q>=2 && (q[0] || q[1])) ++q;
        if(end-q<2) return 0;
        if(p[0]==127) break;
        if(p[0]<=2) {
            U32 flag=1u<<p[0];
            if((seen&flag) || p[1]<6) return 0;
            seen|=flag;
            if(p[0]==0 && (!string_is(s,q+1,p[4],"AMI") ||
                           !string_is(s,q+1,p[5],"7.16"))) return 0;
            if(p[0]==1) {
                if(p[1]<24 || !string_is(s,q+1,p[4],"Hewlett-Packard") ||
                   !string_is(s,q+1,p[5],"p7-1170t") || !valid_id(p+8)) return 0;
                copy_bytes(id,p+8,16);
            }
            if(p[0]==2 && (p[1]<7 || !string_is(s,q+1,p[4],"PEGATRON CORPORATION") ||
                           !string_is(s,q+1,p[5],"2AC2") ||
                           !string_is(s,q+1,p[6],"2.00"))) return 0;
        }
        p=q+2;
    }
    return seen==7;
}
// Match a physical USB messaging node, not a file path, network or SATA disk.
static int usb_path(const U8 *p) {
    int usb=0;
    for(unsigned i=0;p && i<64;++i) {
        U32 n=load16(p+2);
        if(n<4 || n>1024) return 0;
        if(p[0]==END_DEVICE_PATH_TYPE)
            return usb && n==4 && p[1]==END_ENTIRE_DEVICE_PATH_SUBTYPE;
        if(p[0]==MESSAGING_DEVICE_PATH && p[1]==MSG_USB_DP && n==6) usb=1;
        p+=n;
    }
    return 0;
}
#endif
