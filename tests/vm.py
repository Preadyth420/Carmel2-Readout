#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Cold-boot tests of the candidate binary in QEMU/OVMF. All media are fresh files.

Helpers for boot_vm.py and disk_vm.py.
Needs qemu-system-x86_64, OVMF_CODE_4M.fd and OVMF_VARS_4M.fd in
$OVMF_DIR (default /usr/share/OVMF), mtools, virt-fw-vars, Pillow.
No KVM, physical drives, network, privileged devices or host EFI variables.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess as sp
import time
from uuid import UUID as Uuid
import zlib

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PREFIX = Path(os.environ.get("TOOLS", "/usr"))
OVMF = Path(os.environ.get("OVMF_DIR", PREFIX / "share/OVMF")).resolve()
CODE = OVMF / "OVMF_CODE_4M.fd"
VARS = OVMF / "OVMF_VARS_4M.fd"
GUID = "ec87d643-eba4-4bb5-a1e5-3f3e36b20da9"
UUID = "11223344-5566-7788-99aa-bbccddeeff00"
SIZE, OFFSET = 311, 0x4D
BINARY = "::/EFI/BOOT/BOOTX64.EFI"


def check(condition, detail):
    if not condition:
        raise ValueError(detail)


def digest(data):
    return hashlib.sha256(data).hexdigest() if data is not None else None


def changed(data, byte, at=OFFSET):
    return data[:at] + bytes([byte]) + data[at + 1:]


# All octets occur in this deterministic, deliberately fake Setup payload.
ORIGINAL = changed(bytes((47 * i + 83) % 256 for i in range(SIZE)), 1)
LEGACY = changed(ORIGINAL, 0)
DRIFT = changed(ORIGINAL, 0xAB, 15)


def run(*args, cwd=None, stdin=None):
    return sp.run(args, cwd=cwd, check=True, stdout=sp.PIPE,
                  stderr=sp.PIPE, input=stdin, timeout=60).stdout


def init_files(tmp, efi, *, data=ORIGINAL, guid=GUID, attr=7, **_):
    disk = tmp / "usb.img"
    with disk.open("xb") as image:
        image.truncate(128 * 1024**2)
    run("mformat", "-i", disk, "-F", "-v", "LABTEST", "::")
    run("mmd", "-i", disk, "::/EFI", "::/EFI/BOOT")
    run("mcopy", "-i", disk, "-", BINARY, stdin=efi)
    variables = ([] if data is None else
                 [dict(name="Setup", guid=guid, attr=attr, data=data.hex())])
    (tmp / "input.json").write_text(json.dumps(dict(version=2, variables=variables)))
    run("virt-fw-vars", "-l", "ERROR", "-i", VARS, "--set-json", "input.json",
        "-o", "nv.fd", cwd=tmp)


def verify_backup(data):
    check(data and len(data) == 368, "missing or wrong-sized backup")
    check(data[:8] == b"C2BAK001" and int.from_bytes(data[8:12], "little") == SIZE
          and int.from_bytes(data[12:16], "little") == 7, "malformed header")
    check(data[16:32] == Uuid(GUID).bytes_le, "incorrect backup GUID")
    check(data[32:48] in (Uuid(UUID).bytes_le, Uuid(UUID).bytes), "incorrect machine ID")
    check(data[48:48 + SIZE] == ORIGINAL, "mismatch between saved and original bytes")
    check(data[48 + SIZE:364] == bytes(5), "nonzero reserved bytes")
    check(zlib.crc32(data[:364]) == int.from_bytes(data[364:], "little"),
          "bad checksum on saved backup")


class Guest:
    """Drive the virtual keyboard over a local QMP pipe. Watch the serial console."""

    def __init__(self, tmp, *, uuid=UUID, model="p7-1170t", vendor="Hewlett-Packard",
                 bios="7.16", board="2AC2", rev="2.00", usb=True, readonly=False, **_):
        self.cwd = tmp
        self.serial = tmp / "guest.log"
        self.serial.unlink(missing_ok=True)
        cmd = ["qemu-system-x86_64", "-machine", "pc,smbios-entry-point-type=32",
               "-m", "256", "-accel", "tcg", "-nic", "none", "-vga", "std",
               "-display", "none", "-serial", "file:guest.log", "-qmp", "stdio",
               "-monitor", "none", "-no-reboot", "-no-user-config",
               "-drive", f"if=pflash,unit=0,format=raw,readonly=on,file={CODE}",
               "-drive", "if=pflash,unit=1,format=raw,file=nv.fd",
               "-drive", "if=none,id=stick,format=raw,file=usb.img" +
               (",readonly=on" if readonly else ""),
               "-smbios", "type=0,vendor=AMI,version=" + bios,
               "-smbios", f"type=1,manufacturer={vendor},product={model},uuid={uuid}",
               "-smbios", f"type=2,manufacturer=PEGATRON CORPORATION,product={board},version={rev}"]
        if usb:
            cmd += ["-device", "qemu-xhci", "-device", "usb-storage,drive=stick,bootindex=1"]
        else:
            cmd += ["-device", "ide-hd,drive=stick,bootindex=1"]
        if "TOOLS" in os.environ:
            cmd += ["-L", PREFIX / "share/qemu", "-L", PREFIX / "share/seabios"]
        with (tmp / "qemu.log").open("w") as log:
            self.p = sp.Popen(cmd, cwd=tmp, stdin=sp.PIPE, stdout=sp.PIPE,
                              stderr=log, text=True)

    def qmp(self, cmd, **args):
        self.p.stdin.write(json.dumps({"execute": cmd, "arguments": args}) + "\n")
        self.p.stdin.flush()
        while True:
            raw = self.p.stdout.readline()
            check(raw, "QEMU exited: " + (self.cwd / "qemu.log").read_text()[-500:])
            msg = json.loads(raw)
            if "return" in msg:
                return msg["return"]
            check("error" not in msg, msg.get("error"))

    def close(self):
        try:
            if self.p.poll() is None:
                self.qmp("quit")
                self.p.wait(timeout=8)
        finally:
            if self.p.poll() is None:
                self.p.kill()
                self.p.wait()

    def text(self):
        if not self.serial.exists():
            return ""
        data = self.serial.read_text(errors="replace")
        return re.sub(r"\x1b\[[0-9;?=]*[a-zA-Z]", "", data)

    def wait(self, *patterns, timeout=45, pos=0):
        end = time.monotonic() + timeout
        while self.p.poll() is None and time.monotonic() < end:
            text = self.text()[pos:]
            for pattern in patterns:
                if pattern in text:
                    time.sleep(0.12)
                    return pattern
            time.sleep(0.08)
        raise RuntimeError(f"Expected {patterns!r}; last screen: {self.text()[-600:]}")

    def key(self, key):
        self.qmp("send-key", keys=[dict(type="qcode", data=key)], **{"hold-time": 40})
        time.sleep(0.105)

    def screenshot(self, dest):
        self.qmp("screendump", filename="screen.ppm")
        with Image.open(self.cwd / "screen.ppm") as im:
            im.save(dest.with_suffix(".png"))


def error_record(name, exc):
    details = str(exc)
    if isinstance(exc, sp.CalledProcessError):
        details += (exc.stderr or b"").decode(errors="replace")
    print("FAIL", name, details, flush=True)
    return dict(name=name, passed=False, detail=details)


