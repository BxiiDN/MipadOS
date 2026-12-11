# SPDX-License-Identifier: GPL-3.0-or-later

# /// script
# requires-python = ">=3.11"
# ///
"""Writes MipadOS's picture, a tablet's 16:10 outline held sideways with two windows side
by side in it (iPadOS's split view), in the forms it is used in:

  app/res/drawable/ic_launcher_foreground.xml   the launcher icon, in its colours
  app/res/drawable/ic_launcher_monochrome.xml   one colour for themed icons
  assets/mipados-logo.svg                       the same picture for the web

The shapes are those app/src/io/github/bxiidn/mipados/BootAnimation.java ends on, in its
units (the outline 232 wide, its middle at the origin); change them there and here together.

usage: python3 tools/gen_logo.py      (from anywhere; writes into the repository)
"""
import os

WHITE, BLUE, GRAPHITE = "#F5F5F7", "#2F7BFF", "#1C1C1E"
HALF_W, HALF_H, CORNER, LINE = 116, 72.5, 26, 18
PANE_TOP, PANE_BOTTOM, PANE_CORNER = -48, 48, 10
LEFT, RIGHT = (-90, -16), (-2, 90)
ICON_SCALE = 56 / 232  # 56 dp of the icon's 108, inside its 66 dp safe circle

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def rrect(x0, y0, x1, y1, r):
    """A rounded rectangle as path data."""
    def n(v):
        return f"{v:g}"
    return (f"M{n(x0 + r)},{n(y0)}L{n(x1 - r)},{n(y0)}A{n(r)},{n(r)} 0 0 1 {n(x1)},{n(y0 + r)}"
            f"L{n(x1)},{n(y1 - r)}A{n(r)},{n(r)} 0 0 1 {n(x1 - r)},{n(y1)}"
            f"L{n(x0 + r)},{n(y1)}A{n(r)},{n(r)} 0 0 1 {n(x0)},{n(y1 - r)}"
            f"L{n(x0)},{n(y0 + r)}A{n(r)},{n(r)} 0 0 1 {n(x0 + r)},{n(y0)}Z")


OUTLINE = rrect(-HALF_W + LINE / 2, -HALF_H + LINE / 2, HALF_W - LINE / 2, HALF_H - LINE / 2, CORNER)
LEFT_PANE = rrect(LEFT[0], PANE_TOP, LEFT[1], PANE_BOTTOM, PANE_CORNER)
RIGHT_PANE = rrect(RIGHT[0], PANE_TOP, RIGHT[1], PANE_BOTTOM, PANE_CORNER)


def vector(paths, comment):
    body = "\n".join(f"        {p}" for p in paths)
    return f"""<?xml version="1.0" encoding="utf-8"?>
<!-- Written by tools/gen_logo.py: {comment} -->
<vector xmlns:android="http://schemas.android.com/apk/res/android"
    android:width="108dp"
    android:height="108dp"
    android:viewportWidth="108"
    android:viewportHeight="108">
    <group
        android:translateX="54"
        android:translateY="54"
        android:scaleX="{ICON_SCALE:.4f}"
        android:scaleY="{ICON_SCALE:.4f}">
{body}
    </group>
</vector>
"""


def write(rel, text):
    with open(os.path.join(ROOT, rel), "w") as f:
        f.write(text)
    print("wrote", rel)


def main():
    write("app/res/drawable/ic_launcher_foreground.xml", vector([
        f'<path android:strokeColor="{WHITE}" android:strokeWidth="{LINE}" android:strokeLineJoin="round" android:pathData="{OUTLINE}" />',
        f'<path android:fillColor="{BLUE}" android:pathData="{LEFT_PANE}" />',
        f'<path android:fillColor="{WHITE}" android:fillAlpha="0.92" android:pathData="{RIGHT_PANE}" />',
    ], "the picture the boot animation ends on, in its colours."))
    write("app/res/drawable/ic_launcher_monochrome.xml", vector([
        f'<path android:strokeColor="#FFFFFF" android:strokeWidth="{LINE}" android:strokeLineJoin="round" android:pathData="{OUTLINE}" />',
        f'<path android:fillColor="#FFFFFF" android:pathData="{LEFT_PANE}" />',
        f'<path android:fillColor="#FFFFFF" android:fillAlpha="0.55" android:pathData="{RIGHT_PANE}" />',
    ], "one colour for themed icons."))
    s = 512 / 300
    write("assets/mipados-logo.svg", f"""<?xml version="1.0" encoding="UTF-8"?>
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Written by tools/gen_logo.py: MipadOS's picture. -->
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">
  <rect width="512" height="512" rx="112" fill="{GRAPHITE}"/>
  <g transform="translate(256 256) scale({s:.4f})">
    <path d="{OUTLINE}" fill="none" stroke="{WHITE}" stroke-width="{LINE}" stroke-linejoin="round"/>
    <path d="{LEFT_PANE}" fill="{BLUE}"/>
    <path d="{RIGHT_PANE}" fill="{WHITE}" fill-opacity="0.92"/>
  </g>
</svg>
""")


if __name__ == "__main__":
    main()
