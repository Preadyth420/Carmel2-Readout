# Carmel2 Backup Only 0.2

For the HP Pavilion p7-1170t with PEGATRON 2AC2 rev 2.00, AMI 7.16. Experimental x64 UEFI application. Tested in virtual machines only. This edition can create a file on its own USB and compare that file against the current machine. It has no firmware write function.

**Use the working onboard graphics configuration. Keep the GTX 1650 out. Leave CMOS and all BIOS settings alone.** If Windows is already working, this is an optional precaution. It does not fix the graphics issue.

## Make the backup

1. Keep a separate backup of personal files. If Windows drive encryption is on, make sure you can access the [BitLocker recovery key](https://support.microsoft.com/en-us/windows/security/encryption/find-your-bitlocker-recovery-key) from another device. Keep that key private.
2. Use a trusted, empty FAT32 USB drive. Extract the ZIP on the PC. Copy just the **EFI** folder to the root of that USB. For a drive called K, the file must be `K:\EFI\BOOT\BOOTX64.EFI`. Preserve your previous USB, files and backups. Stop if Windows asks to format anything or replace a file you need.
3. Use the same one-time UEFI USB boot selection that worked for the readout. Keep the normal boot order and firmware protections unchanged. If the USB is unavailable or blocked, stop.
4. Check that the heading reads **BACKUP ONLY 0.2** and the only choices are **B** and **V**. The original value should be **EFI Compatible ROM (0x01)**. Have paper ready. Press **B**, type **BACKUP**, then press Enter. Leave the USB connected and the machine powered until you see the result.
5. At **Backup verified**, write down the **24-character recovery code** exactly. This screen times out in three minutes. Keep the note separate from the USB. Do not send anyone the code, this screen or the file. The file is unencrypted and contains machine identifiers, firmware settings and boot paths.
6. When prompted, remove the USB and press Enter. Make a second private copy of **C2FULL.BAK** somewhere other than the original stick. The app refuses to overwrite an existing backup. Version 0.1's CARMEL2.BAK lacks boot entries. Renaming it will not work.
7. Boot the same USB in the same port again and press **V**. Look for **Backup matches**. Report just that line, the entry counts and the **Active Windows path in BootOrder** line. The standard Windows path is a clue about the boot entry. It cannot establish that the file or Windows works. If the path says **not detected** or any check says **STOP**, leave settings alone and report the text.

You can press Esc before confirming an action. The application takes one action per launch. On return, the firmware decides where to boot. Like any USB boot, the firmware itself can update its device list.

## Scope

The backup contains the original 311-byte Setup record, supported Boot#### options including unlisted entries, and BootOrder. It does not back up Windows files, personal files, the boot partition, encryption keys or an HP recovery image. Treat the raw Setup bytes as sensitive. This build cannot restore firmware. A separate experimental recovery build has only been tested in a VM.

See [REVIEW.md](REVIEW.md) for limits, verification, build instructions and test evidence. No flashing program, installer or Windows driver is required.
