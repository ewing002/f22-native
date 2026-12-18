#!/usr/bin/env python3
"""Packages the Android build (libf22native.so) into a signed APK, without Gradle.

Usage: py android/build_apk.py <build dir with libf22native.so> <out.apk> [--keystore FILE]
Needs the Android SDK (ANDROID_HOME, default C:\\Android): build-tools (aapt2, zipalign, apksigner, d8) and a platform android.jar,
and a JDK (javac, keytool; the debug keystore is created on first use).
The icon, the background and the logo are drawn by tools/make_art.py (needs Pillow and numpy).
Nothing of the game goes into the APK otherwise: the launcher imports the game from the player's own copy.
"""
import os, shutil, subprocess, sys, zipfile, glob

VER = "1.5.0"       # the same as VERSION in src/launcher/launcher.cpp
VC = 3              # versionCode: one more for every release

here = os.path.dirname(os.path.abspath(__file__))
sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT") or r"C:\Android"
def newest(pattern):
    l = sorted(glob.glob(pattern))
    if not l: sys.exit("not found: " + pattern)
    return l[-1]
bt = newest(os.path.join(sdk, "build-tools", "*"))
jar = newest(os.path.join(sdk, "platforms", "android-*", "android.jar"))
exe = ".exe" if os.name == "nt" else ""
bat = ".bat" if os.name == "nt" else ""
opts = ("--keystore",)
args = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith("--") and sys.argv[i - 1] not in opts]
if len(args) != 2: sys.exit(__doc__)
build, out = args
ks = sys.argv[sys.argv.index("--keystore") + 1] if "--keystore" in sys.argv else os.path.join(os.path.dirname(os.path.abspath(build)), "debug.keystore")
so = os.path.join(build, "libf22native.so")
if not os.path.exists(so): sys.exit("missing " + so)

def run(*a):
    r = subprocess.run(list(a), capture_output=True, text=True)
    if r.returncode: sys.exit("failed: %s\n%s%s" % (" ".join(a), r.stdout, r.stderr))
    return r.stdout

tmp = out + ".tmp"
os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
flat = out + ".res.zip"
res = os.path.join(here, "res")
res = out + ".res"                           # the drawn icon (tools/make_art.py) over the repository's resources
shutil.rmtree(res, ignore_errors=True)
shutil.copytree(os.path.join(here, "res"), res)
run(sys.executable, os.path.join(here, "..", "tools", "make_art.py"), "--android", res)
run(os.path.join(bt, "aapt2" + exe), "compile", "--dir", res, "-o", flat)
run(os.path.join(bt, "aapt2" + exe), "link", "--manifest", os.path.join(here, "AndroidManifest.xml"), "-I", jar,
    "--min-sdk-version", "26", "--target-sdk-version", "35", "--version-code", str(VC), "--version-name", VER, "--replace-version", "-o", tmp, flat)
os.remove(flat)
if res != os.path.join(here, "res"):
    shutil.rmtree(res, ignore_errors=True)
# the languages, the manual and the translators' lists (tools/lang_templates.py)
assets = out + ".assets"
shutil.rmtree(assets, ignore_errors=True)
shutil.copytree(os.path.join(here, "..", "lang"), os.path.join(assets, "lang"))
shutil.copy(os.path.join(here, "..", "docs", "manual.html"), os.path.join(assets, "manual.html"))
run(sys.executable, "-I", os.path.join(here, "..", "tools", "lang_templates.py"), assets)
run(sys.executable, os.path.join(here, "..", "tools", "make_art.py"), "--pictures", assets)      # data/launcher_scene.bmp and launcher_logo.bmp
# the Java classes (the launcher, F22Activity) -> classes.dex
cls = os.path.join(os.path.dirname(os.path.abspath(out)), "classes")
shutil.rmtree(cls, ignore_errors=True); os.makedirs(cls)
srcs = glob.glob(os.path.join(here, "java", "**", "*.java"), recursive=True)
run("javac", "-encoding", "UTF-8", "-source", "8", "-target", "8", "-Xlint:-options", "-cp", jar, "-d", cls, *srcs)
classes = glob.glob(os.path.join(cls, "**", "*.class"), recursive=True)
run(os.path.join(bt, "d8" + bat), "--min-api", "26", "--lib", jar, "--output", cls, *classes)
with zipfile.ZipFile(tmp, "a", zipfile.ZIP_DEFLATED) as z:
    z.write(so, "lib/arm64-v8a/libf22native.so")
    z.write(os.path.join(cls, "classes.dex"), "classes.dex")
    for d, _, fs in os.walk(assets):
        for f in fs:
            p = os.path.join(d, f)
            z.write(p, "assets/" + os.path.relpath(p, assets).replace(os.sep, "/"))
shutil.rmtree(assets, ignore_errors=True)
aligned = out + ".aligned"
run(os.path.join(bt, "zipalign" + exe), "-f", "-p", "4", tmp, aligned)
if not os.path.exists(ks):
    run("keytool", "-genkeypair", "-keystore", ks, "-storepass", "android", "-keypass", "android", "-alias", "f22debug",
        "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=F22 Native debug")
run(os.path.join(bt, "apksigner" + bat), "sign", "--ks", ks, "--ks-pass", "pass:android", "--key-pass", "pass:android", "--out", out, aligned)
for f in (tmp, aligned): os.remove(f)
if os.path.exists(out + ".idsig"): os.remove(out + ".idsig")
print("APK:", out, os.path.getsize(out), "bytes")
