"""Makes the release zip: the programs and the notes only, never game data.

usage: py tools/package.py <build folder holding f22native.exe> [out.zip, default: F22Native-release.zip in the build folder]
"""
import os
import sys
import zipfile

here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
build = sys.argv[1]
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(build, "F22Native-release.zip")
exes = ["f22native.exe"]
for e in exes:
    if not os.path.exists(os.path.join(build, e)):
        sys.exit("missing " + e + " in " + build)

INSTALL = r"""F-22 Lightning II - native rewrite
=================================

You need your own copy of the game; this zip contains no game data.

1. Unpack the F22Native folder anywhere and start f22native.exe: the launcher opens.
2. On its "Game files" page import the game from your own copy: the CD (its drive, a copy of it, or its .iso / .bin image),
   a .zip, or the installed game's folder. The CD alone is enough (the videos come too). Or "Use the game where it is".
3. Press Play. Every setting, the keys, the controller, the language and the additions (each can be switched off,
   "Original" switches all of them off) are in the launcher.
The manual (Hungarian / English): manual.html, also from the launcher's Game page. Details: README.md and docs\FEATURES.md.
"""

with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for e in exes:
        z.write(os.path.join(build, e), "F22Native/" + e)
    z.writestr("F22Native/INSTALL.txt", INSTALL)
    for f in ("README.md",):
        z.write(os.path.join(here, f), "F22Native/" + f)
    z.write(os.path.join(here, "docs", "manual.html"), "F22Native/manual.html")
    import subprocess, tempfile                      # the launcher's drawn pictures (tools/make_art.py)
    with tempfile.TemporaryDirectory() as t:
        subprocess.run([sys.executable, os.path.join(here, "tools", "make_art.py"), "--pictures", t], check=True)
        for n in ("launcher_scene.bmp", "launcher_logo.bmp"):
            z.write(os.path.join(t, "data", n), "F22Native/data/" + n)
    for b, _, names in os.walk(os.path.join(here, "lang")):
        for n in names:
            p = os.path.join(b, n)
            z.write(p, "F22Native/" + os.path.relpath(p, here).replace(os.sep, "/"))
    for base in ("docs", "tools"):
        for b, _, names in os.walk(os.path.join(here, base)):
            for n in names:
                if n.endswith(".pyc"):
                    continue
                p = os.path.join(b, n)
                z.write(p, "F22Native/" + os.path.relpath(p, here).replace(os.sep, "/"))
print("packaged", out)
