// Carmel2 Recovery 0.2 | separate backup and lab builds, x64 UEFI | SPDX-License-Identifier: MIT
// USB backup only. Firmware write implementations omitted. It is separate from Readout.
#include <efi.h>
#include "types.h"
#include "hardware.h"
#include "storage.h"
_Static_assert(sizeof(CHAR16)==2 && sizeof(UINTN)==8 && sizeof(EFI_GUID)==16,"x64 only");
_Static_assert(offsetof(EFI_RUNTIME_SERVICES,GetVariable)==72 &&
               offsetof(EFI_RUNTIME_SERVICES,GetNextVariableName)==80,"UEFI ABI");
_Static_assert(SETUP_ATTR==(EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS |
                            EFI_VARIABLE_RUNTIME_ACCESS),"ordinary NV settings only");

static EFI_SYSTEM_TABLE *st;
static EFI_GUID setup_guid={0xec87d643,0xeba4,0x4bb5,{0xa1,0xe5,0x3f,0x3e,0x36,0xb2,0x0d,0xa9}};
static CHAR16 setup_name[]=L"Setup";
static EFI_STATUS variable_status;
static UINT32 attrs;
static UINTN bytes;
static int attempted;

static int read_setup(U8 *dst) {
    attrs=0; bytes=SETUP_LEN;
    variable_status=st->RuntimeServices->GetVariable(setup_name,&setup_guid,&attrs,&bytes,dst);
    return variable_status==EFI_SUCCESS && bytes==SETUP_LEN && attrs==SETUP_ATTR;
}
#include "uefi_boot.h"
#include "archive.h"
#include "loader.h"

static U8 archive[FULL_MAX],tmpfile_bytes[FULL_MAX];
static BootSet preview,saved,checkset;
static U32 length;
static int same_disk(void) {
    U32 n=0;
    return length && read_disk(tmpfile_bytes,&n) && length==n && equal_bytes(archive,tmpfile_bytes,n);
}
static int read_backup(U8 *prefix) {
    if(!same_disk()) return 0;
    copy_bytes(prefix,tmpfile_bytes,FILE_LEN);
    return 1;
}
static int save_new(const U8 *prefix) {
    length=encode_full(archive,prefix+PAYLOAD,prefix+32,&preview);
    if(!length || !equal_bytes(archive,prefix,FILE_LEN)) return 0;
    // Firmware gets a separate buffer. Keep the reference bytes immutable.
    copy_bytes(tmpfile_bytes,archive,length);
    return save_disk(tmpfile_bytes,length);
}
#include "policy.h"

