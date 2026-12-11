// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.bxiidn.mipados;

import android.app.Activity;
import android.content.Context;
import android.os.Build;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;

/**
 * MipadOS: every page of the app on the whole screen, from the first, as the panel is
 * (MainActivity has its own, which keeps the bars away while iPadOS runs): no status or
 * navigation bar until swiped in, the window under where they were and around a cutout. On a
 * tablet's wide screen a page's content keeps a readable width, in the middle, the rest black
 * (black is the page's own colour), not a letterbox of Android's.
 */
final class Immersive {
    /** The widest a page's content gets, in dp. */
    private static final int MAX_CONTENT_DP = 760;

    private Immersive() { }

    static void apply(Activity a) {
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = a.getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                    ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                    : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            a.getWindow().setAttributes(lp);
        }
        if (Build.VERSION.SDK_INT >= 30) {
            a.getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = a.getWindow().getInsetsController();
            if (c != null) {
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                c.hide(WindowInsets.Type.systemBars());
            }
        } else {
            legacy(a);
        }
    }

    @SuppressWarnings("deprecation")
    private static void legacy(Activity a) {
        a.getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    /** The page's content, as wide as the screen up to MAX_CONTENT_DP, in the middle. */
    static View frame(Context c, View content) {
        FrameLayout f = new FrameLayout(c);
        f.setBackgroundColor(0xFF000000);
        int max = Math.round(MAX_CONTENT_DP * c.getResources().getDisplayMetrics().density);
        int screen = c.getResources().getDisplayMetrics().widthPixels;
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                Math.min(max, screen), FrameLayout.LayoutParams.MATCH_PARENT, Gravity.CENTER_HORIZONTAL);
        f.addView(content, lp);
        return f;
    }
}
