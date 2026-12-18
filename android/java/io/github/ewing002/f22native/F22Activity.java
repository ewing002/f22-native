package io.github.ewing002.f22native;

import android.app.NativeActivity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/** The game (android_main.cpp) in immersive full screen. It runs in a process of its own, which ends with it, so that every start is a
 *  clean one. The launcher's options (--benchmark, --tune, --touch-edit, --dumptex) come in the intent's "args". */
public class F22Activity extends NativeActivity {
    static { System.loadLibrary("f22native"); }                  // the same library NativeActivity runs: its JNI functions become visible
    private PlayMenu menu;

    static native void nativeSetting(String key, int value);      // android_main.cpp -> main.cpp portSetting()

    /** for android_main.cpp: the launcher's options */
    public String[] args() { String[] a = getIntent().getStringArrayExtra("args"); return a == null ? new String[0] : a; }

    private void immersive() {
        final View d = getWindow().getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = d.getWindowInsetsController();
            if (c != null) {
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                c.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
            }
        }
        d.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        immersive();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            immersive();
            getWindow().getDecorView().postDelayed(this::immersive, 500);
        }
    }

    /** Called from the game's thread: the small button at the top right, or Start held on the controller. */
    public void openMenu() {
        runOnUiThread(() -> {
            if (isFinishing() || menu != null) return;
            nativeSetting("menu", 1);
            menu = PlayMenu.open(this);
            menu.show();
        });
    }
    void menuClosed() { menu = null; }

    /** Text for the game's picture (FPS, messages, button labels) in the system's typeface, Roboto: {width, height, coverage 0..255 ...}.
     *  Called from the game's thread. */
    public int[] renderText(String s, int size, boolean bold) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        p.setTypeface(Typeface.create("sans-serif", bold ? Typeface.BOLD : Typeface.NORMAL));
        p.setTextSize(size);
        p.setColor(0xFFFFFFFF);
        Paint.FontMetrics m = p.getFontMetrics();
        int w = (int) Math.ceil(p.measureText(s)) + 4, h = (int) Math.ceil(m.descent - m.ascent) + 2;
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        new Canvas(b).drawText(s, 2, 1 - m.ascent, p);
        int[] r = new int[2 + w * h];
        r[0] = w; r[1] = h;
        b.getPixels(r, 2, w, 0, 0, w, h);
        b.recycle();
        return r;
    }

    @Override protected void onDestroy() {
        if (menu != null) menu.dismiss();
        super.onDestroy();
        System.exit(0);     // the next start begins with a clean native state
    }
}
