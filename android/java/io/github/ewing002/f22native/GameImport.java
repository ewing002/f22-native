package io.github.ewing002.f22native;

import android.content.Context;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.provider.OpenableColumns;
import java.io.*;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** The game's files from the player's own copy, with no other program: the installed game's folder, the CD (a folder, a disc image
 *  .iso / .bin / .img, or a .zip of either) or single files. The CD alone is enough: its NOVA/RESOURCE.RES holds the installed
 *  RESOURCE.RES (as RESOURCE._02), F22.EXE and the videos. Everything is checked; the result is an English text of the language files
 *  ("" = the game can be played). The same as src/launcher/f22import.cpp on the PC. */
final class GameImport {
    interface Progress { void at(String what); }

    static final String RES = "RESOURCE.RES", EXE = "F22.EXE";
    private static final String VIDEO = "(H[A-Z0-9_]+|NOVA_640)\\.KDV";       // the videos the game plays
    private final Context ctx;
    private final File dir;
    private final Progress progress;
    private final boolean textures;                         // only PNG files, into textures/
    private boolean any, badExe, badRes;
    int videos, pictures;

    GameImport(Context c, File gameDir, boolean texturesOnly, Progress p) { ctx = c; dir = gameDir; textures = texturesOnly; progress = p; }

    // ---------------------------------------------------------------- what the player chose
    String files(List<Uri> uris) throws IOException {
        for (Uri u : uris) one(u, name(u));
        return result();
    }
    String folder(Uri tree) throws IOException {
        scan(tree, DocumentsContract.getTreeDocumentId(tree), "", 0);
        return result();
    }

    private String result() {
        if (textures) return pictures == 0 ? "No PNG files were found in what you chose." : "";
        boolean exe = validExe(new File(dir, EXE)), res = validRes(new File(dir, RES));
        if (!any && videos == 0) return "No F-22 Lightning II files were found in what you chose.";
        if (badExe && !exe) return "This F22.EXE cannot be used (another release, or damaged).";
        if (badRes && !res) return "This RESOURCE.RES cannot be used (damaged, or not from F-22 Lightning II).";
        if (!exe) return "F22.EXE is still missing. It is in the installed game's folder, and on the CD (inside NOVA\\RESOURCE.RES).";
        if (!res) return "RESOURCE.RES is still missing. It is in the installed game's folder, and on the CD (inside NOVA\\RESOURCE.RES).";
        return "";
    }

