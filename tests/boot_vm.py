#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""File-backed QEMU/OVMF boot-entry loss and recovery tests. See vm.py for tools.

Run python3 tests/boot_vm.py --out evidence [--backup PATH] [--writer PATH].
Omitting both paths tests both editions together. One path tests that edition.
Every boot uses a new process, offline NVRAM snapshots and a temporary virtual
FAT32 disk. No physical media, host firmware variables, network or Windows.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import tempfile
from unittest.mock import patch

import vm
from vm import check, digest, run

GLOBAL = "8be4df61-93ca-11d2-aa0d-00e098032b8c"
FILE = "::/C2FULL.BAK"
TARGET = r"\EFI\Microsoft\Boot\bootmgfw.efi"
ORDER = "BootOrder"
CUSTOM = "Boot4142"
UNLISTED = "BootC0DE"


def wide(text):
    return (text + "\0").encode("utf-16-le")


def load_option(title, filename, extra):
    """An active EFI_LOAD_OPTION with a short-form FilePath device path."""
    path = wide(filename)
    node = struct.pack("<BBH", 4, 4, 4 + len(path)) + path + b"\x7f\xff\x04\x00"
    return struct.pack("<IH", 1, len(node)) + wide(title) + node + extra


def var(name, data):
    return dict(name=name, guid=GLOBAL, attr=7, data=data.hex())


def payload(record):
    return bytes.fromhex(record["data"])


def update(tmp, add=(), delete=()):
    """Rewrite only a stopped guest's temporary, file-backed NVRAM store."""
    (tmp / "patch.json").write_text(json.dumps(dict(version=2, variables=list(add))))
    remove = [s for name in delete for s in ("-d", name)]
    run("virt-fw-vars", "-l", "ERROR", "-i", "nv.fd", *remove,
        "--set-json", "patch.json", "-o", "new.fd", cwd=tmp)
    (tmp / "new.fd").replace(tmp / "nv.fd")


def snapshot(tmp):
    """Independently extract all numbered boot entries, even unordered ones."""
    run("virt-fw-vars", "-l", "ERROR", "-i", "nv.fd", "--output-json",
        "dump.json", cwd=tmp)
    entries = json.loads((tmp / "dump.json").read_text())["variables"]
    boot = {}
    setup = None
    for v in entries:
        if v["name"] == "Setup" and v["guid"] == vm.GUID:
            check(setup is None, "duplicate Setup")
            setup = v
        if v["guid"] == GLOBAL and re.fullmatch(r"Boot(?:[0-9a-fA-F]{4}|Order)", v["name"]):
            check(v["name"] not in boot, "duplicate boot variable")
            boot[v["name"]] = v
    names = run("mdir", "-i", "usb.img", "-b", "::/", cwd=tmp).decode().upper()
    file = run("mtype", "-i", "usb.img", FILE, cwd=tmp) if "C2FULL.BAK" in names else None
    return boot, setup, file


def compare(actual, expected):
    diff = sorted(k for k in actual.keys() | expected.keys() if actual.get(k) != expected.get(k))
    check(not diff, f"boot variable name, GUID, attributes or bytes differ for {diff}")


def verify_backup(data, boot):
    """Reconstruct the expected boot section directly from the offline dump."""
    check(data and len(data) >= 416, "missing or truncated C2FULL.BAK")
    vm.verify_backup(data[:368])
    for k, v in boot.items():
        check(v == var(k, payload(v)), f"unexpected attributes or GUID on {k}")
    order = payload(boot[ORDER])
    keys = sorted(boot.keys() - {ORDER}, key=lambda k: int(k[4:], 16))
    expected = b"C2BOOT01" + struct.pack("<II", len(keys), len(order)) + order
    for k in keys:
        raw = payload(boot[k])
        expected += k[4:].encode("ascii") + struct.pack("<I", len(raw)) + raw
    check(data[368:-32] == expected, "backup differs from offline boot variables")
    check(hashlib.sha256(data[:-32]).digest() == data[-32:], "incorrect backup digest")
    return data[-32:-20].hex().upper()


def put(tmp, path, data):
    run("mcopy", "-o", "-i", "usb.img", "-", path, cwd=tmp, stdin=data)
    check(run("mtype", "-i", "usb.img", path, cwd=tmp) == data, "wrong file on virtual media")


