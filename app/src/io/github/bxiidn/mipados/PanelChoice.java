// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.content.Context;
import android.util.DisplayMetrics;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * MipadOS's display setting for the iPad: the panel iPadOS is told it has. NATIVE is the iPad
 * mini's own (1488 x 2266 at 326 ppi), iPadOS's layout as Apple ships it, scaled onto this
 * screen with its shape kept. SCREEN is this screen's shape, upright (on the Xiaomi Pad 6,
 * 1800 x 2880): the whole screen used, at a size Apple never shipped, so SpringBoard's layout
 * there is untested. The choice is written into the root as Caches/idroid/display, which
 * ikernel reads in place of the device's panel (kernel/identity.cpp); it takes effect at the
 * next boot.
 */
final class PanelChoice {
    enum Mode { NATIVE, SCREEN }

    private static final String FILE = "root/System/Library/Caches/idroid/display";
    private static final int NATIVE_W = 1488, NATIVE_H = 2266, NATIVE_PPI = 326;

    private PanelChoice() { }

    static Mode mode(Context c, File home) {
        return new File(home, FILE).exists() ? Mode.SCREEN : Mode.NATIVE;
    }

    /** The panel iPadOS gets: width, height (portrait) and ppi. */
    static int[] panel(Context c, File home) {
        File f = new File(home, FILE);
        int w = NATIVE_W, h = NATIVE_H, ppi = NATIVE_PPI;
        try {
            for (String line : new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8).split("\n")) {
                String[] kv = line.split("=", 2);
                if (kv.length != 2) continue;
                int v = Integer.parseInt(kv[1].trim());
                if (kv[0].equals("panel_width")) w = v;
                else if (kv[0].equals("panel_height")) h = v;
                else if (kv[0].equals("panel_ppi")) ppi = v;
            }
        } catch (IOException | NumberFormatException e) {
            // none chosen: the iPad's own
        }
        return new int[] {w, h, ppi};
    }

    /** Writes the choice; NATIVE removes the file. Even sizes, as framebuffers want. */
    static boolean set(Context c, File home, Mode m) {
        File f = new File(home, FILE);
        try {
            if (m == Mode.NATIVE) {
                Files.deleteIfExists(f.toPath());
                return true;
            }
            DisplayMetrics dm = c.getResources().getDisplayMetrics();
            int a = Math.min(dm.widthPixels, dm.heightPixels) & ~1, b = Math.max(dm.widthPixels, dm.heightPixels) & ~1;
            int ppi = Math.round((dm.xdpi + dm.ydpi) / 2);
            if (ppi < 100 || ppi > 600) ppi = NATIVE_PPI;
            f.getParentFile().mkdirs();
            String text = "panel_width=" + a + "\npanel_height=" + b + "\npanel_ppi=" + ppi + "\n";
            Files.write(f.toPath(), text.getBytes(StandardCharsets.UTF_8));
            return true;
        } catch (IOException e) {
            android.util.Log.w("iDroid", "cannot keep the display setting", e);
            return false;
        }
    }
}
