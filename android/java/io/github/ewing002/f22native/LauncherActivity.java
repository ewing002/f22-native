package io.github.ewing002.f22native;

import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;
import java.util.*;
import org.portui.*;

/** F-22's launcher: what the PC launcher (src/launcher/launcher.cpp) has, as far as it makes sense on a phone. The settings go to
 *  f22native.ini (key=value) and, for the game's own OPTIONS screens, to the "opt" line of f22native.sav, both in the game's folder
 *  (Android/data/io.github.ewing002.f22native/files), where the game reads them. */
public class LauncherActivity extends PortLauncher {
    static final int ACCENT = 0xFFF09628;
    private static final int[] TARGET = {30, 60, 90, 120};
    private static final int REQ_FILES = 101, REQ_FOLDER = 102, REQ_TEX_FILES = 103, REQ_TEX_FOLDER = 104;
    private String bench = "", benchBefore;
    private boolean tuning, busy;

    static File gameDir(android.content.Context c) { File d = c.getExternalFilesDir(null); return d != null ? d : c.getFilesDir(); }
    private File dir() { return gameDir(this); }

    @Override protected File iniFile() { return new File(dir(), "f22native.ini"); }
    @Override protected Ui.Store store(Ini i) { return new Store(i, dir()); }
    @Override protected String title() { return "F-22 Lightning II"; }
    @Override protected String subtitle() { return "1996 - native Android port"; }
    @Override protected int accent() { return ACCENT; }
    @Override protected Intent game(String... args) { return new Intent(this, F22Activity.class).putExtra("args", args); }
    @Override protected boolean ready() { return !busy && GameImport.validRes(new File(dir(), GameImport.RES)) && new File(dir(), GameImport.EXE).isFile(); }
    @Override protected String status() {
        if (busy) return Ui.t("Importing the game's files ...");
        if (!ready()) return Ui.t("The game's files are missing: import them on the Game files page");
        return Ui.t("Ready to play") + (bench.isEmpty() ? "" : "\n\n" + Ui.t("Last benchmark") + ":\n" + bench);
    }
    @Override protected void onCreate(android.os.Bundle b) {
        super.onCreate(b);
        ini.set("syslang", Locale.getDefault().getLanguage());   // the game's "system language"
    }

    /** f22native.ini, but the settings of the game's own OPTIONS screens are the "opt" line of f22native.sav */
    static final class Store implements Ui.Store {
        static final String[] OPT = {"sfx", "music", "texdist", "sky", "joy", "fullscreen", "geffects", "hdtex"};
        static final int[] OPT_DEF = {100, 80, 100, 1, 1, 0, 1, 0};
        final Ini ini;
        final File sav;
        Store(Ini i, File dir) { ini = i; sav = new File(dir, "f22native.sav"); }
        static int slot(String k) { for (int i = 0; i < OPT.length; i++) if (OPT[i].equals(k)) return i; return -1; }
        int[] opt() {
            int[] o = OPT_DEF.clone();
            for (String l : Files.read(sav).split("\n")) {
                if (!l.startsWith("opt ")) continue;
                String[] v = l.trim().split(" +");
                for (int i = 1; i < v.length && i <= o.length; i++) try { o[i - 1] = Integer.parseInt(v[i]); } catch (NumberFormatException ignored) { }
            }
            return o;
        }
        void opt(int[] o) {
            StringBuilder s = new StringBuilder("opt");
            for (int v : o) s.append(' ').append(v);
            StringBuilder all = new StringBuilder();
            boolean put = false;
            for (String l : Files.read(sav).split("\n")) {
                if (l.trim().isEmpty()) continue;
                if (l.startsWith("opt ")) { all.append(s).append('\n'); put = true; } else all.append(l).append('\n');
            }
            if (!put) all.append(s).append('\n');
            Files.write(sav, all.toString().getBytes(java.nio.charset.StandardCharsets.ISO_8859_1));
        }
        @Override public int get(String k, int def) { int i = slot(k); return i < 0 ? ini.get(k, def) : opt()[i]; }
        @Override public String str(String k, String def) { return ini.str(k, def); }
        @Override public void set(String k, String v) {
            int i = slot(k);
            if (i < 0) { ini.set(k, v); return; }
            int[] o = opt();
            try { o[i] = Integer.parseInt(v); } catch (NumberFormatException e) { return; }
            opt(o);
        }
    }

