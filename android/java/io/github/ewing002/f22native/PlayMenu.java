package io.github.ewing002.f22native;

import android.view.Gravity;
import java.io.File;
import org.portui.*;

/** The drop-down menu during the game (the small button at the top right, or Start held on the controller): FPS, the 3D settings, the
 *  sound, the touch buttons. The game stands still behind it and shows every change at once; the game saves the settings itself
 *  (main.cpp nativeSetting), so nothing is written here. */
class PlayMenu extends Ui.Panel {
    private final F22Activity game;
    private boolean edit;

    static PlayMenu open(F22Activity a) {
        File dir = LauncherActivity.gameDir(a);
        Ini ini = new Ini(new File(dir, "f22native.ini"));
        LauncherActivity.Store saved = new LauncherActivity.Store(ini, dir);
        Lang.load(a, ini.str("language", ""));
        java.util.Map<String, Integer> now = new java.util.HashMap<>();
        Ui ui = new Ui(a, new Ui.Store() {
            @Override public int get(String k, int d) { Integer v = now.get(k); return v == null ? saved.get(k, d) : v; }
            @Override public String str(String k, String d) { return ini.str(k, d); }
            @Override public void set(String k, String v) { now.put(k, Integer.parseInt(v)); F22Activity.nativeSetting(k, Integer.parseInt(v)); }
        }, LauncherActivity.ACCENT);
        return new PlayMenu(a, ui);
    }

    private PlayMenu(F22Activity a, Ui ui) {
        super(ui, null);
        game = a;
        LauncherActivity.displaySettings(ui, body, false);
        LauncherActivity.soundSettings(ui, body);
        LauncherActivity.touchSettings(ui, body, false);
        ui.button(body, "Move and resize the buttons", () -> { edit = true; dismiss(); });
        ui.button(body, "Back to the game", this::dismiss);
        ui.button(body, "Quit to the launcher", () -> { dismiss(); a.finish(); });
        place(Gravity.TOP | Gravity.END, ui.dp(390), 0, ui.dp(8));
        setOnDismissListener(d -> { F22Activity.nativeSetting(edit ? "edit" : "menu", edit ? 1 : 0); game.menuClosed(); });
    }

    @Override public void show() {
        super.show();
        scroll.setTranslationY(-scroll.getResources().getDisplayMetrics().heightPixels * 0.4f);      // drops down from the button
        scroll.setAlpha(0);
        scroll.animate().translationY(0).alpha(1).setDuration(160).start();
    }
}
