#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads a dyld shared cache directory (the main file and its subcaches) for what a new
device profile needs: the main file's UUID (the key of tools/fwprep/cache.go's
patchesByCache) and the instruction words at given unslid addresses, with the file each
is in. Prints only addresses and words; writes nothing.

usage: dsc_probe.py CACHE_DIR [ADDR[:COUNT] ...]
"""
import os
import struct
import sys


def mappings(path):
    with open(path, "rb") as f:
        h = f.read(0x200)
        if not h.startswith(b"dyld_v1"):
            return []
        off, count = struct.unpack_from("<II", h, 0x10)
        f.seek(off)
        out = []
        for _ in range(count):
            addr, size, foff, _maxp, _initp = struct.unpack("<QQQII", f.read(32))
            out.append((addr, size, foff))
        return out


def main():
    d = sys.argv[1]
    main_file = os.path.join(d, "dyld_shared_cache_arm64e")
    with open(main_file, "rb") as f:
        h = f.read(0x100)
    print("magic", h[:16].rstrip(b"\0").decode(errors="replace"))
    print("uuid", h[0x58:0x68].hex())
    files = sorted(n for n in os.listdir(d) if n.startswith("dyld_shared_cache_arm64e")
                   and not n.endswith((".map", ".atlas", ".symbols")))
    maps = [(n, m) for n in files for m in mappings(os.path.join(d, n))]
    for arg in sys.argv[2:]:
        a, _, c = arg.partition(":")
        addr, count = int(a, 16), int(c or "8")
        for name, (base, size, foff) in maps:
            if base <= addr < base + size:
                with open(os.path.join(d, name), "rb") as f:
                    f.seek(foff + addr - base)
                    words = struct.unpack(f"<{count}I", f.read(4 * count))
                print(f"{addr:#x} {name}: " + " ".join(f"{w:08x}" for w in words))
                break
        else:
            print(f"{addr:#x}: in no mapping")


if __name__ == "__main__":
    main()
