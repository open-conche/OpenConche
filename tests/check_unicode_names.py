import argparse, os, shutil, struct, subprocess, sys, zlib

NAME = "Zoë"

ap = argparse.ArgumentParser()
ap.add_argument("--openconche", required=True)
ap.add_argument("--assets", required=True)
ap.add_argument("--workdir", required=True)
ap.add_argument("--game", required=True, choices=["choc1", "choc2", "choc3", "reforged", "greatcc"])
a = ap.parse_args()
shutil.rmtree(a.workdir, ignore_errors=True)
os.makedirs(a.workdir)
user = os.path.join(a.workdir, "user")
errors = []


def run(tag, text):
    script = os.path.join(a.workdir, tag + ".script")
    with open(script, "w", encoding="utf-8") as f:
        f.write(text.replace("@W@", a.workdir) + "quit\n")
    r = subprocess.run([a.openconche, "--headless", "--assets", a.assets, "--userdir", user, "--seed", "1", "--script", script],
                       cwd=a.workdir, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=240)
    with open(os.path.join(a.workdir, tag + "-out.txt"), "w", encoding="utf-8") as f:
        f.write(r.stdout + r.stderr)
    if r.returncode != 0:
        errors.append("%s: exit %d, tail %s" % (tag, r.returncode, ascii(r.stdout[-600:])))
    for bad in ("[lua-error]", "[engine-error]", "[native-error]", "[script] FAIL"):
        if bad in r.stdout:
            errors.append("%s: output contains %s" % (tag, bad))
    return r.stdout


def read(rel):
    try:
        with open(os.path.join(user, rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return None


def expect(expr):
    return "expect-lua 5000 %s\n" % expr


IS_CURRENT = expect("GetCurrentUserName() == '%s'" % NAME)


def type_name(dialog):
    return ("expect-window %s 8000\nwait 800\ntype %s\nwait 200\nscreenshot-logical @W@/before.png\n"
            "compose ¨\nwait 200\ndump\nscreenshot-logical @W@/compose.png\n"
            "key Backspace\nkey Escape\nwait 200\ndump\n"
            "compose\ntype ë\nwait 200\ndump\nscreenshot-logical @W@/name.png\n" % (dialog, NAME[:-1]))


def png_pixels(path):
    data = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(data):
        n, typ = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if typ == b"IHDR":
            w, h, _, ctype = struct.unpack(">IIBB", body[:10])
            bpp = 3 if ctype == 2 else 4
        elif typ == b"IDAT":
            idat += body
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a_ = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a_) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a_ + b) // 2) & 255
            elif f == 4:
                p = a_ + b - c
                pa, pb, pc = abs(p - a_), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a_ if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([bytes(line[x * bpp:x * bpp + 3]) for x in range(w)])
        prev = line
    return w, rows


def changed_columns(one, two):
    w, a_rows = png_pixels(os.path.join(a.workdir, one))
    _, b_rows = png_pixels(os.path.join(a.workdir, two))
    return sum(1 for x in range(w) if any(r[x] != s[x] for r, s in zip(a_rows, b_rows)))


def quantity(field, typed, left):
    return "wait 800\ntype %s\nwait 300\nexpect-label %s %s\nscreenshot-logical @W@/quantity.png\n" % (typed, field, left)


SAVE = "save.txt"
NAME_IN_SAVE = True

if a.game == "choc1":
    menu = "expect-window ui/mainmenu.lua 20000\nwait 1500\n"
    first = (menu + "click 400 298\n" + type_name("ui/entername.lua") + "key Return\n" +
             "expect-window ui/chartalk.lua 8000\nwait 1000\n" + IS_CURRENT +
             "click 225 315\nwait 800\nclick 470 315\nexpect-window ui/logobuilder.lua 5000\nwait 800\nclick 625 355\n"
             "expect-window ui/dialog.lua 5000\nwait 800\nclick 598 350\nexpect-window ui/reward.lua 5000\nwait 800\n"
             "click 545 492\nwait 3000\nclick 620 120\nexpect-window ui/chartalk.lua 5000\nwait 500\nclick 225 315\nwait 800\n"
             "lua bsutil.SaveGame()\nwait 300\n"
             "click 200 330\nexpect-window ui/buysell.lua 5000\nwait 800\nclick 280 288\n" + quantity("sugar", NAME + "3", "3"))
    second = menu + "click 117 395\nexpect-window ui/chooseplayer.lua 5000\nwait 600\ndump\nscreenshot-logical @W@/list.png\n"
    third = menu + "click 400 298\nexpect-window ui/map.lua 8000\nwait 1500\n" + IS_CURRENT + expect("gSim.player == '%s'" % NAME)
