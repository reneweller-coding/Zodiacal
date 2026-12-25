"""The pictures of the manual and the README: every page of the panel, the browser, the mixer, the search, the help and the
settings.

    python Tools/manual/make_shots.py EXE [--only Panel,Pages,Browser,Mixer,Search,Help,Settings]

EXE is the standalone (Zodiacal.exe). It is started with ZODIACAL_SHOT (Plugin/PluginEditor.cpp): silent, it plays its
first preset for a quarter of a minute, draws itself into docs/screenshots and ends. All the pages come out of one start.
Where the family's hidden_run.py lies beside the repository the windows stay on a desktop of their own; the shot mode
draws the panel into a picture, not from the screen, so that is all the same to it.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "docs", "screenshots")
HIDDEN = os.path.normpath(os.path.join(ROOT, "..", "hidden_run.py"))
# name -> the file and what ZODIACAL_SHOT says after it
SHOTS = {"Panel": ("Panel.png", ";0"), "Pages": ("page-.png", ";all"), "Browser": ("Browser.png", ";0;browser"),
         "Mixer": ("Mixer.png", ";0;mixer"), "Search": ("Search.png", ";0;search"), "Help": ("Help.png", ";0;help"),
         "Settings": ("Settings.png", ";0;settings")}


def main():
    """Takes them. Returns 0 when every picture asked for is there and new."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("exe")
    ap.add_argument("--only", default=",".join(SHOTS))
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    for name in a.only.split(","):
        file, rest = SHOTS[name]
        path = os.path.join(OUT, file)
        # what is there goes first, so that a picture there is this one
        old = [f for f in os.listdir(OUT) if f.startswith("page-")] if name == "Pages" else [file]
        for f in old:
            if os.path.exists(os.path.join(OUT, f)):
                os.remove(os.path.join(OUT, f))
        env = dict(os.environ, ZODIACAL_SHOT=path + rest, GRANULAR_MUTE="1")
        cmd = [os.path.abspath(a.exe)]
        if os.path.exists(HIDDEN):
            cmd = [sys.executable, HIDDEN, "--timeout", "240"] + cmd
        subprocess.run(cmd, env=env, timeout=300, check=False)
        got = [f for f in os.listdir(OUT) if f.startswith("page-")] if name == "Pages" else \
              [f for f in [file] if os.path.exists(path)]
        print("%s: %d picture%s" % (name, len(got), "" if len(got) == 1 else "s"))
        if not got:
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
