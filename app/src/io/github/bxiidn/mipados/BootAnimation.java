// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;

/**
 * What the panel shows while iPadOS is not there yet, and MipadOS's own picture (the launcher
 * icon is the same drawing, tools/gen_logo.py): a tablet's outline, 16:10 as the Xiaomi Pad 6's
 * panel is, held sideways, and two windows side by side in it, as iPadOS puts two apps. The
 * outline draws itself, the left window rises into place, then the right one; afterwards the
 * left window breathes a little while the system starts.
 *
 * Drawn in its own units: the outline is WIDTH wide, its middle at the origin, y grows
 * downwards. The picture is a function of the time alone.
 */
final class BootAnimation {
    /** Seconds after which the picture is whole; from then on it only idles. */
    static final float INTRO = 2.6f;
    /** The outline's width and how far the picture reaches above and below the origin. */
    static final float WIDTH = 232, TOP = -72.5f, BOTTOM = 72.5f;

    private static final int WHITE = 0xFFF5F5F7, BLUE = 0xFF2F7BFF;
    private static final float HALF_W = WIDTH / 2, HALF_H = BOTTOM, CORNER = 26, LINE = 18;
    // The two windows, inside the outline's line: left (blue) and right (white).
    private static final float PANE_TOP = -48, PANE_BOTTOM = 48, PANE_CORNER = 10;
    private static final float LEFT_FROM = -90, LEFT_TO = -16, RIGHT_FROM = -2, RIGHT_TO = 90;
    // The story, in seconds.
    private static final float FRAME_IN = 0.7f;
    private static final float LEFT_IN = 0.55f, LEFT_DONE = 1.35f;
    private static final float RIGHT_IN = 0.95f, RIGHT_DONE = 1.85f;
    private static final float BREATH = 2.8f;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();

    BootAnimation() {
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(LINE);
        stroke.setStrokeCap(Paint.Cap.ROUND);
        stroke.setStrokeJoin(Paint.Join.ROUND);
    }

    /** Draws the picture at `t` seconds, its origin at (cx, cy), `unit` pixels to a unit. */
    void draw(Canvas c, float cx, float cy, float unit, float t) {
        c.save();
        c.translate(cx, cy);
        c.scale(unit, unit);
        float in = cubicOut(seg(t, 0, FRAME_IN));
        float grow = 0.92f + 0.08f * in;
        c.scale(grow, grow);
        stroke.setColor(WHITE);
        stroke.setAlpha((int) (255 * in));
        r.set(-HALF_W + LINE / 2, -HALF_H + LINE / 2, HALF_W - LINE / 2, HALF_H - LINE / 2);
        c.drawRoundRect(r, CORNER, CORNER, stroke);

        float breath = t < INTRO ? 0 : 0.5f - 0.5f * (float) Math.cos(2 * Math.PI * (t - INTRO) / BREATH);
        pane(c, LEFT_FROM, LEFT_TO, BLUE, seg(t, LEFT_IN, LEFT_DONE), 1 - 0.2f * breath);
        pane(c, RIGHT_FROM, RIGHT_TO, WHITE, seg(t, RIGHT_IN, RIGHT_DONE), 0.92f);
        c.restore();
    }

    /** A window rising into place from below as `u` goes from 0 to 1. */
    private void pane(Canvas c, float left, float right, int color, float u, float opacity) {
        if (u <= 0) return;
        float k = backOut(u), dy = (1 - k) * 36;
        fill.setColor(color);
        fill.setAlpha((int) (255 * opacity * smooth(Math.min(1, u * 2))));
        r.set(left, PANE_TOP + dy, right, PANE_BOTTOM + dy);
        c.save();
        c.clipRect(-HALF_W + LINE, -HALF_H + LINE, HALF_W - LINE, HALF_H - LINE);
        c.drawRoundRect(r, PANE_CORNER, PANE_CORNER, fill);
        c.restore();
    }

    // ---- arithmetic ----

    private static float seg(float t, float from, float to) {
        return t <= from ? 0 : t >= to ? 1 : (t - from) / (to - from);
    }

    private static float smooth(float u) {
        return u * u * (3 - 2 * u);
    }

    private static float cubicOut(float u) {
        float v = 1 - u;
        return 1 - v * v * v;
    }

    private static float backOut(float u) {
        float s = 1.4f, v = u - 1;
        return 1 + v * v * ((s + 1) * v + s);
    }
}
