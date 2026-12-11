#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Names addresses in a dyld shared cache: the image each unslid address is in, and the
nearest exported symbol at or below it (with the offset), from the cache files alone (no
.symbols subcache needed). For reading ikernel's frame lines in CI. Writes nothing.

usage: dsc_sym.py CACHE_DIR ADDR [ADDR ...]
"""
import bisect
import os
import struct
import sys


class Cache:
    def __init__(self, d):
        self.maps = []  # (addr, size, file, fileoff)
        main = os.path.join(d, "dyld_shared_cache_arm64e")
        names = sorted(n for n in os.listdir(d) if n.startswith("dyld_shared_cache_arm64e")
                       and not n.endswith((".map", ".atlas", ".symbols")))
        self.files = {}
        for n in names:
            p = os.path.join(d, n)
            f = open(p, "rb")
            self.files[n] = f
            h = f.read(0x20)
            if not h.startswith(b"dyld_v1"):
                continue
            off, count = struct.unpack_from("<II", h, 0x10)
            f.seek(off)
            for _ in range(count):
                addr, size, foff, _m, _i = struct.unpack("<QQQII", f.read(32))
                self.maps.append((addr, size, f, foff))
        self.maps.sort(key=lambda m: m[0])
        f = self.files["dyld_shared_cache_arm64e"]
        f.seek(0)
        h = f.read(0x200)
        moff = struct.unpack_from("<I", h, 0x10)[0]
        if moff >= 0x1c8:
            ioff, icount = struct.unpack_from("<II", h, 0x1c0)
        else:
            ioff, icount = struct.unpack_from("<II", h, 0x18)
        f.seek(ioff)
        raw = f.read(icount * 32)
        self.images = []
        for i in range(icount):
            addr, _mt, _ino, poff, _pad = struct.unpack_from("<QQQII", raw, i * 32)
            f.seek(poff)
            path = f.read(512).split(b"\0", 1)[0].decode(errors="replace")
            self.images.append((addr, path))
        self.images.sort()
        self.starts = [a for a, _ in self.images]
        self.exports = {}

    def read(self, addr, n):
        for a, size, f, foff in self.maps:
            if a <= addr < a + size:
                f.seek(foff + addr - a)
                return f.read(min(n, a + size - addr))
        return b""

    def image(self, addr):
        i = bisect.bisect_right(self.starts, addr) - 1
        return self.images[i] if i >= 0 else (0, "?")

    def symbols(self, base):
        if base in self.exports:
            return self.exports[base]
        out = []
        h = self.read(base, 32)
        if len(h) < 32 or struct.unpack_from("<I", h)[0] != 0xFEEDFACF:
            self.exports[base] = out
            return out
        ncmds, sizeofcmds = struct.unpack_from("<II", h, 16)
        cmds = self.read(base + 32, sizeofcmds)
        linkedit = trie = None
        text_end = base
        o = 0
        for _ in range(ncmds):
            cmd, size = struct.unpack_from("<II", cmds, o)
            if cmd == 0x19:
                seg = cmds[o + 8:o + 24].split(b"\0", 1)[0]
                vmaddr, vmsize, fileoff = struct.unpack_from("<QQQ", cmds, o + 24)
                if seg == b"__LINKEDIT":
                    linkedit = (vmaddr, fileoff)
                if seg == b"__TEXT":
                    text_end = vmaddr + vmsize
            elif cmd == 0x80000033:
                trie = struct.unpack_from("<II", cmds, o + 8)
            o += size
        if linkedit and trie and trie[1]:
            data = self.read(linkedit[0] + trie[0] - linkedit[1], trie[1])
            stack = [(0, "")]
            seen = set()
            while stack:
                node, prefix = stack.pop()
                if node in seen or node >= len(data):
                    continue
                seen.add(node)
                p = node
                tsize, p = uleb(data, p)
                if tsize:
                    q = p
                    flags, q = uleb(data, q)
                    if not flags & 0x8:  # not a re-export
                        off, q = uleb(data, q)
                        out.append((base + off, prefix))
                p += tsize
                if p >= len(data):
                    continue
                kids = data[p]
                p += 1
                for _ in range(kids):
                    e = data.index(b"\0", p)
                    edge = data[p:e].decode(errors="replace")
                    p = e + 1
                    child, p = uleb(data, p)
                    stack.append((child, prefix + edge))
        out.sort()
        self.exports[base] = (out, text_end)
        return self.exports[base]


def uleb(b, p):
    v = s = 0
    while p < len(b):
        x = b[p]
        p += 1
        v |= (x & 0x7F) << s
        s += 7
        if not x & 0x80:
            break
    return v, p


def main():
    c = Cache(sys.argv[1])
    for arg in sys.argv[2:]:
        a = int(arg, 16)
        base, path = c.image(a)
        name = path.rsplit("/", 1)[-1]
        got = c.symbols(base)
        sym = ""
        if got:
            syms, _end = got
            i = bisect.bisect_right([s for s, _ in syms], a) - 1
            if i >= 0:
                sym = f"{syms[i][1]} + {a - syms[i][0]:#x} (nearest export)"
        print(f"{a:#x}  {name} + {a - base:#x}  {sym}")


if __name__ == "__main__":
    main()