    @Override protected void settings() {
        bench = lastBench();
        LinearLayout d = page("Display");
        ui.list(d, "Resolution", "The 3D picture is drawn this high and scaled to the screen: lower is faster and cooler.",
            new String[]{"Screen", "1080", "900", "720", "540"}, () -> { int h = ui.get("height", 1080); return h == 0 ? 0 : h >= 1080 ? 1 : h >= 900 ? 2 : h >= 720 ? 3 : 4; },
            i -> ui.set("height", new int[]{0, 1080, 900, 720, 540}[i]));
        displaySettings(ui, d, true);

        LinearLayout s = page("Sound");
        soundSettings(ui, s);

        LinearLayout t = page("Touch controls");
        touchSettings(ui, t, true);
        ui.toggle(t, "Stick up: climb", "Off: as on a joystick, pushing the stick forward puts the nose down.", "touch_invert", 0, null);
        ui.button(t, "Move and resize the buttons", () -> start("--touch-edit"));

        LinearLayout c = page("Controller");
        TextView who = ui.note(c, "");
        ui.watch(() -> { String n = Ui.controllerName(); who.setText(n.isEmpty() ? Ui.t("No game controller found (it can be connected at any time)") : Ui.t("Connected") + ": " + n); });
        Bindings bind = new Bindings(new File(dir(), "f22input.ini"));
        ui.toggle(c, "Use the game controller", null, "pad_on", 1, null);
        ui.watch(() -> bind.enabled(ui.get("pad_on", 1) != 0));
        ui.slider(c, "Dead zone", "The part around the middle where the sticks do nothing.", "pad_dead", 24, 0, 50, 2, "%", null);
        ui.watch(() -> bind.deadzone(ui.get("pad_dead", 24)));
        ui.note(c, "Tap an action, then press the controller button. The in-game menu: hold Start.");
        for (int a = 0; a < Bindings.ACTIONS.length; a++) bind.row(ui, c, a);
        ui.button(c, "Default buttons", () -> { bind.defaults(); rebuild(); });

        LinearLayout g = page("Game");
        gameSettings(ui, g);
        autostartSettings(g);
        String[] fps = new String[TARGET.length];
        for (int i = 0; i < fps.length; i++) fps[i] = TARGET[i] + " FPS";
        ui.list(g, "Target FPS", "What the button below aims at.", fps,
            () -> { for (int i = 0; i < TARGET.length; i++) if (TARGET[i] == ui.get("targetfps", 60)) return i; return 1; }, i -> ui.set("targetfps", TARGET[i]));
        ui.button(g, "Tune the settings to it", () -> { tuning = true; new File(dir(), "tune.txt").delete(); start("--tune", "" + ui.get("targetfps", 60)); });
        ui.button(g, "Run benchmark", () -> { benchBefore = lastBench() + size(); start("--benchmark"); });
        commonButtons(g);
        resetButton(g);
        ui.button(g, "Export the textures", () -> start("--dumptex"));
        ui.note(g, "They go to Android/data/io.github.ewing002.f22native/files/textures as PNG files; edited ones are loaded from there.");

        languageSettings(page("Language"));

        LinearLayout f = page("Game files");
        TextView have = ui.note(f, "");
        ui.watch(() -> have.setText(Ui.t(ready() ? (new File(dir(), "video").isDirectory() ? "F22.EXE and RESOURCE.RES are here. The videos are here too."
                : "F22.EXE and RESOURCE.RES are here. No videos (optional): they are on the CD.")
            : "F22.EXE and RESOURCE.RES are not here yet. Import them from your CD, its image or your installed game.")));
        ui.button(f, "Import from a CD image, zip or files", () -> pick(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE)
            .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true), REQ_FILES));
        ui.button(f, "Import from a folder", () -> pick(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQ_FOLDER));
        ui.note(f, "The CD's image (.iso, .bin), a .zip, or RESOURCE.RES and F22.EXE. The CD alone is enough, its videos come too.");
        ui.button(f, "Import textures (HD)", () -> ui.choose("Import textures (HD)", new String[]{Ui.t("PNG files or a .zip"), Ui.t("A folder of PNG files")}, -1,
            i -> pick(i == 0 ? new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
                : new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), i == 0 ? REQ_TEX_FILES : REQ_TEX_FOLDER)));
        ui.note(f, "Nothing of the game is included; your own files are only read.");
    }

    // ---- shared with the menu in the game (PlayMenu)
    static void displaySettings(Ui ui, LinearLayout d, boolean hints) {
        ui.toggle(d, "Show FPS", hints ? "Frames per second in the corner." : null, "fps", 0, null);
        ui.slider(d, "Terrain detail distance", hints ? "As far as the terrain is drawn in detail (the game's OPTIONS screen)." : null, "texdist", 100, 0, 100, 5, "%", null);
        ui.choice(d, "Sky", hints ? "High: the textured sky of the original." : null, "sky", 1, new String[]{"Low", "High"}, new int[]{0, 1}, null);
        ui.toggle(d, "HD textures", hints ? "Addition: the textures smoothed to twice their size, or your own ones from the textures folder." : null, "hdtex", 0, null);
        ui.toggle(d, "Shadows of the aircraft", hints ? "Addition: the models cast a shadow on the ground." : null, "shadows", 1, null);
        ui.toggle(d, "Soft edge of the sun", hints ? "Addition: the sun's hard palette edge is faded." : null, "sunsoft", 1, null);
        ui.toggle(d, "Blackout and redout", hints ? "Addition: the picture darkens or reddens under high G." : null, "geffects", 1, null);
        if (hints) ui.note(d, "Picture filters (scanlines, CRT) are for the 2D games; this one is drawn in 3D at the screen's resolution.");
    }
    static void soundSettings(Ui ui, LinearLayout s) {
        ui.slider(s, "Sound effects", null, "sfx", 100, 0, 100, 5, "%", null);
        ui.slider(s, "Music", "The original's MIDI music is not played on Android (no MIDI synthesizer).", "music", 80, 0, 100, 5, "%", null);
    }
    static void touchSettings(Ui ui, LinearLayout t, boolean hints) {
        ui.choice(t, "Touch buttons", hints ? "Automatic: they disappear while a controller is used. Off: only the small menu button stays." : null,
            "touchshow", 1, new String[]{"Off", "Automatic", "Always"}, new int[]{0, 1, 2}, null);
        ui.slider(t, "Visibility of the buttons", null, "touchalpha", 100, 20, 100, 5, "%", () -> ui.get("touchshow", 1) != 0);
    }
    static void gameSettings(Ui ui, LinearLayout g) {
        ui.toggle(g, "Original AI scripts", "On: the enemy and the wingmen fly by the original game's own scripts. Off: the port's simpler AI.", "aivm", 1, null);
        ui.toggle(g, "Intro videos", "The videos before the main menu (when they are imported).", "intro", 1, null);
        ui.toggle(g, "Cheat: invulnerable", "Addition: the own aircraft takes no damage.", "cheat", 0, null);
        ui.toggle(g, "ILS landing aid", "Addition: localizer and glide slope bars on the HUD with the gear down.", "ils", 1, null);
        ui.toggle(g, "Message log on the top display", "Addition: the cockpit's top display repeats the messages.", "msglog", 1, null);
        ui.toggle(g, "Steer on the ground with the stick", "Addition: while taxiing the stick turns the nose wheel too.", "taxisteer", 1, null);
    }

    @Override protected void original() {
        String[] k = {"fps", "shadows", "sunsoft", "ils", "msglog", "taxisteer", "hudkeys", "cheat", "hdtex", "geffects", "aivm"};
        int[] v = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        for (int i = 0; i < k.length; i++) ui.set(k[i], v[i]);
    }
    @Override protected void reset() {
        ini.reset("language", "syslang");
        ((Store) ui.store).opt(Store.OPT_DEF.clone());
        new Bindings(new File(dir(), "f22input.ini")).defaults();
        new File(dir(), "touch.ini").delete();
    }

    // ---- importing (in the background)
    private void pick(Intent in, int req) {
        if (busy) return;
        try { startActivityForResult(in, req); } catch (ActivityNotFoundException e) { ui.ask(title(), e.toString(), null, null); }
    }
    @Override protected void onActivityResult(int req, int res, Intent in) {
        if (req < REQ_FILES) { super.onActivityResult(req, res, in); return; }
        if (res != RESULT_OK || in == null || (in.getData() == null && in.getClipData() == null)) return;
        boolean folder = req == REQ_FOLDER || req == REQ_TEX_FOLDER, tex = req >= REQ_TEX_FILES;
        List<Uri> l = new ArrayList<>();
        if (in.getClipData() != null) for (int i = 0; i < in.getClipData().getItemCount(); i++) l.add(in.getClipData().getItemAt(i).getUri());
        else l.add(in.getData());
        busy = true;
        ui.changed();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        new Thread(() -> {
            String m;
            GameImport g = new GameImport(this, dir(), tex, what -> runOnUiThread(() -> setTitle(what)));
            try { m = folder ? g.folder(l.get(0)) : g.files(l); } catch (IOException | RuntimeException e) { m = e.toString(); }
            if (m.isEmpty() && tex) ui.store.set("hdtex", "1");
            final String msg = m.isEmpty() ? (tex ? "The textures were imported; they are used from the next start" : g.videos > 0 ? "The game's files were imported. The videos too." : "The game's files were imported.") : m;
            final boolean ok = m.isEmpty();
            runOnUiThread(() -> {
                busy = false;
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                if (isFinishing()) return;
                if (ok && !tex) rebuild(); else ui.changed();
                ui.ask("Game files", msg, null, null);
            });
        }).start();
    }

    // ---- benchmark and tuning: the game writes benchmark.txt / tune.txt
    private String lastBench() { String[] l = Files.read(new File(dir(), "benchmark.txt")).trim().split("\n"); return l[l.length - 1].trim(); }
    private long size() { return new File(dir(), "benchmark.txt").length(); }
    @Override protected void back() {
        if (tuning) {
            tuning = false;
            String[] r = Files.read(new File(dir(), "tune.txt")).trim().split(" ");
            if (r.length < 7) { ui.ask("Tune the settings to it", "The benchmark was stopped before its end.", null, null); return; }
            ui.ask("Tune the settings to it", Ui.t(r[0].equals("1") ? "Set" : "The target cannot be reached; the fastest is set") + ": " + Ui.t("HD textures") + " " + Ui.t(r[2].equals("1") ? "on" : "off")
                + ", " + Ui.t("terrain detail") + " " + r[3] + "%, " + Ui.t("sky") + " " + Ui.t(r[4].equals("1") ? "High" : "Low") + ", " + Ui.t("shadows") + " "
                + Ui.t(r[5].equals("1") ? "on" : "off") + " (" + r[6] + " FPS)", null, null);
            return;
        }
        if (benchBefore == null) return;
        boolean done = !benchBefore.equals(lastBench() + size());
        benchBefore = null;
        ui.ask("Run benchmark", done ? lastBench() : "The benchmark was stopped before its end.", null, null);
    }

    /** The game controller buttons of the actions: the [gamepad] section of f22input.ini (src/input.h), which the game reads. */
    static final class Bindings {
        static final String[] ACTIONS = {"fire", "brake", "weapon", "target_air", "target_air_prev", "target_air_nearest", "target_ground_next", "target_ground_nearest",
            "countermeasures", "gear", "flaps", "radar", "autopilot", "autolevel", "throttle_up", "throttle_down", "view_toggle", "pause", "goals", "end_mission", "eject"};
        static final String[] LABELS = {"Fire (hold)", "Wheel brake (hold)", "Next weapon", "Next air target", "Previous air target (Shift+Tab)", "Nearest air target",
            "Next ground target", "Nearest ground target / restart", "Flares / chaff", "Landing gear", "Flaps", "Radar on / off", "Autopilot", "Autolevel",
            "Throttle up one step (repeats)", "Throttle down one step (repeats)", "Cockpit / external view", "Pause", "Mission goals", "End mission (Esc)", "Eject (Ctrl+J)"};
        static final String[] DEFAULT = {"RT", "LT", "A", "X", "DPAD_LEFT", "RS", "", "", "B", "LB", "RB", "DPAD_RIGHT", "", "LS", "DPAD_UP", "DPAD_DOWN", "Y", "START", "", "BACK", ""};
        static final String[] SHOWN = {"A", "B", "X", "Y", "LB", "RB", "Back", "Start", "L3", "R3", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "LT", "RT"};
        static final String[] NAME = {"A", "B", "X", "Y", "LB", "RB", "BACK", "START", "LS", "RS", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "LT", "RT"};
        final File file;
        Bindings(File f) { file = f; }

        private List<String> lines() { return new ArrayList<>(Arrays.asList(Files.read(file).replace("\r", "").split("\n"))); }
        String get(String sec, String key, String def) {
            boolean in = false;
            for (String l : lines()) {
                String t = l.trim();
                if (t.startsWith("[")) { in = t.equalsIgnoreCase("[" + sec + "]"); continue; }
                if (in && t.startsWith(key + "=")) return t.substring(key.length() + 1).trim();
            }
            return def;
        }
        void set(String sec, String key, String v) {
            List<String> l = lines();
            int at = -1, end = -1;
            boolean in = false;
            for (int i = 0; i < l.size(); i++) {
                String t = l.get(i).trim();
                if (t.startsWith("[")) { if (in) { end = i; break; } in = t.equalsIgnoreCase("[" + sec + "]"); if (in) end = l.size(); continue; }
                if (in && t.startsWith(key + "=")) { at = i; break; }
            }
            if (at >= 0) l.set(at, key + "=" + v);
            else if (end >= 0) l.add(end, key + "=" + v);
            else { l.add("[" + sec + "]"); l.add(key + "=" + v); }
            StringBuilder s = new StringBuilder();
            for (String x : l) if (!x.isEmpty() || s.length() > 0) s.append(x).append('\n');
            Files.write(file, s.toString().getBytes(java.nio.charset.StandardCharsets.ISO_8859_1));
        }
        String pad(int a) { return get("gamepad", ACTIONS[a], DEFAULT[a]); }
        void enabled(boolean on) { if (!get("gamepad", "enabled", "1").equals(on ? "1" : "0")) set("gamepad", "enabled", on ? "1" : "0"); }
        void deadzone(int v) { if (!get("gamepad", "deadzone", "24").equals("" + v)) set("gamepad", "deadzone", "" + v); }
        void defaults() { for (int a = 0; a < ACTIONS.length; a++) set("gamepad", ACTIONS[a], DEFAULT[a]); }
        static String shown(String n) { for (int i = 0; i < NAME.length; i++) if (NAME[i].equalsIgnoreCase(n)) return SHOWN[i]; return "-"; }
        static int bit(int keyCode) {
            switch (keyCode) {
                case KeyEvent.KEYCODE_BUTTON_A: return 0; case KeyEvent.KEYCODE_BUTTON_B: return 1; case KeyEvent.KEYCODE_BUTTON_X: return 2;
                case KeyEvent.KEYCODE_BUTTON_Y: return 3; case KeyEvent.KEYCODE_BUTTON_L1: return 4; case KeyEvent.KEYCODE_BUTTON_R1: return 5;
                case KeyEvent.KEYCODE_BUTTON_SELECT: return 6; case KeyEvent.KEYCODE_BUTTON_START: return 7; case KeyEvent.KEYCODE_BUTTON_THUMBL: return 8;
                case KeyEvent.KEYCODE_BUTTON_THUMBR: return 9; case KeyEvent.KEYCODE_DPAD_UP: return 10; case KeyEvent.KEYCODE_DPAD_DOWN: return 11;
                case KeyEvent.KEYCODE_DPAD_LEFT: return 12; case KeyEvent.KEYCODE_DPAD_RIGHT: return 13; case KeyEvent.KEYCODE_BUTTON_L2: return 14;
                case KeyEvent.KEYCODE_BUTTON_R2: return 15;
            }
            return -1;
        }
        /** one action: its name and its button; a tap waits for the button (B / Back without a controller: cancel) */
        void row(Ui ui, LinearLayout l, int a) {
            TextView b = ui.button(l, "", null);
            Runnable show = () -> b.setText(Ui.t(LABELS[a]) + ":  " + Ui.t(shown(pad(a))));
            show.run();
            b.setOnClickListener(v -> {
                Ui.Panel p = new Ui.Panel(ui, Ui.t(LABELS[a])) {
                    boolean armed;
                    void got(int k) {
                        if (!isShowing()) return;
                        dismiss();
                        for (int o = 0; o < ACTIONS.length; o++) if (o != a && pad(o).equalsIgnoreCase(NAME[k])) set("gamepad", ACTIONS[o], "");   // a button does one thing
                        set("gamepad", ACTIONS[a], NAME[k]);
                        show.run();
                    }
                    @Override public boolean dispatchKeyEvent(KeyEvent e) {
                        boolean pad = (e.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (e.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
                        int k = bit(e.getKeyCode());
                        if (!pad || k < 0) return super.dispatchKeyEvent(e);        // the touch screen / keyboard: the buttons of the panel
                        if (e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0) armed = true;     // not the press that opened this
                        if (e.getAction() == KeyEvent.ACTION_UP && armed) got(k);
                        return true;
                    }
                    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
                        float hx = e.getAxisValue(MotionEvent.AXIS_HAT_X), hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
                        if (Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)) > 0.6f) got(14);
                        else if (Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)) > 0.6f) got(15);
                        else if (hy < -0.5f) got(10); else if (hy > 0.5f) got(11); else if (hx < -0.5f) got(12); else if (hx > 0.5f) got(13);
                        return true;
                    }
                };
                ui.note(p.body, Ui.t("Press the controller button. Esc leaves it as it was."));
                ui.button(p.body, Ui.t("No button"), () -> { set("gamepad", ACTIONS[a], ""); show.run(); p.dismiss(); });
                ui.button(p.body, Ui.t("Cancel"), p::dismiss);
                p.show();
            });
        }
    }
}
