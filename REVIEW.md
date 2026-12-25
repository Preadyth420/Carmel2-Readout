# Carmel2 0.2 technical review

## Checks and limits

The app requires x64 UEFI, a USB messaging node in its loaded device path, valid SMBIOS 2.x entry point checksums, a nonzero and non-FF system UUID, and an exact firmware and model match. The tested profile is Hewlett-Packard p7-1170t, PEGATRON CORPORATION 2AC2 2.00, AMI 7.16. These checks limit accidental use on another machine. Firmware-supplied memory and services must be trustworthy. The program is unsigned.

The Setup variable uses GUID EC87D643-EBA4-4BB5-A1E5-3F3E36B20DA9, attributes 7 and size 311. Its PCI ROM Priority mapping is specific to this firmware. The app accepts current priority 00 or 01, and only archives original 01. A backup requires a nonempty, complete BootOrder. A readable settings record is mandatory even during boot recovery.

The app enumerates EFI global variables, selects Boot plus four hexadecimal digits, reads BootOrder separately, and restricts all supported variables to ordinary nonvolatile, boot-service and runtime attributes (7). It bounds enumeration at 4,096 calls with a 2,048 UTF-16 code unit name buffer. Unsupported data cause a stop. At most 64 boot entries, 8,192 bytes per entry, 65,536 bytes of load options in total, 64 ordered IDs and 66,592 bytes per backup are accepted. The archive contains the original option bytes, including attributes inside EFI_LOAD_OPTION, description, device path and optional data. Structural checks cover lengths, termination, node framing and duplicate IDs. They cannot authenticate a path's destination or certify executable content.

The Windows hint detects the first active ordered option with an exact case-insensitive ASCII file path node for `\EFI\Microsoft\Boot\bootmgfw.efi`. Alternate layouts may not match. Only firmware variables are read for this hint. The app does not open the target volume or test a Windows loader. Firmware may add, remove or renumber device entries when peripherals change. BootNext, BootCurrent, Driver####, Secure Boot variables, HP BootSource and other vendor-specific variables are outside the backup scope.

## C2FULL.BAK on the boot USB

Integers use little endian. The v0.1 prefix alone is rejected. Never use a backup from another machine. The file is unencrypted. The code is a 96-bit fingerprint from the first 12 bytes of the SHA-256 digest, printed as 24 hexadecimal characters at creation. Retain an independent record. A digest alone does not establish who created the file. Treat anyone who can modify the application, firmware or your original reference as trusted.

| Offset, decimal | Content |
| --- | --- |
| 0 | C2BAK001, 32-bit size 311, 32-bit attributes 7 |
| 16 | Setup GUID as 16 bytes in EFI memory order |
| 32 | Raw SMBIOS system UUID, 16 bytes |
| 48 | 311 original Setup bytes, priority at file offset 125 |
| 359 | Five zero bytes |
| 364 | CRC-32 of bytes 0 through 363 |
| 368 | C2BOOT01, 32-bit count, 32-bit BootOrder byte length |
| 384 | BootOrder in original order as 16-bit numbers |
| Following order | Records sorted by numeric ID, four original ASCII hex characters, 32-bit length and raw load option per record |
| Last 32 bytes | SHA-256 of all preceding bytes |

## Inspect and reproduce

Check SHA256SUMS.txt before building. The manifest checks integrity against the supplied file list. Verify the executable hash independently with a trusted copy. Source is MIT licensed. The digest routine is adapted from public domain code, with provenance in sha256.h.

Settings and USB checks are in source/hardware.h, storage.h, policy.h and snapshot.h. The app and its confirmations are in carmel.c. Boot enumeration, validation, Windows path recognition and serialization are in uefi_boot.h, boot.h, loader.h and archive.h. There is no network support or Windows installer.

Linux prerequisites include GNU EFI and GCC headers, Clang 19 and lld-link. Set EFI_INCLUDE, CC and LINK as needed. VM testing needs Python 3.10+, Pillow, virt-fw-vars, mtools, qemu-system-x86_64 and standard OVMF_CODE_4M.fd and OVMF_VARS_4M.fd in /usr/share/OVMF or OVMF_DIR. Use a new output directory for each test. The harness uses temporary regular files, synthetic identifiers, TCG and a local QMP pipe. It expects OVMF serial boot messages. No host EFI variables or physical disks are used. All recovery codes displayed in the test logs and screenshots come from synthetic data. Never share a real backup screen.

Reference specifications are [UEFI Boot Manager](https://uefi.org/specs/UEFI/2.10/03_Boot_Manager.html) and [UEFI variable services](https://uefi.org/specs/UEFI/2.10/08_Services_Runtime_Services.html#variable-services). Tests used Debian Clang and LLD 19.1.7, QEMU 10.0.13 and OVMF. Toolchain differences can affect reproducibility.

## Backup-only build and tests

This source tree omits the firmware write implementations. The build produces only the backup-only executable. The Python VM test code manipulates a temporary, simulated firmware image. It never runs on the target PC as part of the EFI application.

```sh
sha256sum --check SHA256SUMS.txt
sh source/build.sh
sh tests/archive_test.sh
sh tests/loader_test.sh
python3 -B tests/digest_test.py
python3 -B tests/boot_vm.py --out backup-run --backup EFI/BOOT/BOOTX64.EFI
```

The evidence directory contains seven VM boots with the exact bundled application. The checks include a five-entry backup, one option outside BootOrder, a second-boot comparison, overwrite refusal, a disabled recovery key, a corrupted file and simulated loss of options. A refusal is a passing outcome where the test expects one. These checks exercise the program under OVMF. They do not establish what a physical reset on this HP would do.
