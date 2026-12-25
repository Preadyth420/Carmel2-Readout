// SPDX-License-Identifier: MIT
// Only handles the file system on THIS USB image's device. No disk enumeration.
#ifndef C2_STORAGE_H
#define C2_STORAGE_H
#include "types.h"
static EFI_FILE_PROTOCOL *root;
static CHAR16 path[]=L"\\C2FULL.BAK";
static EFI_GUID info_guid=EFI_FILE_INFO_ID;
static EFI_STATUS last_io;

static int open_usb(EFI_HANDLE image, EFI_BOOT_SERVICES *bs) {
    EFI_GUID img_guid=EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_GUID dev_guid=EFI_DEVICE_PATH_PROTOCOL_GUID;
    EFI_GUID fs_guid=EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    VOID *raw=0;
    if(bs->HandleProtocol(image,&img_guid,&raw)!=EFI_SUCCESS || !raw) return 0;
    EFI_HANDLE dev=((EFI_LOADED_IMAGE_PROTOCOL*)raw)->DeviceHandle;
    if(!dev || bs->HandleProtocol(dev,&dev_guid,&raw)!=EFI_SUCCESS ||
       !usb_path(raw)) return 0;
    if(bs->HandleProtocol(dev,&fs_guid,&raw)!=EFI_SUCCESS || !raw) return 0;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs=raw;
    return fs->OpenVolume(fs,&root)==EFI_SUCCESS && root;
}
static int regular_size(EFI_FILE_PROTOCOL *f,U32 *size) {
    union { EFI_FILE_INFO info; U8 bytes[640]; } data;
    UINTN n=sizeof(data);
    last_io=f->GetInfo(f,&info_guid,&n,&data);
    if(!(last_io==EFI_SUCCESS && n>=sizeof(EFI_FILE_INFO) && n<=sizeof(data)
        && data.info.Size==n && !(data.info.Attribute&EFI_FILE_DIRECTORY)
        && data.info.FileSize<=FULL_MAX)) return 0;
    *size=(U32)data.info.FileSize;
    return 1;
}
static int absent(void) {
    EFI_FILE_PROTOCOL *f=0;
    last_io=root->Open(root,&f,path,EFI_FILE_MODE_READ,0);
    if(last_io==EFI_SUCCESS && f) f->Close(f);
    return last_io==EFI_NOT_FOUND;
}
static int save_disk(const U8 *bytes,U32 size) {
    if(!size || size>FULL_MAX || !absent()) return 0;
    EFI_FILE_PROTOCOL *f=0;
    last_io=root->Open(root,&f,path,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE|
                       EFI_FILE_MODE_CREATE,0);
    if(last_io!=EFI_SUCCESS || !f) return 0;
    // UEFI has no CREATE_NEW flag. Also check the opened file is empty.
    U32 initial;
    UINTN n=size;
    int ok=regular_size(f,&initial) && !initial;
    if(ok) {
        last_io=f->Write(f,&n,(VOID*)bytes);
        ok=(last_io==EFI_SUCCESS && n==size);
    }
    if(ok) {
        last_io=f->Flush(f);
        ok=last_io==EFI_SUCCESS;
    }
    EFI_STATUS closed=f->Close(f);
    if(ok) last_io=closed;
    return ok && closed==EFI_SUCCESS;
}
static int read_disk(U8 *bytes,U32 *size) {
    EFI_FILE_PROTOCOL *f=0;
    last_io=root->Open(root,&f,path,EFI_FILE_MODE_READ,0);
    if(last_io!=EFI_SUCCESS || !f) return 0;
    int ok=regular_size(f,size) && *size;
    if(ok) {
        UINTN n=*size;
        last_io=f->Read(f,&n,bytes);
        ok=last_io==EFI_SUCCESS && n==*size;
    }
    EFI_STATUS closed=f->Close(f);
    if(ok) last_io=closed;
    return ok && closed==EFI_SUCCESS;
}
#endif