elif a.game == "choc2":
    menu = "expect-window ui/mainmenu.lua 20000\nwait 1500\n"
    NAME_IN_SAVE = False
    first = (menu + "click 400 345\n" + type_name("ui/entername.lua") + "key Return\nwait 2000\n" + IS_CURRENT +
             "click 400 300\nexpect-window ui/portview.lua 5000\nwait 1500\n"
             "click 208 304\nwait 700\nclick 300 303\nwait 700\nclick 300 303\nwait 1500\nexpect-window ui/portview.lua 5000\n"
             "wait 300\nlua gSim:AdjustMoney(5000); gSim.rank = 0; gSim.weeks = 1\nlua gSim:SaveGame()\nwait 1500\n"
             "click 575 194\nexpect-window ui/marketui.lua 5000\nwait 800\nclick 320 185\nexpect-window ui/buysell.lua 5000\n" +
             quantity("sugar", NAME, NAME[:-1]) + "key Escape\nwait 800\n")
    second = menu + "click 117 417\nexpect-window ui/chooseplayer.lua 5000\nwait 600\ndump\nscreenshot-logical @W@/list.png\n"
    third = (menu + "click 400 345\nwait 2000\nclick 400 300\nexpect-window ui/portview.lua 5000\nwait 1500\n" + IS_CURRENT +
             expect("gSim.player == '%s'" % NAME) +
             "lua gSim:Disaster(3)\nexpect-window ui/telegram.lua 5000\nwait 800\ndump\nscreenshot-logical @W@/telegram.png\n")
elif a.game == "choc3":
    menu = "expect-window ui/mainmenu.lua 60000\nwait 1300\n"
    first = (menu + "click 400 345\n" + type_name("ui/ui_entername.lua") + "key Return\n" +
             "expect-window ui/portview.lua 5000\nwait 3000\n" + "click 400 346\nwait 1500\n" * 3 + IS_CURRENT +
             expect("Player.name == '%s'" % NAME) + "lua Player:SaveGame()\nwait 300\n"
             # The Zurich market's register: digits only. The market is locked at the start of a game.
             "lua Player.buildingsBlocked = {}; Player.money = 3000\n"
             "click 534 230\nwait 2500\nclick 400 346\nexpect-window ui/ui_market.lua 5000\nwait 1500\nclick 490 203\n"
             "expect-window ui/ui_buysell.lua 5000\n" + quantity("count", NAME + "3", "3"))
    second = menu + "click 117 417\nexpect-window ui/ui_changeplayer.lua 5000\nwait 1500\ndump\nscreenshot-logical @W@/list.png\n"
    third = menu + "click 400 345\nwait 3000\n" + IS_CURRENT + expect("Player.name == '%s'" % NAME)
elif a.game == "reforged":
    menu = "expect-window ui/mainmenu.lua 60000\nwait 1300\n"
    first = (menu + "click 310 345\n" + type_name("ui/ui_entername.lua") + "key Return\n" +
             "expect-window ui/ui_difficulty.lua 3000\nwait 800\nclick 328 400\nwait 5000\n"
             "click 400 346\nwait 1500\nclick 503 346\nwait 1500\n" + "click 400 346\nwait 1500\n" * 4 +
             "expect-window ui/portview.lua 3000\n" + IS_CURRENT + expect("Player.name == '%s'" % NAME) +
             "lua Player:SaveGame()\nwait 300\n"
             # The Zurich market's register: digits only.
             "click 534 230\nwait 2500\nclick 614 191\nexpect-window ui/ui_buysell.lua 5000\n" +
             quantity("count", NAME + "3", "3"))
    second = menu + "click 117 417\nexpect-window ui/ui_changeplayer.lua 5000\nwait 1500\ndump\nscreenshot-logical @W@/list.png\n"
    third = menu + "click 310 345\nwait 3000\n" + IS_CURRENT + expect("Player.name == '%s'" % NAME)
else:
    menu = "expect-window scripts/mainmenu.lua 20000\nwait 1000\n"
    SAVE = "greatcc-progress.txt"
    NAME_IN_SAVE = False
    first = (menu + "click 470 545\nwait 1500\nclick 400 380\nwait 400\n" + type_name("scripts/entername.lua") +
             "click 310 368\nwait 1500\n" + IS_CURRENT + "lua SetManagedValue('num_bars', 11, true)\nwait 300\n")
    second = menu + "click 470 545\nwait 1500\ndump\nscreenshot-logical @W@/list.png\n"
    third = menu + IS_CURRENT + expect("GetManagedInt('num_bars', 0) == 11")

out = run("run1", first)
pending = [line for line in out.split("\n") if 'text="%s"' % NAME[:-1] in line and 'preedit="¨"' in line]
if len(pending) != 2:
    errors.append("run1: expected the pending mark over %s in two dumps, got %d" % (NAME[:-1], len(pending)))
try:
    columns = changed_columns("before.png", "compose.png")
    if columns < 3:
        errors.append("run1: the pending mark does not show (%d columns changed)" % columns)
except OSError as e:
    errors.append("run1: %s" % e)
if 'text="%s"' % NAME not in out:
    errors.append("run1: the name field does not hold the name")

users = (read("users.txt") or "").split("\n")
if "%s\t%s" % (NAME, NAME) not in users:
    errors.append("users.txt does not list the folder and name: %s" % ascii(users))
save = read(os.path.join("profiles", NAME, SAVE))
if save is None:
    errors.append("no %s under the player's profile folder" % SAVE)
elif NAME_IN_SAVE and NAME not in save:
    errors.append("the save does not hold the name")

out = run("run2", second)
shown = 'label="%s' % NAME if a.game == "greatcc" else 'label="%s"' % NAME
if shown not in out:
    errors.append("run2: the player list does not show the name")
out = run("run3", third)
if a.game == "choc2" and "TO: %s" % NAME.upper() not in out:
    errors.append("run3: the telegram does not read TO: %s" % ascii(NAME.upper()))

if errors:
    print("FAIL:\n  " + "\n  ".join(errors))
    sys.exit(1)
print("ok: unicode names, %s" % a.game)
