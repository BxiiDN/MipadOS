// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.content.Context;
import android.graphics.Point;
import android.view.Display;
import android.view.Surface;
import android.view.WindowManager;

/**
 * MipadOS: how iPadOS's panel lies on this screen's glass. An iPad's panel is upright (portrait,
 * 1800 x 2880 here); the Xiaomi Pad 6's glass is landscape in its natural orientation (2880 x
 * 1800). The panel is fixed to the glass a quarter turn clockwise: its top along the glass's right
 * edge (in the natural orientation). iPadOS turns its own picture as the tablet is held — it is
 * told how by the motion sensors, whose axes are turned the same way here — so Android's window
 * needs no rotation of its own, and where Android does rotate it, the turn of the window is
 * taken back (displayRotation).
 *
 * A turn q (0..3) of the panel in a view: q = 1 puts the panel's top along the view's right edge.
 * For a point of the panel (u, v), 0..1 from its top left:
 *   q0 (u, v)   q1 (1 - v, u)   q2 (1 - u, 1 - v)   q3 (v, 1 - u)
 * Display.getRotation's ROTATION_90 is the graphics turned a quarter clockwise, the device a quarter
 * counter-clockwise: the view's top is then along the natural glass's right edge, the glass is the
 * view turned by q1, and a panel at turn t on the glass is at turn t - r in the view.
 */
final class PanelTurn {
    private PanelTurn() { }

    /** The panel's turn on the glass: a quarter where an upright panel meets landscape glass. */
    static int onGlass(Context c, int panelWidth, int panelHeight) {
        if (panelWidth <= 0 || panelHeight <= 0 || panelWidth >= panelHeight) return 0;
        Point natural = naturalSize(c);
        return natural.x > natural.y ? 1 : 0;
    }

    /** The panel's turn in a window shown at the display's present rotation. */
    static int inView(Context c, int panelWidth, int panelHeight) {
        return (onGlass(c, panelWidth, panelHeight) - displayRotation(c)) & 3;
    }

    static int displayRotation(Context c) {
        Display d = display(c);
        if (d == null) return 0;
        switch (d.getRotation()) {
            case Surface.ROTATION_90: return 1;
            case Surface.ROTATION_180: return 2;
            case Surface.ROTATION_270: return 3;
            default: return 0;
        }
    }

    /** The screen's size in pixels in its natural orientation. */
    static Point naturalSize(Context c) {
        Point p = new Point();
        Display d = display(c);
        if (d == null) return p;
        d.getRealSize(p);
        if ((displayRotation(c) & 1) == 1) p.set(p.y, p.x);
        return p;
    }

    @SuppressWarnings("deprecation")
    private static Display display(Context c) {
        WindowManager wm = (WindowManager) c.getSystemService(Context.WINDOW_SERVICE);
        return wm != null ? wm.getDefaultDisplay() : null;
    }

    /** A point of the panel (u, v) where it shows in a view at turn q, both 0..1. */
    static void toView(int q, float u, float v, float[] out) {
        switch (q & 3) {
            case 1: out[0] = 1 - v; out[1] = u; break;
            case 2: out[0] = 1 - u; out[1] = 1 - v; break;
            case 3: out[0] = v; out[1] = 1 - u; break;
            default: out[0] = u; out[1] = v; break;
        }
    }

    /** The panel's point (u, v) under a view's point (x, y), both 0..1: toView's inverse. */
    static void toPanel(int q, float x, float y, float[] out) {
        toView((4 - (q & 3)) & 3, x, y, out);
    }

    /**
     * A sensor's vector (x, y, z in Android's axes of the glass's natural orientation) in the
     * panel's axes: the panel turned t quarters clockwise on the glass has its +y (up) along the
     * glass's +x where t = 1. Each quarter: (x, y) -> (-y, x).
     */
    static void vector(int t, float[] xyz, int at) {
        for (int i = 0; i < (t & 3); ++i) {
            float x = xyz[at], y = xyz[at + 1];
            xyz[at] = -y;
            xyz[at + 1] = x;
        }
    }

    /**
     * An attitude quaternion (x, y, z, w at `at`) of the glass's axes, made the panel's: composed
     * with a turn of -90 degrees about z for each quarter (the panel's axes in the glass's).
     */
    static void attitude(int t, float[] q, int at) {
        final float h = (float) Math.sqrt(0.5);
        for (int i = 0; i < (t & 3); ++i) {
            float x = q[at], y = q[at + 1], z = q[at + 2], w = q[at + 3];
            // (w, x, y, z) * (h, 0, 0, -h)
            float nw = h * (w + z), nx = h * (x - y), ny = h * (x + y), nz = h * (z - w);
            q[at] = nx;
            q[at + 1] = ny;
            q[at + 2] = nz;
            q[at + 3] = nw;
        }
    }
}
