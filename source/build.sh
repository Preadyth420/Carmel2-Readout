#!/bin/sh
# Build in the parent directory of source/, from any working directory.
set -eu
cd "$(dirname "$0")"
export LC_ALL=C
headers=${EFI_INCLUDE:-${TOOLS:-/usr}/include/efi}
test -f "$headers/efi.h" || { echo "Install gnu-efi headers or set EFI_INCLUDE" >&2; exit 1; }
flags="-DBACKUP_ONLY=1"
out=../EFI/BOOT
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-clang-19}" --target=x86_64-pc-windows-msvc -std=c11 -Oz $flags -Wall -Wextra -Werror \
    -ffreestanding -fshort-wchar -mno-red-zone -mno-stack-arg-probe -fno-builtin \
    -fno-stack-protector -fno-ident -isystem "$headers" -isystem "$headers/x86_64" \
    -isystem "$(gcc -print-file-name=include)" -c carmel.c -o "$tmp/carmel.obj"
"${LINK:-lld-link}" /out:"$tmp/BOOTX64.EFI" /entry:efi_main /subsystem:efi_application \
    /machine:x64 /nodefaultlib /fixed:no /timestamp:0 /opt:ref /opt:icf "$tmp/carmel.obj"
cp "$tmp/BOOTX64.EFI" "$out/BOOTX64.EFI"
sha256sum "$out/BOOTX64.EFI"
