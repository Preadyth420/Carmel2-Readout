#!/bin/sh
# Run from the source directory. Writes a new file in that directory.
set -eu
export LC_ALL=C
"${CC:-clang-19}" --target=x86_64-pc-windows-msvc -std=c11 -Oz -Wall -Wextra -Werror \
 -ffreestanding -fshort-wchar -mno-red-zone -mno-stack-arg-probe -fno-builtin \
 -fno-stack-protector -fno-ident -c check.c -o check.obj
"${LINK:-lld-link}" /out:BOOTX64.EFI /entry:efi_main /subsystem:efi_application \
 /machine:x64 /nodefaultlib /fixed:no /timestamp:0 /opt:ref /opt:icf check.obj
