// SPDX-License-Identifier: MIT
// Backup-only Setup policy.
// I/O callbacks are private to the translation unit. Success is exactly 1.
#ifndef C2_POLICY_H
#define C2_POLICY_H
#include "types.h"
enum { OP_BACKUP=1, OP_APPLY, OP_RESTORE };
enum { OK=0, INVALID, BAD_BACKUP, DRIFT, SAVE_FAIL, WRITE_FAIL, VERIFY_FAIL, READ_FAIL };
#include "snapshot.h"
// Reusable preflight. No writes. An original EFI snapshot is mandatory.
// An unexpected current setting or an unrecognised operation always stops.
static int prepare(int op,const U8 *shown,const U8 *id) {
    if(op!=OP_BACKUP) return INVALID;
    if(op!=OP_BACKUP && op!=OP_APPLY && op!=OP_RESTORE) return INVALID;
    if(shown[PRIORITY]!=(op==OP_RESTORE ? 0 : 1)) return INVALID;
    if(op==OP_BACKUP) return OK;
    U8 f[FILE_LEN];
    if(read_backup(f)!=1 || !valid_backup(f,id)) return BAD_BACKUP;
    if(op==OP_APPLY && !equal_bytes(f+PAYLOAD,shown,SETUP_LEN)) return DRIFT;
    return OK;
}
// USB file creation is the only supported commit.
static int commit(int op,const U8 *shown,const U8 *id) {
    int err=prepare(op,shown,id);
    if(err!=OK) return err;
    U8 current[SETUP_LEN];
    if(read_setup(current)!=1) return READ_FAIL;
    if(!equal_bytes(current,shown,SETUP_LEN)) return DRIFT;
    if(op==OP_BACKUP) {
        U8 original[FILE_LEN],check[FILE_LEN];
        pack(original,current,id);
        if(save_new(original)!=1 || read_backup(check)!=1 ||
           !equal_bytes(original,check,FILE_LEN) || !valid_backup(check,id))
            return SAVE_FAIL;
        return OK;
    }
    return INVALID;
}
#endif