def guest(tmp, **options):
    # vm.Guest's bootindex would force USB priority and hide broken BootOrder.
    # Keep all its emulation/sandbox choices but remove only this test override.
    popen = vm.sp.Popen

    def launch(cmd, **kwargs):
        check(cmd[0] == "qemu-system-x86_64", "unexpected child process")
        new = [str(v).replace(",bootindex=1", "") for v in cmd]
        check(not any("bootindex" in v for v in new), "boot priority override")
        return popen(new, **kwargs)

    with patch.object(vm.sp, "Popen", launch):
        return vm.Guest(tmp, **options)


def type_line(g, value):
    for c in value.lower():
        g.key(c)
    if "Enter to exit" not in g.text():
        g.key("ret")


def drive(g, dest, key, result, code, target):
    g.qmp("qmp_capabilities")
    state = g.wait("Menu ready", "STOP")
    if key is None and result == "STOP":
        check(state == "STOP", "menu available despite missing Setup")
        g.wait("Enter to exit", timeout=12)
        g.screenshot(dest)
        return
    check(state == "Menu ready", f"did not reach the menu: {g.text()[-600:]}")
    if target:
        check('starting Boot4142 "Windows Boot Manager"' in g.text() and TARGET in g.text(),
              "OVMF failed to start the synthetic target through Boot4142")
    if key is None:
        g.screenshot(dest)
        return
    if result == "Backup verified":
        g.screenshot(dest.parent / "menu")
    pos = len(g.text())
    g.key(key)
    entered_code = False
    word = {"b": "BACKUP", "a": "LEGACY", "r": "RESTORE", "t": "RECOVER"}.get(key)
    if word:
        state = g.wait("Type " + word, "Enter to exit", pos=pos, timeout=12)
        if state != "Enter to exit":
            check(result not in ("Boot entries already match", "Cancelled") or code is not None,
                  "unexpected interactive confirmation")
            pos = len(g.text())
            type_line(g, word)
            if key == "t":
                state = g.wait("Recovery code", "Enter to exit", pos=pos, timeout=12)
                if state != "Enter to exit":
                    check(code is not None, "unexpected recovery code request")
                    type_line(g, code)
                    entered_code = True
    g.wait("Enter to exit", timeout=15)
    g.screenshot(dest)
    if result in ("Backup verified", "Backup matches", "Boot recovery verified"):
        check("Active Windows path in BootOrder   Boot4142" in g.text(), "missing Windows path indicator")
    check(entered_code == (code is not None), "wrong recovery confirmation flow")
    check(result in g.text(), f"expected {result}, saw {g.text()[-650:]}")
    if result != "STOP":
        check("STOP" not in g.text(), "unexpected STOP")
    # Stop at the result screen to avoid launching another option and changing
    # the next boot order before the independent offline snapshot.


