#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads an IPSW's central directory from Apple's server with byte ranges, and prints
the members MipadOS cares about with their offsets and sizes; optionally downloads some
of them. Nothing of the firmware is written anywhere but where --out says.

usage: ipsw_members.py URL [--json] [--grep RE ...] [--get MEMBER --out FILE ...]
"""
import argparse
import json
import re
import struct
import sys
import time
import urllib.request


def fetch(url, start, end=None, tries=6):
    rng = f"bytes={start}-" + ("" if end is None else str(end))
    for i in range(tries):
        try:
            req = urllib.request.Request(url, headers={"Range": rng})
            with urllib.request.urlopen(req, timeout=120) as r:
                total = None
                cr = r.headers.get("Content-Range")
                if cr and "/" in cr:
                    total = int(cr.rsplit("/", 1)[1])
                return r.read(), total
        except Exception as e:  # noqa: BLE001 — retried, then raised
            if i == tries - 1:
                raise
            print(f"retry {i + 1}: {e}", file=sys.stderr)
            time.sleep(2 * (i + 1))


def central_directory(url):
    # The archive's size (from the one-byte answer's Content-Range), then its last 64 KiB:
    # the end records.
    _, total = fetch(url, 0, 0)
    tail, _ = fetch(url, max(0, total - 65536), total - 1)
    at = tail.rfind(b"PK\x05\x06")
    if at < 0:
        raise SystemExit("no end of central directory")
    count, cd_size, cd_off = struct.unpack_from("<HII", tail, at + 10)
    if cd_off == 0xFFFFFFFF or count == 0xFFFF:
        loc = tail.rfind(b"PK\x06\x07")
        (z64_off,) = struct.unpack_from("<Q", tail, loc + 8)
        z64, _ = fetch(url, z64_off, z64_off + 55)
        count, cd_size, cd_off = struct.unpack_from("<QQQ", z64, 32)
    cd, _ = fetch(url, cd_off, cd_off + cd_size - 1)
    members, p = [], 0
    for _ in range(count):
        if cd[p:p + 4] != b"PK\x01\x02":
            raise SystemExit(f"bad central entry at {p}")
        method, = struct.unpack_from("<H", cd, p + 10)
        crc, csize, usize = struct.unpack_from("<III", cd, p + 16)
        nlen, xlen, clen = struct.unpack_from("<HHH", cd, p + 28)
        lho, = struct.unpack_from("<I", cd, p + 42)
        name = cd[p + 46:p + 46 + nlen].decode()
        extra = cd[p + 46 + nlen:p + 46 + nlen + xlen]
        q = 0
        while q + 4 <= len(extra):
            hid, hlen = struct.unpack_from("<HH", extra, q)
            if hid == 1:
                vals, r = [], q + 4
                for want in (usize == 0xFFFFFFFF, csize == 0xFFFFFFFF, lho == 0xFFFFFFFF):
                    if want:
                        vals.append(struct.unpack_from("<Q", extra, r)[0])
                        r += 8
                    else:
                        vals.append(None)
                usize = vals[0] if vals[0] is not None else usize
                csize = vals[1] if vals[1] is not None else csize
                lho = vals[2] if vals[2] is not None else lho
            q += 4 + hlen
        members.append({"name": name, "method": method, "compressed": csize,
                        "size": usize, "crc32": f"{crc:08x}", "header": lho})
        p += 46 + nlen + xlen + clen
    return total, members


def data_offset(url, m):
    h, _ = fetch(url, m["header"], m["header"] + 29)
    nlen, xlen = struct.unpack_from("<HH", h, 26)
    return m["header"] + 30 + nlen + xlen


def download(url, m, out, chunk=64 << 20):
    if m["method"] != 0:
        raise SystemExit(f"{m['name']} is compressed (method {m['method']}); store-only expected")
    start = data_offset(url, m)
    with open(out, "wb") as f:
        done = 0
        while done < m["compressed"]:
            n = min(chunk, m["compressed"] - done)
            b, _ = fetch(url, start + done, start + done + n - 1)
            if len(b) != n:
                raise SystemExit(f"short read {len(b)} != {n}")
            f.write(b)
            done += n
    print(f"downloaded {m['name']} -> {out} ({done} bytes)", file=sys.stderr)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("url")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--grep", action="append", default=[])
    ap.add_argument("--get", action="append", default=[])
    ap.add_argument("--out", action="append", default=[])
    a = ap.parse_args()
    total, members = central_directory(a.url)
    pats = [re.compile(g) for g in a.grep] or [re.compile(r"\.dmg\.aea$|DeviceTree|BuildManifest\.plist$|Restore\.plist$")]
    shown = [m for m in members if any(p.search(m["name"]) for p in pats)]
    if a.json:
        print(json.dumps({"ipsw_size": total, "members": shown}, indent=1))
    else:
        print(f"ipsw_size {total}")
        for m in shown:
            print(f"{m['name']}\tmethod={m['method']}\tcompressed={m['compressed']}\tsize={m['size']}")
    for name, out in zip(a.get, a.out):
        hit = [m for m in members if m["name"] == name or m["name"].endswith("/" + name)]
        if len(hit) != 1:
            raise SystemExit(f"member {name}: {len(hit)} matches")
        if hit[0]["method"] == 0:
            download(a.url, hit[0], out)
        else:  # small compressed members (plists): fetch whole and inflate
            import zlib
            start = data_offset(a.url, hit[0])
            b, _ = fetch(a.url, start, start + hit[0]["compressed"] - 1)
            open(out, "wb").write(zlib.decompress(b, -15))
            print(f"inflated {name} -> {out}", file=sys.stderr)


if __name__ == "__main__":
    main()
