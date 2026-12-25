# SPDX-License-Identifier: MIT
"""Compare the exact freestanding backup digest routine with Python hashlib."""
import ctypes
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

SOURCE = Path(__file__).resolve().parents[1] / "source"
WRAPPER = """
#include "sha256.h"
void digest(const U8 *data, U32 len, U8 out[32]) { sha256(data, len, out); }
"""


def main():
    with tempfile.TemporaryDirectory() as tmp:
        lib = Path(tmp) / "digest.so"
        subprocess.run([
            os.environ.get("HOST_CC", "cc"), "-std=c11", "-Wall", "-Wextra",
            "-Werror", "-O2", "-ffreestanding", "-fno-builtin", "-I", SOURCE,
            "-x", "c", "-shared", "-fPIC", "-o", lib, "-",
        ], input=WRAPPER, text=True, check=True)
        digest = ctypes.CDLL(str(lib)).digest
        digest.argtypes = (ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p)
        digest.restype = None

        cases = [b"abc", b"a" * 1_000_000, bytes(range(256))]
        # All padding boundaries, plus setup, boot and full archive lengths.
        sizes = [*range(256), 311, 368, 4095, 4096, 8192, 65535, 65536, 65537,
                 66560, 66592]
        cases += [bytes((i * 131 + 177) & 255 for i in range(n)) for n in sizes]
        for data in cases:
            # Both arguments deliberately start at unaligned addresses.
            src = ctypes.create_string_buffer(b"X" + data + b"Y")
            dst = ctypes.create_string_buffer(b"Z" * 34, 34)
            digest(ctypes.byref(src, 1), len(data), ctypes.byref(dst, 1))
            if dst.raw != b"Z" + hashlib.sha256(data).digest() + b"Z":
                raise AssertionError(f"digest or output bounds incorrect at {len(data)}")
            if src.raw != b"X" + data + b"Y\0":
                raise AssertionError("digest modified input")
        print(f"SHA-256 PASS, {len(cases)} cases matched hashlib")


if __name__ == "__main__":
    main()
