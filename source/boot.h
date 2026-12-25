// SPDX-License-Identifier: MIT
// Read and validate complete boot sets. No dynamic allocation or recursion.
#ifndef C2_BOOT_H
#define C2_BOOT_H
#include "types.h"

static int boot_id(const U8 *key) {
    int v=0;
    for (int i=0;i<4;i++) {
        int c=key[i];
        if(c>='0' && c<='9') c-='0';
        else if(c>='A' && c<='F') c=c-'A'+10;
        else if(c>='a' && c<='f') c=c-'a'+10;
        else return -1;
        v=(v<<4)|c;
    }
    return v;
}
static int valid_option(const U8 *b,U32 n) {
    if(n<12 || n>ITEM_MAX) return 0;
    U32 size=load16(b+4),p=6;
    // Description is NUL-terminated UTF-16. OptionalData is opaque.
    while(p+2<=n && load16(b+p)!=0) p+=2;
    if(p+2>n || size<4 || size>n-p-2) return 0;
    p+=2;
    U32 end=p+size;
    while(p+4<=end) {
        U32 len=load16(b+p+2);
        if(len<4 || len>end-p) return 0;
        if(b[p]==0x7f) {
            if(len!=4 || (b[p+1]!=0xff && b[p+1]!=1)) return 0;
            if(p+4==end) return b[p+1]==0xff;
        }
        p+=len;
    }
    return 0;
}
static void boot_clear(BootSet *s) { s->count=0; s->order_len=0; s->used=0; }
static const Item *lookup(const BootSet *s,int id) {
    for(U32 j=0;j<s->count;j++)
        if(boot_id(s->items[j].key)==id) return &s->items[j];
    return 0;
}
static int boot_add(BootSet *s,const U8 *key,const U8 *data,U32 length) {
    int id=boot_id(key);
    if(id<0 || s->count>=BOOT_MAX || s->used>BOOT_BYTES || length>BOOT_BYTES-s->used ||
       !valid_option(data,length) || lookup(s,id)) return 0;
    U32 j=s->count;
    while(j && boot_id(s->items[j-1].key)>id) {
        s->items[j]=s->items[j-1];
        --j;
    }
    copy_bytes(s->items[j].key,key,4);
    s->items[j].offset=s->used;
    s->items[j].length=length;
    copy_bytes(s->payload+s->used,data,length);
    s->used+=length; s->count++;
    return 1;
}
static int boot_valid(const BootSet *s,int original) {
    if(s->count>BOOT_MAX || s->used>BOOT_BYTES || s->order_len>2*BOOT_MAX ||
       (s->order_len&1) || (original && !s->order_len)) return 0;
    int prev=-1;
    U32 sum=0;
    for(U32 j=0;j<s->count;j++) {
        const Item *p=&s->items[j];
        int id=boot_id(p->key);
        if(id<=prev || p->offset>s->used || p->length>s->used-p->offset ||
           !valid_option(s->payload+p->offset,p->length)) return 0;
        for(U32 k=0;k<j;k++){
            const Item *q=&s->items[k];
            if(q->offset<p->offset+p->length && p->offset<q->offset+q->length) return 0;
        }
        prev=id; sum+=p->length;
    }
    if(sum!=s->used) return 0;
    for(U32 j=0;j<s->order_len;j+=2) {
        int id=(int)load16(s->order+j);
        if(original && !lookup(s,id)) return 0;
        for(U32 k=0;k<j;k+=2)
            if((int)load16(s->order+k)==id) return 0;
    }
    return 1;
}
static int same_entry(const BootSet *a,const Item *x,const BootSet *b,const Item *y) {
    return x->length==y->length && equal_bytes(x->key,y->key,4) &&
        equal_bytes(a->payload+x->offset,b->payload+y->offset,x->length);
}
static int boot_equal(const BootSet *a,const BootSet *b) {
    if(!boot_valid(a,0) || !boot_valid(b,0) || a->count!=b->count ||
       a->order_len!=b->order_len || !equal_bytes(a->order,b->order,a->order_len)) return 0;
    for(U32 j=0;j<a->count;j++) if(!same_entry(a,&a->items[j],b,&b->items[j])) return 0;
    return 1;
}
#endif
