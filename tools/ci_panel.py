#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Watches a booting system through ikernel's panel link for CI (.github/workflows/
ipad-boot.yml), where no one looks at the screen: one connection for the whole boot, the
newest frame written every so often, the guest's key processes listed, and once the Home
Screen is up, the frame read with OCR, an app's icon tapped by its label and the Home
Screen brought back with the bottom-edge swipe. Prints what it saw; the frames go to OUT.

usage: ci_panel.py OUT --minutes M --home-file PATH [--every S] [--tap LABEL] [--port N]

Needs tesseract (apt: tesseract-ocr) for the OCR part; without it the frames are still kept.
"""
import argparse
import os
import shutil
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import panel  # noqa: E402  (tools/panel.py: the link's protocol)

PROCS = ("launchd", "backboardd", "SpringBoard")
# Words only the Settings app's first page shows (its list), not the Home Screen.
SETTINGS_WORDS = {"general", "wi-fi", "bluetooth", "airplane", "accessibility", "battery", "privacy",
                  "notifications", "brightness", "wallpaper", "apple", "search", "focus"}


def save(frames, path):
    with frames.cond:
        f, n = frames.last, frames.count
    if f is None:
        return None
    w, h, seq, px = f
    panel.write_png(path, w, h, px)
    return w, h, seq, n


def running(name):
    return subprocess.run(["pgrep", "-x", name], capture_output=True).returncode == 0


def ocr(path):
    """Words with their boxes (tesseract's TSV), as (text, left, top, width, height, conf)."""
    if not shutil.which("tesseract"):
        return []
    out = subprocess.run(["tesseract", path, "stdout", "--psm", "11", "tsv"],
                         capture_output=True, text=True).stdout
    words = []
    for line in out.splitlines()[1:]:
        c = line.split("\t")
        if len(c) == 12 and c[11].strip():
            try:
                words.append((c[11].strip(), int(c[6]), int(c[7]), int(c[8]), int(c[9]), float(c[10])))
            except ValueError:
                pass
    return words


def report(tag, path, frames):
    got = save(frames, path)
    if not got:
        print(f"[{tag}] no frame yet")
        return []
    w, h, seq, n = got
    words = ocr(path)
    text = " ".join(t for t, *_ in words if len(t) > 1)
    print(f"[{tag}] {os.path.basename(path)}: frame {seq} of {n}, {w}x{h}; OCR: {text[:600]}")
    return words


def tap_label(s, frames, words, label):
    with frames.cond:
        w, h = frames.last[0], frames.last[1]
    for t, x, y, bw, bh, conf in words:
        if t.lower().strip(".,:") == label.lower():
            # The label is under its icon: tap the icon, a label's height or so above it.
            cx, cy = (x + bw / 2) / w, max(0.0, (y - 2.2 * bh) / h)
            print(f"tapping '{t}' (conf {conf:.0f}) at {cx:.3f},{cy:.3f}")
            panel.touch(s, 0, cx, cy)
            time.sleep(0.08)
            panel.touch(s, 2, cx, cy)
            return True
    print(f"no '{label}' found by OCR")
    return False


def swipe(s, x1, y1, x2, y2, dur=0.35):
    steps = max(2, int(dur / 0.016))
    panel.touch(s, 0, x1, y1)
    for k in range(1, steps + 1):
        time.sleep(dur / steps)
        panel.touch(s, 1, x1 + (x2 - x1) * k / steps, y1 + (y2 - y1) * k / steps)
    panel.touch(s, 2, x2, y2)


# The ways a touch's panel point (u, v) can be read: the four turns and their mirrors.
TRANSFORMS = [
    ("identity", lambda u, v: (u, v)),
    ("turn90", lambda u, v: (1 - v, u)),
    ("turn180", lambda u, v: (1 - u, 1 - v)),
    ("turn270", lambda u, v: (v, 1 - u)),
    ("transpose", lambda u, v: (v, u)),
    ("mirror-x", lambda u, v: (1 - u, v)),
    ("mirror-y", lambda u, v: (u, 1 - v)),
    ("anti-transpose", lambda u, v: (1 - v, 1 - u)),
]


def tap_at(s, x, y):
    panel.touch(s, 0, x, y)
    time.sleep(0.08)
    panel.touch(s, 2, x, y)


def settings_open(words):
    return len({t.lower().strip(".,:") for t, *_ in words} & SETTINGS_WORDS) >= 2


def tap_search(s, frames, words, label, out):
    """Taps the label's icon through each transform; the first after which the app's page is read
    is the one the system reads touches in."""
    with frames.cond:
        w, h = frames.last[0], frames.last[1]
    spot = None
    for t, x, y, bw, bh, conf in words:
        if t.lower().strip(".,:") == label.lower():
            spot = ((x + bw / 2) / w, max(0.0, (y - 2.2 * bh) / h))
    if not spot:
        print(f"no '{label}' found by OCR")
        return None
    for name, f in TRANSFORMS:
        x, y = f(*spot)
        print(f"tap search: {name}: the icon at {spot[0]:.3f},{spot[1]:.3f} sent as {x:.3f},{y:.3f}")
        tap_at(s, x, y)
        for k in range(5):
            time.sleep(10)
            seen = report(f"after {name} +{10 * (k + 1)}s", os.path.join(out, f"search-{name}-{k}.png"), frames)
            if settings_open(seen):
                print(f"TRANSFORM {name} opened {label}")
                return name, f
        # Whatever it opened instead: back to the Home Screen, through the same transform's bottom edge.
        bx0, by0 = f(0.5, 0.995)
        bx1, by1 = f(0.5, 0.55)
        swipe(s, bx0, by0, bx1, by1)
        time.sleep(8)
    print("TRANSFORM none opened " + label)
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--minutes", type=float, default=18)
    ap.add_argument("--every", type=float, default=45)
    ap.add_argument("--home-file", required=True)
    ap.add_argument("--tap", default="Settings")
    ap.add_argument("--port", type=int, default=27042)
    ap.add_argument("--tap-search", action="store_true",
                    help="tap the label's icon through each turn and mirror of the panel's axes, to find the one "
                         "the system reads touches in")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    start = time.time()
    s = None
    while s is None and time.time() - start < 120:
        try:
            s = socket.create_connection(("127.0.0.1", a.port))
        except OSError:
            time.sleep(1)
    if s is None:
        sys.exit("the panel link never answered")
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    frames = panel.Frames(s)
    frames.start()
    n, home_at, result = 0, None, {"home": False, "opened": False, "back": False}
    while time.time() - start < a.minutes * 60:
        time.sleep(a.every)
        n += 1
        state = ", ".join(f"{p} {'up' if running(p) else 'DOWN'}" for p in PROCS)
        print(f"== {time.strftime('%H:%M:%S')} t+{int(time.time() - start)}s: {state}")
        report(f"check {n}", os.path.join(a.out, f"{n:02d}.png"), frames)
        if home_at is None and os.path.exists(a.home_file):
            home_at = time.time()
            print(f"IconState.plist written at t+{int(home_at - start)}s")
        # Done once the layout exists and the screen has drawn and then been still a while:
        # frames come only when the picture changes, and the first ones come late on a CPU.
        # Done once the layout exists and the Home Screen's labels can be read: frames come only
        # when the picture changes, and the first ones come late on a CPU.
        if home_at is not None and frames.count > 0:
            words = ocr(os.path.join(a.out, f"{n:02d}.png"))
            if any(t.lower().strip(".,:") == a.tap.lower() for t, *_ in words):
                print(f"the Home Screen's labels are read ({frames.count} frames so far)")
                break
    if home_at is None:
        print("the Home Screen's layout was never written")
    if frames.count == 0:
        print("RESULT home=no opened=no back=no (no frame received)")
        return 1
    # The Home Screen: settled, read, an app opened by its label, then Home again.
    time.sleep(10)
    words = report("home", os.path.join(a.out, "home.png"), frames)
    result["home"] = bool(words)
    result["home"] = any(t.lower().strip(".,:") == a.tap.lower() for t, *_ in words)
    if a.tap_search:
        found = tap_search(s, frames, words, a.tap, a.out)
        result["opened"] = found is not None
        if found:
            name, f = found
            bx0, by0 = f(0.5, 0.995)
            bx1, by1 = f(0.5, 0.55)
            swipe(s, bx0, by0, bx1, by1)
            for k in range(6):
                time.sleep(10)
                back = report(f"after swipe home +{10 * (k + 1)}s", os.path.join(a.out, f"home-again-{k}.png"), frames)
                if any(t.lower().strip(".,:") == a.tap.lower() for t, *_ in back) and not settings_open(back):
                    result["back"] = True
                    break
    elif tap_label(s, frames, words, a.tap):
        # Opened only if the app's own page can be read: on a CPU an app's first launch takes
        # a while, so it is looked for for two minutes.
        for k in range(12):
            time.sleep(10)
            after = report(f"after tap +{10 * (k + 1)}s", os.path.join(a.out, f"app-{k:02d}.png"), frames)
            seen = {t.lower().strip(".,:") for t, *_ in after} & SETTINGS_WORDS
            if len(seen) >= 2:
                print(f"the Settings app's page: {sorted(seen)}")
                result["opened"] = True
                break
        swipe(s, 0.5, 0.995, 0.5, 0.55)
        for k in range(6):
            time.sleep(10)
            back = report(f"after swipe home +{10 * (k + 1)}s", os.path.join(a.out, f"home-again-{k}.png"), frames)
            if any(t.lower().strip(".,:") == a.tap.lower() for t, *_ in back) and \
                    not ({t.lower().strip(".,:") for t, *_ in back} & SETTINGS_WORDS - {"apple", "search"}):
                result["back"] = True
                break
    print("RESULT " + " ".join(f"{k}={'yes' if v else 'no'}" for k, v in result.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
