#!/usr/bin/env python3
"""Packages the Android build (libf22native.so) into a signed APK: no Gradle, no Java code (NativeActivity).

Usage: py android/build_apk.py <build dir with libf22native.so> <out.apk> [--keystore FILE]
Needs the Android SDK (ANDROID_HOME, default C:\\Android): build-tools (aapt2, zipalign, apksigner, d8) and a platform android.jar,
and a JDK (javac, keytool; the debug keystore is created on first use).
"""
import os, shutil, subprocess, sys, zipfile, glob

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
args = [a for a in sys.argv[1:] if not a.startswith("--")]
if len(args) != 2: sys.exit(__doc__)
build, out = args
ks = sys.argv[sys.argv.index("--keystore") + 1] if "--keystore" in sys.argv else os.path.join(os.path.dirname(os.path.abspath(out)), "debug.keystore")
so = os.path.join(build, "libf22native.so")
if not os.path.exists(so): sys.exit("missing " + so)

def run(*a):
    r = subprocess.run(list(a), capture_output=True, text=True)
    if r.returncode: sys.exit("failed: %s\n%s%s" % (" ".join(a), r.stdout, r.stderr))
    return r.stdout

tmp = out + ".tmp"
os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
flat = out + ".res.zip"
run(os.path.join(bt, "aapt2" + exe), "compile", "--dir", os.path.join(here, "res"), "-o", flat)
run(os.path.join(bt, "aapt2" + exe), "link", "--manifest", os.path.join(here, "AndroidManifest.xml"), "-I", jar,
    "--min-sdk-version", "26", "--target-sdk-version", "35", "-o", tmp, flat)
os.remove(flat)
# the one Java class (F22Activity: immersive mode) -> classes.dex
cls = os.path.join(os.path.dirname(os.path.abspath(out)), "classes")
shutil.rmtree(cls, ignore_errors=True); os.makedirs(cls)
srcs = glob.glob(os.path.join(here, "java", "**", "*.java"), recursive=True)
run("javac", "-source", "8", "-target", "8", "-Xlint:-options", "-cp", jar, "-d", cls, *srcs)
classes = glob.glob(os.path.join(cls, "**", "*.class"), recursive=True)
run(os.path.join(bt, "d8" + bat), "--min-api", "26", "--lib", jar, "--output", cls, *classes)
with zipfile.ZipFile(tmp, "a", zipfile.ZIP_DEFLATED) as z:
    z.write(so, "lib/arm64-v8a/libf22native.so")
    z.write(os.path.join(cls, "classes.dex"), "classes.dex")
aligned = out + ".aligned"
run(os.path.join(bt, "zipalign" + exe), "-f", "-p", "4", tmp, aligned)
if not os.path.exists(ks):
    run("keytool", "-genkeypair", "-keystore", ks, "-storepass", "android", "-keypass", "android", "-alias", "f22debug",
        "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=F22 Native debug")
run(os.path.join(bt, "apksigner" + bat), "sign", "--ks", ks, "--ks-pass", "pass:android", "--key-pass", "pass:android", "--out", out, aligned)
for f in (tmp, aligned): os.remove(f)
if os.path.exists(out + ".idsig"): os.remove(out + ".idsig")
print("APK:", out, os.path.getsize(out), "bytes")
