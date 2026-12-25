#!/bin/sh
# Run from the repository root with the path to the v1.0 ZIP.
set -eu
zip=${1:?Supply the path to Carmel2-Readout-1.0.zip}
expected=631222dac31259112f6686e028c8a84180b66452d20fe6b9379532b4aafabd48
actual=$(sha256sum < "$zip")
if [ "${actual%% *}" != "$expected" ]; then
  echo 'Unexpected release ZIP hash.' >&2
  exit 1
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
unzip -q "$zip" -d "$work/release"
(cd "$work/release" && sha256sum -c SHA256SUMS.txt)
for file in source/check.c source/build.sh source/NOTES.txt source/LICENSE.txt START-HERE.txt; do
  cmp "$file" "$work/release/$file"
done
cp source/check.c source/build.sh "$work/"
(cd "$work" && sh build.sh)
cmp "$work/BOOTX64.EFI" "$work/release/EFI/BOOT/BOOTX64.EFI"
echo 'Verified the archive, source and byte-for-byte executable match.'
