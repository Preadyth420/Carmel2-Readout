# Carmel2 Readout

A read-only x64 UEFI diagnostic for the **HP Pavilion p7-1170t**, Pegatron **2AC2**, AMI BIOS **7.16**. It shows the stored PCI ROM Priority on a computer that can still boot with onboard graphics. The result can help investigate a graphics card that hangs at the HP logo.

**[Download the v1.0 release](https://github.com/Preadyth420/Carmel2-Readout/releases/tag/v1.0)** · [USB instructions](START-HERE.txt) · [Read the C source](source/check.c) · [Build and test notes](source/NOTES.txt)

The app is independent and unsigned. It passed nine simulated boot tests in QEMU with OVMF. It has not been tested on a physical Carmel2 board. Only boot software you trust. Leave security protections enabled if the computer refuses to run it.

## Run from a spare USB stick

1. Leave the problem graphics card out and use the motherboard video output. If device encryption is active, have your recovery key available. Keep it private.
2. Download **Carmel2-Readout-1.0.zip** from the release assets. GitHub's automatic source archives contain source only. Verify the ZIP below and extract it.
3. Copy the extracted **EFI** folder to the top level of an empty FAT32 USB stick. For drive E, check that the file is at `E:\EFI\BOOT\BOOTX64.EFI`. Avoid overwriting existing boot files.
4. Restart. Tap **Esc**, press **F9**, and select the UEFI entry for the stick. Stop if it only appears under Legacy Boot Sources or a security warning appears.
5. Photograph the result, remove the stick and press **Enter** to exit. The app also returns to firmware after about three minutes.

## Read the screen

| Result | Meaning |
| --- | --- |
| EFI Compatible ROM (0x01) | Firmware prefers the EFI option ROM when both formats are available. |
| Legacy ROM (0x00) | Firmware prefers the legacy option ROM when both formats are available. |
| STOP | A required check failed. No value was interpreted. |
| Unknown value | The byte did not match either documented preference. |

This preference is separate from Windows boot mode. It cannot establish the cause of a startup hang, whether a specific GPU will work, or whether the setting can be changed.

## Verify the download

In Windows PowerShell, from the download folder, run

```powershell
Get-FileHash .\Carmel2-Readout-1.0.zip -Algorithm SHA256
```

Expected SHA-256 values for v1.0

```text
631222dac31259112f6686e028c8a84180b66452d20fe6b9379532b4aafabd48  Carmel2-Readout-1.0.zip
04887a2018a5ecaacd6119303689c329ea929ee79c416e6c4dea91d9f471d520  EFI/BOOT/BOOTX64.EFI
```

A matching hash checks file integrity. For an independent check, review the source and reproduce the executable from the tagged commit.

## Rebuild and compare

Use Linux x86-64 with Debian Clang 19.1.7 and LLD 19. Place the downloaded release ZIP beside the repository directory. From the repository root run

```sh
git checkout v1.0
sh verify.sh ../Carmel2-Readout-1.0.zip
```

The [verification script](verify.sh) checks the archive, compares its source to the checkout, rebuilds in a temporary directory, and compares the two executables byte for byte. It never runs the EFI binary. The [build script](source/build.sh) uses no external SDK or runtime library.

## What the app reads

The program checks SMBIOS 2.x board and firmware strings, then calls UEFI GetVariable for one specific Setup variable. It requires the expected 311-byte layout before interpreting byte 77. It displays no serial numbers or raw configuration dump. It has no disk or network code, installs no drivers and has no firmware write function. Firmware itself may perform routine boot bookkeeping.

See [technical notes](source/NOTES.txt) for the HP reference firmware, the exact variable and the VM test matrix. No HP firmware or flashing tools are included.

[MIT license](LICENSE)