    private String name(Uri u) {
        try (Cursor c = ctx.getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0);
        } catch (RuntimeException ignored) { }
        String p = u.getLastPathSegment();
        return p == null ? "" : p.substring(p.lastIndexOf('/') + 1);
    }

    private void scan(Uri tree, String id, String path, int depth) throws IOException {
        List<String[]> l = new ArrayList<>();
        try (Cursor c = ctx.getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), new String[]{
                Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE}, null, null, null)) {
            while (c != null && c.moveToNext()) l.add(new String[]{c.getString(0), c.getString(1), c.getString(2)});
        }
        for (String[] d : l) {
            if (d[1] == null) continue;
            if (Document.MIME_TYPE_DIR.equals(d[2])) { if (depth < 6) scan(tree, d[0], path + "/" + d[1], depth + 1); continue; }
            one(DocumentsContract.buildDocumentUriUsingTree(tree, d[0]), d[1]);
        }
    }

    private void one(Uri u, String name) throws IOException {
        String n = name.toUpperCase(Locale.ROOT);
        if (textures) {
            if (n.endsWith(".ZIP")) try (InputStream i = open(u)) { zip(i); }
            else if (n.endsWith(".PNG")) try (InputStream i = open(u)) { picture(i, name); }
            return;
        }
        if (n.endsWith(".ZIP")) { try (InputStream i = open(u)) { zip(i); } return; }
        if (n.endsWith(".ISO") || n.endsWith(".BIN") || n.endsWith(".IMG") || n.endsWith(".MDF")) {
            try (ParcelFileDescriptor fd = ctx.getContentResolver().openFileDescriptor(u, "r")) {
                if (fd != null) try (FileInputStream f = new FileInputStream(fd.getFileDescriptor())) { image(f.getChannel()); }
            }
            return;
        }
        if (wanted(n)) try (InputStream i = open(u)) { take(i, n); }
    }

    private InputStream open(Uri u) throws IOException {
        InputStream i = ctx.getContentResolver().openInputStream(u);
        if (i == null) throw new IOException("cannot open the file");
        return new BufferedInputStream(i, 1 << 16);
    }

    private static boolean wanted(String n) { return n.equals(RES) || n.equals(EXE) || n.equals("RESOURCE._02") || n.matches(VIDEO); }

    private void zip(InputStream in) throws IOException {
        // names in old ZIP files are not UTF-8, which stops the default reader; the names needed here are all ASCII
        ZipInputStream z = new ZipInputStream(in, StandardCharsets.ISO_8859_1);
        for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
            if (e.isDirectory()) continue;
            String p = e.getName().replace('\\', '/'), base = p.substring(p.lastIndexOf('/') + 1), n = base.toUpperCase(Locale.ROOT);
            if (textures) { if (n.endsWith(".PNG")) picture(z, base); continue; }
            if (n.endsWith(".ZIP")) zip(z);
            else if (wanted(n)) take(z, n);
        }
    }

    private void picture(InputStream i, String base) throws IOException {
        progress.at("textures/" + base);
        copy(i, new File(dir, "textures/" + base.replaceAll("[^A-Za-z0-9._-]", "_")));
        pictures++;
    }

    /** one file by its name; a resource file decides by its index what it is */
    private void take(InputStream i, String n) throws IOException {
        any = true;
        if (n.equals(EXE)) { exe(i, Long.MAX_VALUE); return; }
        if (n.matches(VIDEO)) { video(i, Long.MAX_VALUE, n); return; }
        resource(i);
    }

    private void exe(InputStream i, long n) throws IOException {
        progress.at(EXE);
        File t = new File(dir, EXE + ".new");
        copy(new Part(i, n), t);
        if (!validExe(t)) { t.delete(); badExe = true; return; }
        if (!t.renameTo(new File(dir, EXE))) throw new IOException("cannot write " + EXE);
    }

    private void video(InputStream i, long n, String name) throws IOException {
        progress.at("video/" + name);
        copy(new Part(i, n), new File(dir, "video/" + name));
        videos++;
    }

    /** RESOURCE.RES (or RESOURCE._02), read from start to end: the installed game's is copied; from the CD's the installed one, F22.EXE and the videos are taken */
    private void resource(InputStream i) throws IOException {
        byte[] head = exactly(i, 16);
        if (!new String(head, 0, 12, StandardCharsets.ISO_8859_1).equals("RESOURCE2xxx")) { badRes = true; return; }
        int count = le(head, 12);
        if (count <= 0 || count > 20000) { badRes = true; return; }
        byte[] index = exactly(i, count * 20);
        List<long[]> parts = new ArrayList<>();               // start, size, kind (0 installed RES, 1 exe, 2 video), name
        List<String> names = new ArrayList<>();
        boolean menu = false;
        for (int e = 0; e < count; e++) {
            String name = entry(index, e);
            long start = (le(index, e * 20 + 12) & 0xFFFFFFFFL) + 20, size = le(index, e * 20 + 16) & 0xFFFFFFFFL;
            if (size == 0) continue;
            if (name.equals("MAIN.PCX")) menu = true;
            int kind = name.equals("RESOURCE._02") ? 0 : name.equals(EXE) ? 1 : name.matches(VIDEO) ? 2 : -1;
            if (kind < 0) continue;
            parts.add(new long[]{start, size, kind, names.size()});
            names.add(name);
        }
        boolean cd = false;
        for (long[] p : parts) if (p[2] == 0) cd = true;
        if (!cd) {                                             // the installed game's
            if (!menu) { badRes = true; return; }
            progress.at(RES);
            File t = new File(dir, RES + ".new");
            copy(new SequenceInputStream(new SequenceInputStream(new ByteArrayInputStream(head), new ByteArrayInputStream(index)), i), t);
            if (!validRes(t)) { t.delete(); badRes = true; return; }
            if (!t.renameTo(new File(dir, RES))) throw new IOException("cannot write " + RES);
            return;
        }
        parts.sort((x, y) -> Long.compare(x[0], y[0]));
        long pos = 16 + index.length;
        for (long[] p : parts) {
            if (p[0] < pos) continue;
            skip(i, p[0] - pos);
            String name = names.get((int) p[3]);
            if (p[2] == 1) exe(i, p[1]);
            else if (p[2] == 2) video(i, p[1], name);
            else {
                progress.at(RES);
                File t = new File(dir, RES + ".new");
                copy(new Part(i, p[1]), t);
                if (!validRes(t)) { t.delete(); badRes = true; } else if (!t.renameTo(new File(dir, RES))) throw new IOException("cannot write " + RES);
            }
            pos = p[0] + p[1];
        }
    }

    // ---------------------------------------------------------------- disc images (ISO 9660): 2048-byte sectors, or raw 2352-byte ones
    private void image(FileChannel ch) throws IOException {
        int[][] fmt = {{2048, 0}, {2352, 16}, {2352, 24}};
        int sector = -1, head = 0;
        for (int[] f : fmt) {
            byte[] v = raw(ch, 16L * f[0] + f[1], 6);
            if (v != null && v[0] == 1 && new String(v, 1, 5, StandardCharsets.ISO_8859_1).equals("CD001")) { sector = f[0]; head = f[1]; break; }
        }
        if (sector < 0) return;
        Image img = new Image(ch, sector, head);
        byte[] pvd = img.read(16 * 2048L, 2048);
        Deque<long[]> todo = new ArrayDeque<>();
        todo.add(new long[]{le(pvd, 156 + 2) & 0xFFFFFFFFL, le(pvd, 156 + 10) & 0xFFFFFFFFL, 0});
        for (int dirs = 0; !todo.isEmpty() && dirs < 2000; dirs++) {
            long[] d = todo.pop();
            if (d[1] > 8 << 20) continue;
            byte[] b = img.read(d[0] * 2048, (int) d[1]);
            for (int p = 0; p < b.length; ) {
                int len = b[p] & 0xFF;
                if (len == 0) { p = (p / 2048 + 1) * 2048; continue; }
                if (p + len > b.length || len < 34) break;
                long el = le(b, p + 2) & 0xFFFFFFFFL, es = le(b, p + 10) & 0xFFFFFFFFL;
                boolean isDir = (b[p + 25] & 2) != 0;
                int nl = b[p + 32] & 0xFF;
                String nm = new String(b, p + 33, Math.min(nl, len - 33), StandardCharsets.ISO_8859_1);
                p += len;
                if (nl == 1 && (nm.charAt(0) == 0 || nm.charAt(0) == 1)) continue;
                int semi = nm.indexOf(';');
                if (semi >= 0) nm = nm.substring(0, semi);
                if (nm.endsWith(".")) nm = nm.substring(0, nm.length() - 1);
                nm = nm.toUpperCase(Locale.ROOT);
                if (isDir) { if (d[2] < 6) todo.add(new long[]{el, es, d[2] + 1}); continue; }
                if (wanted(nm)) try (InputStream i = new BufferedInputStream(img.stream(el * 2048, es), 1 << 16)) { take(i, nm); }
            }
        }
    }

    private static byte[] raw(FileChannel ch, long pos, int n) throws IOException {
        ByteBuffer b = ByteBuffer.allocate(n);
        while (b.hasRemaining()) if (ch.read(b, pos + b.position()) <= 0) return null;
        return b.array();
    }

    /** the data bytes of a disc image (only the 2048 data bytes of each raw sector count) */
    private static final class Image {
        final FileChannel ch; final int sector, head;
        Image(FileChannel c, int s, int h) { ch = c; sector = s; head = h; }
        byte[] read(long pos, int n) throws IOException {
            byte[] o = new byte[n];
            int k = 0;
            while (k < n) {
                long a = pos + k, sec = a / 2048, in = a % 2048;
                int m = (int) Math.min(n - k, 2048 - in);
                byte[] r = raw(ch, sec * sector + head + in, m);
                if (r == null) throw new EOFException("the image is cut short");
                System.arraycopy(r, 0, o, k, m);
                k += m;
            }
            return o;
        }
        InputStream stream(long pos, long n) {
            return new InputStream() {
                long at = 0;
                @Override public int read() throws IOException { byte[] b = new byte[1]; return read(b, 0, 1) < 0 ? -1 : b[0] & 0xFF; }
                @Override public int read(byte[] b, int o, int l) throws IOException {
                    if (at >= n) return -1;
                    int m = (int) Math.min(Math.min(l, n - at), 1 << 16);
                    byte[] r = Image.this.read(pos + at, m);
                    System.arraycopy(r, 0, b, o, m);
                    at += m;
                    return m;
                }
            };
        }
    }

    // ---------------------------------------------------------------- checks
    static boolean validExe(File f) {                       // the port decrypts it; here: an MZ program of the right size
        if (!f.isFile() || f.length() < 0x97293 || f.length() > 0x20C8ED) return false;
        try (InputStream i = new FileInputStream(f)) { return i.read() == 'M' && i.read() == 'Z'; } catch (IOException e) { return false; }
    }
    static boolean validRes(File f) {
        Map<String, long[]> ix = index(f);
        return ix != null && ix.containsKey("MAIN.PCX") && ix.containsKey("SMALL640.BMP") && ix.containsKey("F22.PAK");
    }
    /** name -> start, size of a RESOURCE.RES */
    static Map<String, long[]> index(File f) {
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            byte[] h = new byte[16];
            r.readFully(h);
            if (!new String(h, 0, 12, StandardCharsets.ISO_8859_1).equals("RESOURCE2xxx")) return null;
            int n = le(h, 12);
            if (n <= 0 || n > 20000) return null;
            byte[] ix = new byte[n * 20];
            r.readFully(ix);
            Map<String, long[]> m = new HashMap<>();
            for (int e = 0; e < n; e++) {
                long size = le(ix, e * 20 + 16) & 0xFFFFFFFFL;
                if (size > 0) m.put(entry(ix, e), new long[]{(le(ix, e * 20 + 12) & 0xFFFFFFFFL) + 20, size});
            }
            return m;
        } catch (IOException e) { return null; }
    }

    // ---------------------------------------------------------------- bytes
    private static String entry(byte[] ix, int e) {
        final int[] key = {0xAD, 0xDE, 0xED, 0xAC};
        StringBuilder s = new StringBuilder();
        for (int k = 0; k < 12; k++) {
            int c = (ix[e * 20 + k] & 0xFF) ^ key[k & 3];
            if (c == 0) break;
            s.append((char) c);
        }
        return s.toString().toUpperCase(Locale.ROOT);
    }
    static int le(byte[] b, int o) { return b[o] & 0xFF | (b[o + 1] & 0xFF) << 8 | (b[o + 2] & 0xFF) << 16 | (b[o + 3] & 0xFF) << 24; }
    private static byte[] exactly(InputStream i, int n) throws IOException {
        byte[] b = new byte[n];
        for (int o = 0; o < n; ) { int k = i.read(b, o, n - o); if (k < 0) throw new EOFException("the file is cut short"); o += k; }
        return b;
    }
    private static void skip(InputStream i, long n) throws IOException {
        byte[] b = new byte[1 << 16];
        while (n > 0) { int k = i.read(b, 0, (int) Math.min(n, b.length)); if (k < 0) throw new EOFException("the file is cut short"); n -= k; }
    }
    /** under another name first, so that an interrupted copy never looks like a whole file */
    private static void copy(InputStream i, File f) throws IOException {
        File d = f.getParentFile(), t = new File(f.getPath() + ".part");
        if (!d.isDirectory() && !d.mkdirs()) throw new IOException("cannot create " + d.getPath());
        try (OutputStream o = new FileOutputStream(t)) {
            byte[] b = new byte[1 << 16];
            for (int k; (k = i.read(b)) > 0; ) o.write(b, 0, k);
        } catch (IOException e) { t.delete(); throw e; }
        if (f.exists()) f.delete();
        if (!t.renameTo(f)) throw new IOException("cannot write " + f.getPath());
    }
    /** the next n bytes of a stream (MAX_VALUE: all the rest); closing it leaves the stream open */
    private static final class Part extends InputStream {
        private final InputStream in;
        private long rest;
        Part(InputStream in, long n) { this.in = in; rest = n; }
        @Override public int read() throws IOException { byte[] b = new byte[1]; return read(b, 0, 1) < 0 ? -1 : b[0] & 0xFF; }
        @Override public int read(byte[] b, int o, int l) throws IOException {
            if (rest <= 0) return -1;
            int k = in.read(b, o, (int) Math.min(l, rest));
            if (k < 0 && rest < Long.MAX_VALUE / 2) throw new EOFException("the file is cut short");
            if (k > 0) rest -= k;
            return k;
        }
        @Override public void close() { }
    }
}
