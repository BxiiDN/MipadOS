#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pulls one program's os_log records out of an ikernel log taken with --log trap --only PROG
and OS_ACTIVITY_DT_MODE=1 (.github/workflows/ipad-boot.yml). A record is one writev to the
program's stderr, which the trap log shows as `  writev fd 2: ` lines, one per iovec: the first
with the date, the program and the category, the next ones the message. Prints the records
whose text matches, oldest first, each on one line.

usage: oslog_records.py LOG PROG [REGEX]
"""
import re
import sys

log, prog = sys.argv[1], sys.argv[2]
want = re.compile(sys.argv[3] if len(sys.argv) > 3 else r".", re.I)
head = re.compile(r"^\s*writev? fd 2: (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+\S*) " + re.escape(prog) + r"\[")
part = re.compile(r"^\s*writev? fd 2: ?(.*)$")
rec, shown = None, 0


def flush():
    global rec, shown
    if rec is not None and want.search(rec) and shown < 600:
        print(rec[:900])
        shown += 1
    rec = None


with open(log, "rb") as f:
    for raw in f:
        line = raw.decode("utf-8", "replace").rstrip("\n")
        m = head.match(line)
        if m:
            flush()
            rec = line[m.start(1):].rstrip()
            continue
        if rec is not None:
            p = part.match(line)
            if p:
                rec += " " + p.group(1).strip()
            else:
                flush()
flush()
