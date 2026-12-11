#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarises iOS crash reports (.ips) under a root's CrashReporter directories, newest first,
for CI (.github/workflows/ipad-boot.yml): the process, the exception and termination, and the
top frames of the thread that crashed and of the last exception's backtrace, with the image each
frame is in. Text only; the reports stay where they are.

usage: crash_summary.py ROOT [PROCESS_RE] [COUNT]
"""
import glob
import json
import os
import re
import sys

root = sys.argv[1]
want = re.compile(sys.argv[2] if len(sys.argv) > 2 else ".", re.I)
count = int(sys.argv[3]) if len(sys.argv) > 3 else 4
files = []
for d in ("private/var/mobile/Library/Logs/CrashReporter", "private/var/root/Library/Logs/CrashReporter"):
    files += glob.glob(os.path.join(root, d, "**", "*.ips"), recursive=True)
files.sort(key=os.path.getmtime, reverse=True)
print(f"{len(files)} crash reports")
for f in files[:200]:
    print("  ", os.path.basename(f))
shown = 0
for path in files:
    if shown >= count:
        break
    text = open(path, encoding="utf-8", errors="replace").read()
    first, _, rest = text.partition("\n")
    try:
        head = json.loads(first)
        body = json.loads(rest) if rest.strip().startswith("{") else {}
    except ValueError:
        head, body = {}, {}
    name = body.get("procName") or head.get("app_name") or head.get("name") or os.path.basename(path)
    if not want.search(name) and not want.search(os.path.basename(path)):
        continue
    shown += 1
    print(f"\n==== {os.path.basename(path)}: {name}")
    for k in ("bug_type", "incident_id"):
        if k in head:
            print(f"  {k}: {head[k]}")
    for k in ("exception", "termination", "asi", "ktriageinfo", "vmregioninfo", "crashReporterKey"):
        if k in body:
            print(f"  {k}: {json.dumps(body[k])[:1500]}")
    images = body.get("usedImages", [])

    def frames(fr, n=30):
        for i, x in enumerate(fr[:n]):
            img = images[x.get("imageIndex", -1)].get("name", "?") if 0 <= x.get("imageIndex", -1) < len(images) else "?"
            print(f"    {i:2} {img:28.28} {x.get('symbol', '?')}+{x.get('symbolLocation', x.get('imageOffset', 0))}")

    for t in body.get("threads", []):
        if t.get("triggered"):
            print(f"  crashed thread: {t.get('name') or t.get('queue') or ''}")
            frames(t.get("frames", []))
    if body.get("lastExceptionBacktrace"):
        print("  last exception backtrace:")
        frames(body["lastExceptionBacktrace"])
    if not body:
        print(text[:3000])
