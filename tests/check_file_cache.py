"""The loose-file cache, played headless against the real Reforged game (docs/design/file-cache.md).

A new Story game is started as in check_ledger.py, then the Recipes book is opened and closed twice, with a diagnostics
report after each close. With the cache on the second visit must read nothing from disk: both reports give the same
`disk reads` number. The same script with --no-file-cache must show the number growing, so the check can fail. The two
runs are independent (each has its own user folder) and run at the same time.
"""
import argparse, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ap = argparse.ArgumentParser()
ap.add_argument("--openconche", required=True)
ap.add_argument("--assets", required=True)
ap.add_argument("--workdir", required=True)
a = ap.parse_args()
shutil.rmtree(a.workdir, ignore_errors=True)
os.makedirs(a.workdir)
errors = []

# The new-player flow, then the opening dialogs: "Understood", "I Know How to Play", then Ok/Thank You buttons.
INTRO = ("expect-window ui/mainmenu.lua 60000\nwait 1300\nclick 310 345\nexpect-window ui/ui_entername.lua 5000\nwait 600\n"
         "type Tester\nkey Return\nexpect-window ui/ui_difficulty.lua 3000\nwait 800\nclick 328 400\nwait 5000\n"
         "click 400 346\nwait 1500\nclick 503 346\nwait 1500\n" + "click 400 346\nwait 1500\n" * 4)
# Escape does not close the book. Each dump shows whether it is there.
VISIT = ("lua DisplayDialog{'ui/ui_recipes.lua'}\nexpect-window ui/ui_recipes.lua 5000\nwait 1500\n"
         "screenshot-logical @W@/recipes.png\ndump\n"
         "lua FadeCloseWindow('recipebook','ok')\nwait 1500\ndump\ndiag\n")


def run(name, flags):
    work = os.path.join(a.workdir, name)
    os.makedirs(work)
    script = os.path.join(work, "t.script")
    with open(script, "w") as f:
        f.write((INTRO + "expect-window ui/portview.lua 5000\n" + VISIT * 2 + "quit\n").replace("@W@", work))
    r = subprocess.run([a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--script",
                        script] + flags, cwd=work, capture_output=True, text=True, timeout=300)
    if r.returncode != 0 or "[lua-error]" in r.stdout or "FAIL" in r.stdout:
        errors.append("%s: exit %d, tail %r %r" % (name, r.returncode, r.stdout[-600:], r.stderr[-600:]))
    return r.stdout


def dumps(out):
    """Every window tree printed by `dump`, outside the diagnostics reports."""
    out = re.sub(r"\[diag\] ---- BEGIN.*?\[diag\] ---- END diagnostics ----\n", "", out, flags=re.S)
    trees, current = [], None
    for line in out.splitlines():
        if line.startswith("[windows]"):
            current = []
            trees.append(current)
        elif current is not None and line.startswith(" "):
            current.append(line.strip())
        else:
            current = None
    return trees


def check(name, out, state, startup):
    """Checks one run and returns the disk read counts of its two reports."""
    if startup not in out:
        errors.append("%s: no startup line %r" % (name, startup))
    opened = [any('script="ui/ui_recipes.lua"' in l for l in t) for t in dumps(out)]
    if opened != [True, False, True, False]:
        errors.append("%s: the Recipes book should open, close, open and close, dumps show %r" % (name, opened))
    reports = re.findall(r"^file cache: (on|off), (\d+) files, (\d+) KB, (\d+) disk reads "
                         r"\(sounds and fonts not counted\)$", out, re.M)
    if len(reports) != 2 or any(r[0] != state for r in reports):
        errors.append("%s: expected two 'file cache: %s' lines, got %r" % (name, state, reports))
        return None
    for _, files, kb, _ in reports:
        if (int(files) > 0 and int(kb) > 0) != (state == "on"):
            errors.append("%s: the cache holds %s files, %s KB" % (name, files, kb))
    return [int(r[3]) for r in reports]


with ThreadPoolExecutor(2) as pool:
    cached = pool.submit(run, "cached", [])
    uncached = pool.submit(run, "uncached", ["--no-file-cache"])
    cached, uncached = cached.result(), uncached.result()

on = check("cached", cached, "on", "[io] loose files are kept in memory after the first read (--no-file-cache rereads them)")
off = check("uncached", uncached, "off", "[io] file cache off (--no-file-cache)")
if on and on[0] != on[1]:
    errors.append("cached: the second visit read from disk: %d -> %d" % tuple(on))
if off and off[1] <= off[0]:
    errors.append("uncached: the second visit should read from disk again: %d -> %d" % tuple(off))

if errors:
    print("FAIL:\n  " + "\n  ".join(errors))
    sys.exit(1)
print("ok: disk reads after each Recipes visit: cached %d, %d; --no-file-cache %d, %d" % (*on, *off))