static EFI_EVENT timer;
static int display_failed;
static void say(UINTN color,CHAR16 *line) {
    EFI_SIMPLE_TEXT_OUT_PROTOCOL *out=st->ConOut;
    out->SetAttribute(out,color);
    if(out->OutputString(out,line)!=EFI_SUCCESS) display_failed=1;
}
static void number(UINTN value,unsigned digits) {
    CHAR16 text[19];
    text[0]='0'; text[1]='x'; text[digits+2]=0;
    while(digits) {text[digits+1]=L"0123456789ABCDEF"[value&15]; --digits; value>>=4;}
    say(EFI_WHITE,text);
}
static void title(void) {
    st->ConOut->SetAttribute(st->ConOut,EFI_WHITE);
    if(st->ConOut->ClearScreen(st->ConOut)!=EFI_SUCCESS) display_failed=1;
    say(EFI_LIGHTCYAN,L"\r\n  CARMEL2    /    Setup and boot entries           BACKUP ONLY  0.2\r\n");
    say(EFI_LIGHTGRAY,L"  -------------------------------------------------------------------\r\n\r\n");
}
static void stop(CHAR16 *reason) {
    say(EFI_LIGHTRED,L"  STOP   "); say(EFI_WHITE,reason);
    say(EFI_LIGHTGRAY,L"\r\n\r\n  ");
    say(EFI_YELLOW,attempted ? L"Firmware write attempted. Treat saved state as UNKNOWN.\r\n"
                              : L"No firmware write attempted.\r\n");
}
static void status_line(void) {
    say(EFI_LIGHTGRAY,L"  UEFI status   ");number(variable_status,16);
    say(EFI_LIGHTGRAY,L"   Size  ");number(bytes,4);
    say(EFI_LIGHTGRAY,L"   Flags  ");number(attrs,8);
    say(EFI_WHITE,L"\r\n");
}
static void failure(int err) {
    switch(err) {
    case INVALID:
        stop(L"Backup and Apply need 01. Restore needs 00."); break;
    case BAD_BACKUP:
        stop(L"Missing, invalid or different-PC C2FULL.BAK."); break;
    case DRIFT:
        stop(L"Settings differ from the expected snapshot."); break;
    case SAVE_FAIL:
        stop(L"USB save or verification failed. Do not use this copy."); break;
    case WRITE_FAIL:
        stop(L"Firmware did not confirm the write."); break;
    case VERIFY_FAIL:
        stop(L"Readback failed or returned different data."); break;
    default:
        stop(L"Cannot confirm the expected Setup record.");
    }
    if(err==WRITE_FAIL || err==VERIFY_FAIL || err==READ_FAIL) status_line();
    if(err==SAVE_FAIL || err==BAD_BACKUP) {
        say(EFI_LIGHTGRAY,L"  Last USB status  "); number(last_io,16); say(EFI_WHITE,L"\r\n");
    }
    if(attempted) say(EFI_WHITE,L"  Do not retry. Keep GPU out and verify with the read-only tool.\r\n");
}
static int drain(void) {
    EFI_INPUT_KEY k;
    for(int i=0;i<64;i++) {
        EFI_STATUS rc=st->ConIn->ReadKeyStroke(st->ConIn,&k);
        if(rc==EFI_NOT_READY) return 1;
        if(rc!=EFI_SUCCESS) return 0;
    }
    return 0;
}
// A single timer limits the entire interaction. Escape, timeout and input
// errors cancel. No command line arguments, countdown writes or saved choices.
static CHAR16 key(void) {
    EFI_INPUT_KEY k;
    EFI_EVENT events[2]={timer,st->ConIn->WaitForKey};
    UINTN which=0;
    if(display_failed || st->BootServices->WaitForEvent(2,events,&which)!=EFI_SUCCESS ||
       which!=1 || st->ConIn->ReadKeyStroke(st->ConIn,&k)!=EFI_SUCCESS || k.ScanCode) return 0;
    CHAR16 c=k.UnicodeChar;
    return c>='a' && c<='z' ? (CHAR16)(c-'a'+'A') : c;
}
static int confirm(CHAR16 *word) {
    if(!drain()) return 0;
    CHAR16 prompt[18]=L"\r\n  Type ";
    unsigned n=9;
    for(unsigned i=0;word[i] && n<17;++i) prompt[n++]=word[i];
    prompt[n]=0;
    say(EFI_WHITE,prompt);
    say(EFI_WHITE,L" then Enter. Any other input cancels.\r\n  > ");
    for(unsigned i=0;word[i];++i) {
        CHAR16 c=key();
        if(c!=word[i]) return 0;
        CHAR16 echo[2]={c,0};
        say(EFI_LIGHTCYAN,echo);
    }
    return key()=='\r';
}
static void decimal(U32 n) {
    CHAR16 text[11];
    U32 i=10;
    text[i]=0;
    do { text[--i]=(CHAR16)('0'+n%10); n/=10; } while(n);
    say(EFI_WHITE,text+i);
}
static void cancelled(void) {
    title();say(EFI_WHITE,L"  Cancelled. No action taken.\r\n");
}
static void summary(const BootSet *s) {
    say(EFI_LIGHTGRAY,L"  Boot entries   ");decimal(s->count);
    say(EFI_LIGHTGRAY,L"     Ordered   ");decimal(s->order_len/2);
    say(EFI_LIGHTGRAY,L"     Unlisted   ");decimal(s->count-s->order_len/2);
    say(EFI_LIGHTGRAY,L"\r\n  Active Windows path in BootOrder   ");
    const Item *win=windows_entry(s);
    if(win) {
        CHAR16 name[9]=L"Boot";
        for(unsigned j=0;j<4;j++) name[j+4]=win->key[j];
        say(EFI_LIGHTCYAN,name);
    } else say(EFI_YELLOW,L"not detected");
    say(EFI_LIGHTGRAY,L"\r\n");
}
static void fingerprint(CHAR16 *code) {
    for(U32 i=0;i<24;i++) {
        U8 b=archive[length-32+i/2];
        code[i]=L"0123456789ABCDEF"[(i&1)?b&15:b>>4];
    }
    code[24]=0;
}
static int unchanged(const U8 *id,const U8 *shown) {
    U8 next[16],now[SETUP_LEN];
    return !display_failed && identify(st,next) && equal_bytes(id,next,16) &&
           read_setup(now) && equal_bytes(shown,now,SETUP_LEN);
}
static void session(EFI_HANDLE image) {
    U8 id[16],shown[SETUP_LEN];
    if(!identify(st,id)) {stop(L"HP model, board, BIOS or system UUID did not match.");return;}
    if(!read_setup(shown)) {failure(READ_FAIL);return;}
    if(shown[PRIORITY]>1) {stop(L"Unknown priority value.");return;}
    if(!open_usb(image,st->BootServices)) {stop(L"Cannot verify a USB boot volume.");return;}
    if(!drain()) {stop(L"Keyboard input unavailable.");return;}
    say(EFI_WHITE,L"  HP p7-1170t    /    2AC2 rev 2.00    /    AMI 7.16\r\n");
    say(EFI_LIGHTGRAY,L"  Setup  311 bytes   /   offset 0x4D   /   flags 0x07\r\n\r\n  Current    ");
    say(EFI_LIGHTCYAN,shown[PRIORITY] ? L"EFI Compatible ROM (0x01)\r\n" : L"Legacy ROM (0x00)\r\n");
    say(EFI_LIGHTGREEN,L"\r\n  USB backup and comparison only. No firmware write functions.\r\n");
    say(EFI_WHITE,L"  Use onboard video. Keep the GTX out. Use a trusted private USB.\r\n\r\n"
                  L"  [B]  Back up Setup, Boot#### and BootOrder to this USB\r\n"
                  L"  [V]  Compare the saved backup with the current firmware\r\n");
    say(EFI_LIGHTGRAY,L"\r\n  One action per launch. Esc or timeout cancels.\r\n  Menu ready   ");
    CHAR16 choice=key();
    title();
    int op=choice=='B'?OP_BACKUP:0;
    if(!op && choice!='V') {cancelled();return;}
    if(op!=OP_BACKUP && (!read_disk(archive,&length) ||
                          !decode_full(&saved,archive,length,id))) {failure(BAD_BACKUP);return;}
    if(op!=OP_RESTORE && !read_bootset(&preview)) {
        stop(L"Cannot capture standard boot entries. Unsupported data or read error.");return;
    }
    if(choice=='V' || op==OP_APPLY) {
        if(!boot_equal(&saved,&preview)) {stop(L"Boot entries or order differ from the backup.");return;}
        if(!equal_bytes(archive+PAYLOAD,shown,SETUP_LEN)) {failure(DRIFT);return;}
        if(choice=='V') {
            if(!unchanged(id,shown) || !same_disk() || !read_bootset(&checkset) ||
               !boot_equal(&preview,&checkset)) {failure(DRIFT);return;}
            say(EFI_LIGHTGREEN,L"  Backup matches   /   Setup, boot entries and boot order\r\n\r\n");
            summary(&saved);
            say(EFI_WHITE,L"  No changes made. Keep your recovery code separate.\r\n");
            return;
        }
    }
    int err=prepare(op,shown,id);
    if(err) {failure(err);return;}
    if(op==OP_BACKUP) {
        if(!boot_valid(&preview,1)) {stop(L"Missing, incomplete or unsupported BootOrder.");return;}
        if(!absent()) {stop(L"C2FULL.BAK exists or USB is unreadable. No overwrite.");return;}
        say(EFI_LIGHTCYAN,L"  BACKUP    /    USB only\r\n\r\n");
        summary(&preview);
        say(EFI_WHITE,L"  Save Setup, system UUID, boot entries and order in C2FULL.BAK.\r\n"
                      L"  Have a pen ready. Write down the private code on the next screen.\r\n"
                      L"  Keep the code separate from the USB. No firmware change.\r\n");
    }
    if(!confirm(op==OP_BACKUP?L"BACKUP":op==OP_APPLY?L"LEGACY":L"RESTORE")) {
        cancelled();return;
    }
    say(EFI_YELLOW,L"\r\n\r\n  Checking and saving. Leave power and USB connected.\r\n");
    if(!unchanged(id,shown) || (op!=OP_RESTORE && (!read_bootset(&checkset) ||
       !boot_equal(&preview,&checkset)))) {failure(DRIFT);return;}
    err=commit(op,shown,id);
    title();
    if(err) {failure(err);return;}
    if(op==OP_BACKUP) {
        if(!decode_full(&saved,tmpfile_bytes,length,id) || !boot_equal(&saved,&preview)) {
            failure(SAVE_FAIL);return;
        }
        CHAR16 code[25]; fingerprint(code);
        say(EFI_LIGHTGREEN,L"  Backup verified   /   C2FULL.BAK\r\n\r\n");
        summary(&preview);
        say(EFI_WHITE,L"  File closed and read back. No firmware settings changed.\r\n\r\n");
        say(EFI_YELLOW,L"  Recovery code   ");say(EFI_WHITE,code);
        say(EFI_YELLOW,L"\r\n\r\n  Write this down NOW. Keep it separate. Do not share this screen.\r\n");
        say(EFI_WHITE,L"  Keep a second private copy. Boot again and choose V to compare.\r\n");
    }
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *system) {
    if(!system || system->Hdr.Signature!=EFI_SYSTEM_TABLE_SIGNATURE ||
       !system->ConOut || !system->ConIn || !system->ConIn->WaitForKey ||
       !system->RuntimeServices || !system->BootServices ||
       system->BootServices->Hdr.Signature!=EFI_BOOT_SERVICES_SIGNATURE ||
       system->RuntimeServices->Hdr.Signature!=EFI_RUNTIME_SERVICES_SIGNATURE ||
       !system->RuntimeServices->GetVariable) return EFI_UNSUPPORTED;
    st=system;
    EFI_BOOT_SERVICES *bs=st->BootServices;
    title();
    if(bs->CreateEvent(EVT_TIMER,TPL_CALLBACK,0,0,&timer)!=EFI_SUCCESS) return EFI_DEVICE_ERROR;
    if(bs->SetTimer(timer,TimerRelative,1800000000ULL)==EFI_SUCCESS) session(image);
    else stop(L"Timer unavailable.");
    if(root) root->Close(root);
    if(bs->SetTimer(timer,TimerRelative,1800000000ULL)==EFI_SUCCESS && drain()) {
        say(EFI_LIGHTGRAY,L"\r\n  Remove the USB, then press Enter to exit.\r\n"
                          L"  Returns to firmware in 3 minutes.\r\n");
        while(1) {CHAR16 c=key(); if(!c || c=='\r') break;}
    }
    bs->CloseEvent(timer);
    st->ConOut->SetAttribute(st->ConOut,EFI_LIGHTGRAY);
    return EFI_SUCCESS;
}
