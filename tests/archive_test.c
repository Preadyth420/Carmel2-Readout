// SPDX-License-Identifier: MIT
// Host-only format tests. Every identifier and option below is synthetic.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define BACKUP_ONLY 1
#include "../source/archive.h"

static const char *scenario;
static unsigned groups;
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"FAIL %s, line %d: %s\n",scenario,__LINE__,#expr); \
    exit(1); \
} } while (0)
static void test(const char *name) { scenario=name; ++groups; }

static BootSet boot,decoded;
static U8 settings[SETUP_LEN],id[16],original[FULL_MAX+1],work[FULL_MAX+1];
static U32 length;
static const U8 option[]={1,0,0,0,14,0,'A',0,0,0,4,4,10,0,92,0,'X',0,0,0,127,255,4,0,66};
enum { FIRST=388, SECOND=FIRST+8+sizeof option, THIRD=SECOND+8+sizeof option };

static void round_trip(void) {
    length=encode_full(original,settings,id,&boot);
    CHECK(length==384+boot.order_len+8*boot.count+boot.used+32);
    CHECK(valid_backup(original,id));
    CHECK(!memcmp(original+PAYLOAD,settings,SETUP_LEN));
    CHECK(!memcmp(original+368,"C2BOOT01",8));
    CHECK(load32(original+376)==boot.count && load32(original+380)==boot.order_len);
    CHECK(!memcmp(original+384,boot.order,boot.order_len));
    memset(&decoded,0xaa,sizeof decoded);
    CHECK(decode_full(&decoded,original,length,id));
    CHECK(boot_equal(&boot,&decoded));
    CHECK(encode_full(work,original+PAYLOAD,id,&decoded)==length);
    CHECK(!memcmp(work,original,length));
}

static void fixture(void) {
    test("round trip including an unlisted option and opaque optional data");
    for (unsigned j=0;j<sizeof settings;j++) settings[j]=(U8)(37*j);
    settings[PRIORITY]=1;
    for (unsigned j=0;j<sizeof id;j++) id[j]=(U8)(j+1);
    const char *keys[]={"002A","0001","010F"};
    for (unsigned j=0;j<3;j++) {
        U8 data[sizeof option];
        memcpy(data,option,sizeof data);
        data[sizeof data-1]=(U8)(0xf0+j);
        CHECK(boot_add(&boot,(const U8 *)keys[j],data,sizeof data));
    }
    boot.order_len=4;
    boot.order[0]=42;
    boot.order[2]=1;
    round_trip();
    CHECK(decoded.count==3 && decoded.order_len==4 && lookup(&decoded,0x10f));
    CHECK(!memcmp(original+FIRST,"0001",4) && !memcmp(original+SECOND,"002A",4));
    CHECK(!memcmp(original+THIRD,"010F",4));
    CHECK(original[FIRST+8+sizeof option-1]==0xf1);
}

static void reject_rehashed(U32 n) {
    sha256(work,n-32,work+n-32);
    CHECK(!decode_full(&decoded,work,n,id));
}
static void bad_number(U32 offset,U32 value) {
    memcpy(work,original,length);
    store32(work+offset,value);
    reject_rehashed(length);
}

static void bad_formats(void) {
    test("a different machine cannot load this archive");
    U8 other[16];
    for (unsigned j=0;j<sizeof id;j++) {
        memcpy(other,id,sizeof other);
        other[j]^=1;
        CHECK(!decode_full(&decoded,original,length,other));
    }

    test("every truncation and trailing data fail, even with a fresh outer hash");
    for (U32 j=0;j<length;j++) {
        CHECK(!decode_full(&decoded,original,j,id));
        if (j>=416) {
            memcpy(work,original,j);
            reject_rehashed(j);
        }
    }
    memcpy(work,original,length);
    reject_rehashed(length+1);
    CHECK(!decode_full(&decoded,original,FULL_MAX+1,id));

    test("every one-bit error in the entire archive is detected");
    memcpy(work,original,length);
    for (U32 j=0;j<length;j++) for (unsigned bit=1;bit<=128;bit*=2) {
        work[j]^=bit;
        CHECK(!decode_full(&decoded,work,length,id));
        work[j]^=bit;
    }
    test("the inner CRC is checked independently");
    work[PAYLOAD]^=1;
    reject_rehashed(length);

    test("wrong header, UUID, reserved bytes or priority even with both checksums updated");
    const U32 fields[]={0,8,12,16,32,47,PAYLOAD+PRIORITY,359,363,368,375};
    for (unsigned j=0;j<sizeof fields/sizeof fields[0];j++) {
        memcpy(work,original,length);
        work[fields[j]]^=1;
        store32(work+364,crc32(work,364));
        reject_rehashed(length);
    }
    test("invalid counts, order sizes and option lengths with correct outer hash");
    const U32 invalid[]={0,1,5,BOOT_MAX+1,2*BOOT_MAX+2,ITEM_MAX+1,~0u};
    for (unsigned j=0;j<sizeof invalid/sizeof invalid[0];j++) {
        bad_number(376,invalid[j]);
        bad_number(380,invalid[j]);
        bad_number(FIRST+4,invalid[j]);
        bad_number(THIRD+4,invalid[j]);
    }
    test("dangling and repeated order references");
    bad_number(384,0x000100ff);
    bad_number(384,0x002a002a);

    test("malformed, duplicate, case-aliased and unsorted keys");
    const char *keys[]={"xyz!","002A","002a","0000"};
    for (unsigned j=0;j<4;j++) {
        memcpy(work,original,length);
        memcpy(work+THIRD,keys[j],4);
        reject_rehashed(length);
    }
    test("malformed device path at the end of the archive");
    memcpy(work,original,length);
    work[THIRD+8+21]=1;
    reject_rehashed(length);

    test("encoding rejects changed setup and malformed boot state");
    settings[PRIORITY]=0;
    CHECK(!encode_full(work,settings,id,&boot));
    settings[PRIORITY]=255;
    CHECK(!encode_full(work,settings,id,&boot));
    settings[PRIORITY]=1;
    boot.order_len=0;
    CHECK(!encode_full(work,settings,id,&boot));
    boot.order_len=4;
    boot.items[0].offset=~0u;
    CHECK(!encode_full(work,settings,id,&boot));
}

static void boundary(void) {
    test("maximum number of records, order and total payload");
    U8 data[BOOT_BYTES/BOOT_MAX]={0};
    memcpy(data,option,sizeof option);
    boot_clear(&boot);
    for (unsigned j=0;j<BOOT_MAX;j++) {
        char key[5];
        CHECK(snprintf(key,sizeof key,"%04X",j)==4);
        data[sizeof data-1]=(U8)j;
        CHECK(boot_add(&boot,(const U8 *)key,data,sizeof data));
        boot.order[boot.order_len++]=(U8)(BOOT_MAX-1-j);
        boot.order[boot.order_len++]=0;
    }
    original[FULL_MAX]=0x5a;
    round_trip();
    CHECK(length==FULL_MAX && original[FULL_MAX]==0x5a);
}

int main(void) {
    fixture();
    bad_formats();
    boundary();
    printf("PASS %u archive test groups (synthetic host data)\n",groups);
    return 0;
}
