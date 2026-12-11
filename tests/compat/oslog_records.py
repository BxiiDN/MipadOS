#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pulls one program's os_log records out of an ikernel log taken with --log trap --only PROG
and OS_ACTIVITY_DT_MODE=1 (.github/workflows/ipad-boot.yml): each record is a write to the
program's stderr, which the trap log shows as `writev fd 2: ` and the text, over as many lines
as it has. Prints the records whose category or text matches, oldest first, each on one line.

usage: oslog_records.py LOG PROG [REGEX]
"""
import re
import sys

log, prog = sys.argv[1], sys.argv[2]
want = re.compile(sys.argv[3] if len(sys.argv) > 3 else r".", re.I)
start = re.compile(r"(write|writev) fd 2: (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+\S*) " + re.escape(prog) + r"\[")
trap = re.compile(r"^\s*(\[|\d+ |ikernel|input: |kev )")
rec, shown = None, 0
with open(log, "rb") as f:
    for raw in f:
        line = raw.decode("utf-8", "replace").rstrip("\n")
        m = start.search(line)
        if m:
            if rec and want.search(rec):
                print(rec[:600])
                shown += 1
            rec = line[m.start(2):]
            continue
        if rec is not None:
            if trap.match(line) or "fd 2:" in line or not line.strip():
                if want.search(rec):
                    print(rec[:600])
                    shown += 1
                rec = None
            else:
                rec += " | " + line.strip()
        if shown >= 400:
            break
if rec and want.search(rec) and shown < 400:
    print(rec[:600])
