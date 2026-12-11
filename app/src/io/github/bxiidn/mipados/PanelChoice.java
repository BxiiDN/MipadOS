// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.content.Context;
import android.util.DisplayMetrics;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * MipadOS's display setting for the iPad: the panel iPadOS is told it has. SCREEN, the default,
 * is this screen's own, upright (on the Xiaomi Pad 6, 1800 x 2880): the whole glass, pixel for
 * pixel (iPadOS lays its Home Screen out there: .github/workflows/ipad-boot.yml's ipad-screen,
 * docs/mipados/testing.md). NATIVE is the iPad mini's (1488 x 2266 at 326 ppi), scaled onto the
 * screen with its shape kept. The panel is written into the root as Caches/idroid/display, which
 * ikernel reads in place of the device's (kernel/identity.cpp); a change takes effect at the
 * next boot. The choice itself is kept beside the root (files/ipad/panel-choice).
 */
final class PanelChoice {
    enum Mode { NATIVE, SCREEN }

    private static final String FILE = "root/System/Library/Caches/idroid/display";
    private static final int NATIVE_W = 1488, NATIVE_H = 2266, NATIVE_PPI = 326;

    private PanelChoice() { }

    private static final String CHOICE = "panel-choice";

    static Mode mode(Context c, File home) {
        try {
            String s = new String(Files.readAllBytes(new File(home, CHOICE).toPath()), StandardCharsets.UTF_8).trim();
            if (s.equals("native")) return Mode.NATIVE;
        } catch (IOException e) {
            // never chosen: the default
        }
        return Mode.SCREEN;
    }

    /**
     * Before a boot: the root's panel file as the choice says (the screen's, unless the iPad
     * mini's was chosen). A root installed after the choice gets it too.
     */
    static void apply(Context c, File home) {
        Mode m = mode(c, home);
        File f = new File(home, FILE);
        if (m == Mode.SCREEN || f.exists()) write(c, home, m);
    }

    /** The panel iPadOS gets: width, height (portrait) and ppi. */
    static int[] panel(Context c, File home) {
        File f = new File(home, FILE);
        if (!f.exists() && mode(c, home) == Mode.SCREEN) {
            // Not written yet (no root): what it will be.
            android.graphics.Point real = PanelTurn.naturalSize(c);
            if (real.x > 0 && real.y > 0) {
                android.util.DisplayMetrics dm = c.getResources().getDisplayMetrics();
                int ppi = Math.round((dm.xdpi + dm.ydpi) / 2);
                return new int[] {Math.min(real.x, real.y) & ~1, Math.max(real.x, real.y) & ~1,
                        ppi < 100 || ppi > 600 ? NATIVE_PPI : ppi};
            }
        }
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

    /** Keeps a choice and writes its panel into the root. */
    static boolean set(Context c, File home, Mode m) {
        try {
            Files.write(new File(home, CHOICE).toPath(), (m == Mode.NATIVE ? "native" : "screen").getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            android.util.Log.w("MipadOS", "cannot keep the display choice", e);
        }
        return write(c, home, m);
    }

    /** The root's panel file for a mode; NATIVE removes it. Even sizes, as framebuffers want. */
    private static boolean write(Context c, File home, Mode m) {
        File f = new File(home, FILE);
        try {
            if (m == Mode.NATIVE) {
                Files.deleteIfExists(f.toPath());
                return true;
            }
            if (!new File(home, "root/System/Library/Caches/idroid").isDirectory()) return false;  // no root yet
            DisplayMetrics dm = c.getResources().getDisplayMetrics();
            android.graphics.Point real = PanelTurn.naturalSize(c);  // the whole glass, bars included
            int a = Math.min(real.x, real.y) & ~1, b = Math.max(real.x, real.y) & ~1;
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
