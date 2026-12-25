// Carmel2 Readout 1.0 | x64 UEFI application | SPDX-License-Identifier: MIT
// No standard library. Only variable service declared or called is GetVariable.
// The SMBIOS 2.x parser is for this 2011 HP's SMBIOS 2.6 firmware.
typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned int U32;
typedef unsigned long long U64;
typedef U64 Status;
typedef void *Event;
typedef struct { U32 a; U16 b,c; U8 d[8]; } Guid;
typedef struct { Guid id; const U8 *table; } Config;
typedef struct Out Out;
typedef struct In In;
typedef struct { U16 scan, unicode; } Key;
struct In {
    void *reserved;
    Status (*read)(In *, Key *);
    Event available;
};
struct Out {
    void *reserved;
    Status (*print)(Out *, const U16 *);
    void *unused[3];
    Status (*color)(Out *, U64);
    Status (*clear)(Out *);
};
typedef struct {
    U8 unused[72];
    Status (*get)(const U16 *, const Guid *, U32 *, U64 *, U8 *);
} Runtime;
typedef struct {
    U8 unused[80];
    Status (*create)(U32,U64,void *,void *,Event *);
    Status (*arm)(Event,U32,U64);
    Status (*wait)(U64,Event *,U64 *);
    void *unused2;
    Status (*close)(Event);
} Boot;
typedef struct {
    U64 signature;
    U8 skip[32];
    void *inputHandle;
    In *input;
    void *outputHandle;
    Out *output;
    void *errors[2];
    Runtime *rt;
    Boot *boot;
    U64 count;
    const Config *tables;
} System;
#define AT(T,F,N) _Static_assert(__builtin_offsetof(T,F)==(N), #F)
AT(System,input,48); AT(System,output,64); AT(System,rt,88);
AT(System,boot,96); AT(System,tables,112); AT(Runtime,get,72);
AT(Boot,create,80); AT(Boot,wait,96); AT(Boot,close,112); AT(Out,clear,48);
_Static_assert(sizeof(Config)==24 && sizeof(L'X')==2, "Requires x64 Windows ABI");
#define ERROR(n) (0x8000000000000000ULL | (n))
#define SIZE 311
#define OFFSET 0x4d
static const Guid smbios={0xeb9d2d31,0x2d88,0x11d3,{0x9a,0x16,0,0x90,0x27,0x3f,0xc1,0x4d}};
static const Guid setup={0xec87d643,0xeba4,0x4bb5,{0xa1,0xe5,0x3f,0x3e,0x36,0xb2,0x0d,0xa9}};
static int same(const Guid *a,const Guid *b) {
    for(unsigned i=0;i<16;i++) if(((const U8*)a)[i]!=((const U8*)b)[i]) return 0;
    return 1;
}
static int check(const U8 *p,U32 n) {
    U8 sum=0;
    for(U32 i=0;i<n;i++) sum+=p[i];
    return sum==0;
}
static U32 le16(const U8 *p) {return p[0]+(p[1]<<8);}
static U32 le32(const U8 *p) {return le16(p)+(le16(p+2)<<16);}
// Compare one indexed SMBIOS string, ignoring outer spaces. Never print raw DMI.
static int equals(const U8 *p, const U8 *end, U8 index, const char *value) {
    if (!index) return 0;
    while (--index) {
        while (p<end && *p) ++p;
        if (p==end) return 0;
        ++p;
    }
    while (p<end && *p==' ') ++p;
    while (*value) {
        if (p>=end || *p++!=(U8)*value++) return 0;
    }
    while (p<end && *p==' ') ++p;
    return p<end && !*p;
}
enum {FOUND=1,BOARD=2,BIOS=4, MATCH=7};
static int identify(const System *st) {
    const U8 *ep=0;
    if (!st->tables || st->count>4096) return 0;
    for (U64 i=0;i<st->count;i++) if(same(&st->tables[i].id,&smbios)) {
        if(ep) return 0;
        ep=st->tables[i].table;
    }
    if (!ep || le32(ep)!=0x5f4d535f || ep[5]!=31 || ep[6]!=2 ||
        !check(ep,31) || le32(ep+16)!=0x494d445f || ep[20]!='_' ||
        !check(ep+16,15)) return 0;
    U64 base=le32(ep+24), len=le16(ep+22);
    if(base<4096 || len<6 || base+len>0x100000000ULL) return 0;
    const U8 *p=(const U8*)base,*end=p+len;
    int result=FOUND, seen=0;
    for (U32 i=0;i<le16(ep+28);i++) {
        if(end-p<6 || p[1]<4 || p[1]>end-p-2) return 0;
        const U8 *strings=p+p[1], *q=strings;
        while (end-q>=2 && (q[0] || q[1])) ++q;
        if (end-q<2) return 0;
        if (p[0]==127) break;
        if (p[0]==0 || p[0]==2) {
            int flag=p[0]==0 ? BIOS : BOARD;
            if ((seen&flag) || p[1]<6) return 0;
            seen|=flag;
            if (equals(strings,q+1,p[5],flag==BIOS ? "7.16":"2AC2")) result|=flag;
        }
        p=q+2;
    }
    return result;
}
enum { WHITE=15, CYAN=11, YELLOW=14, GRAY=7, GREEN=10 };
static void put(Out *o,U64 c,const U16 *s) {o->color(o,c);o->print(o,s);}
static void hex(Out *o,U64 v,int n) {
    U16 buf[19];
    buf[0]='0';buf[1]='x';buf[n+2]=0;
    while(n) {buf[n+1]=L"0123456789ABCDEF"[v&15];v>>=4;--n;}
    o->print(o,buf);
}
static void decimal(Out *o,U64 v) {
    U16 buf[21]; int i=20; buf[i]=0;
    do {buf[--i]=(U16)('0'+v%10);v/=10;} while(v);
    o->print(o,buf+i);
}
static void report(System *st) {
    Out *o=st->output;
    int id=identify(st);
    if (!(id&FOUND)) {
        put(o,YELLOW,L"  STOP   Could not verify the SMBIOS 2.x hardware record.\r\n");
        put(o,WHITE,L"  Skipped the firmware variable. No result.\r\n");
        return;
    }
    put(o,GRAY,L"  Board       "); put(o,id&BOARD?WHITE:YELLOW,id&BOARD?L"2AC2":L"2AC2 not confirmed");
    put(o,GRAY,L"\r\n  BIOS        "); put(o,id&BIOS?WHITE:YELLOW,id&BIOS?L"7.16":L"7.16 not confirmed");
    if (id!=MATCH || !st->rt || !st->rt->get) {
        put(o,YELLOW,L"\r\n\r\n  STOP   Required hardware or service unavailable. Read skipped.\r\n");
        return;
    }
    U8 data[SIZE]; U64 size=SIZE; U32 attrs=0;
    Status rc=st->rt->get(L"Setup",&setup,&attrs,&size,data);
    put(o,GRAY,L"\r\n  Setup       ");
    if (rc && rc!=ERROR(5)) {
        put(o,YELLOW,rc==ERROR(14)?L"Variable not found":L"Read failed");
        put(o,GRAY,L"  /  ");hex(o,rc,16);
        put(o,YELLOW,L"\r\n\r\n  STOP   No priority value available.\r\n");
        return;
    }
    decimal(o,size);put(o,GRAY,L" bytes");
    if (rc || size!=SIZE || (attrs & ~7u) || !(attrs&2)) {
        put(o,YELLOW,L"\r\n\r\n  STOP   Unexpected size or attributes. Expected 311 bytes.\r\n");
        return;
    }
    U8 v=data[OFFSET];
    put(o,GRAY,L"  /  Offset 0x4D\r\n\r\n");
    put(o,CYAN,L"  PCI ROM PRIORITY\r\n");
    static const U16 * const labels[]={L"  Legacy ROM",L"  EFI Compatible ROM",L"  Unknown value"};
    put(o,v>1?YELLOW:GREEN,labels[v>1?2:v]);
    put(o,WHITE,L"  (");hex(o,v,2);put(o,WHITE,L")\r\n");
    if (v<2) {
        put(o,GRAY,L"\r\n  This is the stored preference when a card offers both formats.\r\n");
        put(o,GRAY,L"  It cannot confirm why a graphics card fails to start.\r\n");
    } else put(o,YELLOW,L"  No interpretation for this value.\r\n");
}
// Drain any queued boot-menu key. Wait for Enter/Esc or a three-minute timer.
static void pauseScreen(System *s) {
    Boot *b=s->boot; In *in=s->input; Key k; Event ev[2]; U64 which;
    if (!b || !in || !in->available) return;
    ev[0]=in->available;
    for(int j=0;j<16 && !in->read(in,&k);++j) {}
    if(b->create(0x80000000u,0,0,0,&ev[1])) return;
    if(!b->arm(ev[1],2,1800000000ULL)) {
        while(!b->wait(2,ev,&which) && which==0) {
            if(in->read(in,&k)) break;
            if(k.unicode==13 || k.scan==23) break;
        }
    }
    b->close(ev[1]);
}
Status efi_main(void *image, System *st) {
    (void)image;
    if (!st || st->signature!=0x5453595320494249ULL || !st->output) return ERROR(3);
    Out *o=st->output;
    o->color(o,GRAY);o->clear(o);
    put(o,CYAN,L"\r\n  CARMEL2   /   Graphics firmware check                    READ ONLY   1.0\r\n");
    put(o,GRAY,L"  ----------------------------------------------------------------------\r\n\r\n");
    report(st);
    put(o,GRAY,L"\r\n  ----------------------------------------------------------------------\r\n");
    put(o,WHITE,L"  Take a photo of this screen. No settings were changed by this app.\r\n");
    put(o,GRAY,L"  Remove the USB stick, then press Enter to exit.\r\n");
    put(o,GRAY,L"  Returns to firmware automatically after 3 minutes.\r\n");
    pauseScreen(st);
    return 0;
}
