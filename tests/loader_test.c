// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define BACKUP_ONLY 1
#include "../source/loader.h"

int main(void) {
    static const char path[]="\\EFI\\Microsoft\\Boot\\bootmgfw.efi";
    static const U8 key[]="BEEF";
    static BootSet s,copy;
    const unsigned node=4+2*sizeof path;
    U8 b[8+node+4+2*sizeof path];
    memset(b,0,sizeof b);
    b[0]=1; b[4]=node+4;
    b[8]=4; b[9]=4; b[10]=node;
    for(unsigned i=0;i<sizeof path;i++) b[12+2*i]=path[i];
    b[8+node]=127; b[9+node]=255; b[10+node]=4;
    // Place a valid-looking string in OptionalData too. It must never count.
    memcpy(b+12+node,b+12,2*sizeof path);
    assert(windows_path(b,sizeof b));
    for(unsigned i=0;i<12+node;i++) assert(!windows_path(b,i));
    b[12]='?'; assert(!windows_path(b,sizeof b)); b[12]=92;
    b[9]=1; assert(!windows_path(b,sizeof b)); b[9]=4;
    b[0]=0; assert(!windows_path(b,sizeof b)); b[0]=1;
    boot_clear(&s);
    assert(boot_add(&s,key,b,sizeof b));
    const U8 other[]="0001";
    b[0]=0;
    assert(boot_add(&s,other,b,sizeof b));
    s.order[0]=1;s.order[1]=0;s.order_len=2;
    assert(!windows_entry(&s));
    s.order[2]=0xef;s.order[3]=0xbe;s.order_len=4;
    copy=s;
    assert(windows_entry(&s)==lookup(&s,0xbeef));
    assert(boot_equal(&s,&copy));
    puts("PASS Windows path detection, including truncation, inactive and unlisted options");
    return 0;
}