class Trial:
    def __init__(self, tmp, out, cases, backup, writer):
        self.tmp, self.out, self.cases = tmp, out, cases
        self.writer, self.saver = writer, backup or writer
        self.image = self.saver
        self.setup = dict(name="Setup", guid=vm.GUID, attr=7, data=vm.ORIGINAL.hex())
        self.file = None
        self.name = "fixture"
        self.usb = None
        vm.init_files(tmp, self.image)
        # Stand-in on the same FAT disk, not a Windows installation.
        run("mmd", "-i", "usb.img", "::/EFI/Microsoft", "::/EFI/Microsoft/Boot", cwd=tmp)
        put(tmp, "::" + TARGET.replace("\\", "/"), self.saver)

    def boot(self, name, key, result, expected, *, code=None, once=False,
             target=False, image=None, setup=None, **options):
        self.name = name
        if image is not None and image != self.image:
            put(self.tmp, vm.BINARY, image)
            self.image = image
        if once:
            # BootNext is a one-shot USB selection. It is NOT saved/restored.
            update(self.tmp, [var("BootNext", struct.pack("<H", self.usb))])
        before, before_cfg, original_file = snapshot(self.tmp)
        check(before_cfg == self.setup and original_file == self.file, "incorrect starting state")
        if target:
            check(not once, "target boot must use the stored BootOrder")
            compare(before, expected)
        dest = self.out / name
        g = guest(self.tmp, **options)
        try:
            drive(g, dest, key, result, code, target)
        finally:
            try:
                log = g.text()
                dest.with_suffix(".txt").write_text(log)
            finally:
                g.close()
        after, cfg, file = snapshot(self.tmp)
        if self.setup is not None:
            label = "EFI Compatible ROM (0x01)" if payload(self.setup)[vm.OFFSET] else "Legacy ROM (0x00)"
            check("Current    " + label in log, "incorrect on-screen Setup value")
        evidence = dict(before=before, after=after)
        dest.with_suffix(".json").write_text(json.dumps(evidence, indent=2, sort_keys=True) + "\n")
        if expected is not None:
            compare(after, expected)
        if setup is not None:
            self.setup = dict(self.setup, data=setup.hex())
        check(cfg == self.setup, "unexpected persistent Setup change")
        check(run("mtype", "-i", "usb.img", vm.BINARY, cwd=self.tmp) == self.image,
              "EFI binary was modified")
        if result == "Backup verified":
            self.code = verify_backup(file, after)
            check(re.search(r"Recovery code\s+" + self.code, log), "incorrect recovery code on screen")
            self.file = file
        else:
            check(file == self.file, "backup changed unexpectedly")
        rec = dict(name=name, outcome=result, passed=True, boot_next_usb=once,
                   launched_via_restored_boot4142=target,
                   launched_efi_sha256=digest(self.saver if target else self.image),
                   setup_before_sha256=digest(payload(before_cfg)) if before_cfg else None,
                   setup_after_sha256=digest(payload(cfg)) if cfg else None,
                   backup_sha256=digest(file), order=after[ORDER]["data"],
                   changed_boot_vars=sorted(k for k in after.keys() | before.keys()
                                            if after.get(k) != before.get(k)))
        self.cases.append(rec)
        print("PASS", name, result, flush=True)
        return after

    def reset(self, name):
        self.name = name
        before, cfg, backup = snapshot(self.tmp)
        update(self.tmp, delete=before.keys())
        after, new_cfg, new_backup = snapshot(self.tmp)
        check(not after and cfg == new_cfg and backup == new_backup, "offline reset failed")
        evidence = dict(before=before, after=after)
        (self.out / f"{name}.json").write_text(json.dumps(evidence, indent=2, sort_keys=True) + "\n")

    def exercise(self, quick):
        baseline = self.boot("01-baseline", None, "Menu ready", None)
        check(ORDER in baseline and CUSTOM not in baseline and UNLISTED not in baseline,
              "unexpected OVMF defaults")
        usb = [k for k, v in baseline.items() if wide("USB")[:-2] in payload(v)]
        check(len(usb) == 1, "expected a single OVMF USB boot entry")
        self.usb = int(usb[0][4:], 16)
        win = load_option("Windows Boot Manager", TARGET,
                          b"WINDOWS\0\x01\0\0\0" + bytes(range(128)))
        other = load_option("Test recovery", r"\EFI\Test\recovery.efi", bytes(range(64)))
        original = dict(baseline)
        original[CUSTOM] = var(CUSTOM, win)
        original[UNLISTED] = var(UNLISTED, other)
        original[ORDER] = var(ORDER, struct.pack("<H", 0x4142) + payload(baseline[ORDER]))
        update(self.tmp, [original[k] for k in (CUSTOM, UNLISTED, ORDER)])
        compare(snapshot(self.tmp)[0], original)
        self.boot("02-backup", "b", "Backup verified", original, once=True)
        self.boot("03-verify", "v", "Backup matches", original, once=True)
        if not quick:
            self.boot("04-no-overwrite", "b", "STOP", original, once=True)
            if self.writer != self.saver:
                self.boot("05-disabled-recovery", "t", "Cancelled", original, once=True)
            intact = self.file
            self.file = vm.changed(intact, intact[-1] ^ 1, len(intact)-1)
            put(self.tmp, FILE, self.file)
            self.boot("06-corrupt-verify", "v", "STOP", original, once=True)
            self.file = intact
            put(self.tmp, FILE, intact)
        if not self.writer:
            self.reset("cleared")
            self.boot("07-cleared-verify", "v", "STOP", baseline)
            return
        self.boot("07-unchanged", "t", "Boot entries already match", original,
                  once=True, image=self.writer)
        if not quick:
            self.boot("08-priority", "a", "Change verified", original, once=True, setup=vm.LEGACY)
            self.boot("09-priority-restore", "r", "Restore verified", original,
                      once=True, setup=vm.ORIGINAL)
            # A valid existing option with the same number but different bytes.
            conflict = dict(original)
            conflict[CUSTOM] = var(CUSTOM, win[:-1] + bytes([win[-1] ^ 1]))
            update(self.tmp, [conflict[CUSTOM]])
            self.boot("10-id-conflict", "t", "STOP", conflict, once=True)
        self.reset("cleared-probe")
        # The application has no control over OVMF's own USB/shell/UI options.
        # Measure those again after deleting *all* numbered options and order.
        self.boot("11-regenerated", "v", "STOP", baseline)
        if not quick:
            bad = self.code[:-1] + ("0" if self.code[-1] != "0" else "1")
            self.boot("12-wrong-code", "t", "Cancelled", baseline, code=bad)
            intact = self.file
            self.file = vm.changed(intact, intact[-1] ^ 1, len(intact)-1)
            put(self.tmp, FILE, self.file)
            self.boot("13-corrupt-recovery", "t", "STOP", baseline)
            self.file = intact
            put(self.tmp, FILE, intact)
            self.boot("14-other-machine", "t", "STOP", baseline, uuid=vm.UUID[:-1]+"1")
        self.reset("cleared-before-recovery")
        self.boot("15-recover", "t", "Boot recovery verified", original, code=self.code)
        # No BootNext, bootindex, file swap or offline edit between these boots.
        # The restored Boot4142 must be selected and launch the stand-in app.
        self.boot("16-cold-launch", "v", "Backup matches", original, target=True)
        if quick:
            return
        self.boot("17-repeat", "t", "Boot entries already match", original, once=True)
        update(self.tmp, [baseline[ORDER]])
        self.boot("18-order-only", "t", "Boot recovery verified", original, code=self.code)
        extra = [var("Boot5151", load_option("Extra", r"\EFI\extra.efi", b"new")),
                 var("Boot7575", load_option("Unlisted", r"\EFI\other.efi", b"newer"))]
        suffix = struct.pack("<H", 0x5151)
        new_order = var(ORDER, payload(baseline[ORDER]) + suffix)
        update(self.tmp, extra + [new_order], [CUSTOM, UNLISTED])
        merged = dict(original)
        merged.update({v["name"]: v for v in extra})
        merged[ORDER] = var(ORDER, payload(original[ORDER]) + suffix)
        self.boot("19-preserve-extra", "t", "Boot recovery verified", merged, code=self.code)
        self.boot("20-preserve-cold", "esc", "Cancelled", merged, target=True)
        # This is a fail-closed case, not a claim that all physical resets
        # leave a compatible Setup variable that the app could use.
        update(self.tmp, delete=["Setup"])
        self.setup = None
        self.boot("21-missing-setup", None, "STOP", merged, once=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True, help="new or empty directory")
    p.add_argument("--backup", type=Path, help="backup-only EFI app")
    p.add_argument("--writer", type=Path, help="full EFI app")
    p.add_argument("--quick", action="store_true", help="short recovery lifecycle")
    args = p.parse_args()
    if not args.backup and not args.writer:
        args.writer = vm.ROOT / "EFI/BOOT/BOOTX64.EFI"
        args.backup = vm.ROOT / "backup/EFI/BOOT/BOOTX64.EFI"
    backup = args.backup.read_bytes() if args.backup else None
    writer = args.writer.read_bytes() if args.writer else None
    if not vm.CODE.is_file() or not vm.VARS.is_file():
        p.error("Set OVMF_DIR to the directory of the 4M OVMF CODE and VARS files")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        p.error("output directory must be empty")
    cases = []
    report = dict(backup_efi_sha256=digest(backup), writer_efi_sha256=digest(writer),
                  ovmf_code_sha256=digest(vm.CODE.read_bytes()),
                  ovmf_vars_sha256=digest(vm.VARS.read_bytes()), synthetic_data=True,
                  qemu=run("qemu-system-x86_64", "--version").decode().splitlines()[0],
                  reset="Offline deletion of Boot#### and BootOrder only. OVMF regenerates defaults.",
                  target="UEFI test app at simulated Windows path. No Windows or physical HP.",
                  quick=args.quick, cases=cases)
    with tempfile.TemporaryDirectory() as temp:
        trial = Trial(Path(temp), out, cases, backup, writer)
        try:
            trial.exercise(args.quick)
        except Exception as exc:
            cases.append(vm.error_record(trial.name, exc))
    report["passed"] = sum(case["passed"] for case in cases)
    report["failed"] = len(cases) - report["passed"]
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{report['passed']} passed, {report['failed']} failed")
    return int(bool(report["failed"]))


if __name__ == "__main__":
    raise SystemExit(main())
