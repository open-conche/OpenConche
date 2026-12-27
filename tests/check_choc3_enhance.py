"""Chocolatier 3 enhancements: the mouse wheel in the quest log and the cash register (docs/design/enhancements.md section 5).

Runs against the vanilla v1.0 game or the Reforged mod (--dataset), which share one overlay (module id choc3). A new Story game reaches the
Zurich port; the script makes 14 more quests active and unblocks the market, gives $3000 and ten cases of chocolate, then turns the
wheel (`wheel X Y N`, N signed, positive up) in each place:

- quest log: down scrolls the list (the window dump's `quest1` title follows), never past the game's own last position (the down arrow
  is gone and more notches change nothing); up returns to the top and stops there;
- buy register (Zurich market, sugar): up adds to the count, the game's own clamp stops it at what the money buys (count * price <= money <
  (count + 1) * price) and the subtotal follows; down subtracts one per notch, not below 0 (the subtotal then reads empty);
- sell register (Zurich shop): up stops at the stock (10).

Every wheel dialog is closed with Escape. It runs twice per dataset: `--config enhancements=1` (every change above happens) and the default, which
for an automated run is off (the same wheel turns change nothing). Asserts: exit 0, no [lua-error] / [engine-error] / [native-error] /
[native-warning], every `expect-*` line ok, the `[enhancements]` line, and (on) screenshots that are 800x600 and not black.

A second pair of runs covers the bound keys (docs/design/keybinds.md): the player name is typed with the four letters; I, R
and Q open the inventory, the recipe book and the quest log on the port and on the map; with the recipe book open the other
keys do nothing; M switches between port and map, twice in a row; during a trip M does nothing, I, R and Q still open their
dialogs and the trip arrives. With the switch off the same keys do nothing.

Escape (section 10) closes the recipe book, on the port, on the map and during a trip, and no pause dialog opens; with the
switch off it leaves the book open. A further run opens the book from a factory to select a recipe: Escape leaves it with the
factory's product and production and the money unchanged."""
import argparse, os, re, shutil, struct, subprocess, sys, zlib

ap = argparse.ArgumentParser()
ap.add_argument("--openconche", required=True)
ap.add_argument("--assets", required=True)
ap.add_argument("--workdir", required=True)
ap.add_argument("--dataset", choices=("vanilla", "reforged"), required=True)
a = ap.parse_args()
shutil.rmtree(a.workdir, ignore_errors=True)
os.makedirs(a.workdir)
errors = []
reforged = a.dataset == "reforged"

if reforged:
    INTRO = ("expect-window ui/mainmenu.lua 60000\nwait 1300\nclick 310 345\nexpect-window ui/ui_entername.lua 5000\nwait 600\ntype Tester\n"
             "key Return\nexpect-window ui/ui_difficulty.lua 3000\nwait 800\nclick 328 400\nwait 5000\nclick 400 346\nwait 1500\n"
             "click 503 346\nwait 1500\n" + "click 400 346\nwait 1500\n" * 4 + "expect-window ui/portview.lua 3000\n")
    SUGAR, PRODUCT = "click 614 191\n", "click 490 200\n"
else:
    INTRO = ("expect-window ui/mainmenu.lua 60000\nwait 1300\nclick 400 345\nexpect-window ui/ui_entername.lua 5000\nwait 600\ntype Tester\n"
             "key Return\nexpect-window ui/portview.lua 5000\nwait 3000\n" + "click 400 346\nwait 1500\n" * 3)
    SUGAR, PRODUCT = "click 490 203\n", "click 490 200\n"

SETUP = ("lua n = 0; for name, q in pairs(_AllQuests) do if q.visible and not q.delivery and n < 14 and not Player.questsActive[name] then "
         "Player.questsActive[name] = Player.time + n; n = n + 1 end end; Player.buildingsBlocked = {}; Player.money = 3000; "
         "Player.products.b01 = 10\n"
         "lua function PadPrice() local _, _, p = string.find(GetLabel('subtotal'), 'x %$(%d+) ='); return tonumber(p) end\n")
QUEST_BUTTON = "click 193 382\nexpect-window ui/ui_questlog.lua 5000\nwait 1500\n"


def script(on, shots):
    def ex(expr_on, expr_off):
        return "expect-lua 100 " + (expr_on if on else expr_off) + "\n"

    def wheel(n):
        return "wheel %s %d\nwait 300\n" % (WHERE, n)

    s = INTRO + SETUP
    # Quest log.
    WHERE = "400 250"
    s += QUEST_BUTTON + "dump\n"                                   # dump 1: the top
    s += wheel(-1) + "dump\n"                                      # dump 2
    s += "screenshot-logical %s\n" % shots["quests"]
    s += wheel(-30) + "dump\n"                                     # dump 3: the bottom
    s += wheel(-5) + "dump\n"                                      # dump 4: still the bottom
    s += wheel(40) + "dump\n"                                      # dump 5: the top again
    s += wheel(3) + "dump\n"                                       # dump 6: and no further
    s += "key Escape\nwait 1500\n"
    # Buy register.
    WHERE = "500 200"
    s += "click 534 230\nwait 2500\nclick 400 346\nexpect-window ui/ui_market.lua 5000\nwait 1500\n" + SUGAR + "expect-window ui/ui_buysell.lua 5000\nwait 800\n"
    s += wheel(1) + "lua print('PRICEPROBE', PadPrice())\n"
    s += wheel(2) + ex("GetLabel('count') == '3'", "GetLabel('count') == '0'")
    s += wheel(-1) + ex("GetLabel('count') == '2'", "GetLabel('count') == '0'")
    s += "screenshot-logical %s\n" % shots["buy"]
    s += wheel(-10) + ex("GetLabel('count') == '0' and GetLabel('subtotal') == ''", "GetLabel('count') == '0'")
    s += wheel(1000)
    s += ex("tonumber(GetLabel('count')) * PadPrice() <= Player.money and (tonumber(GetLabel('count')) + 1) * PadPrice() > Player.money",
            "GetLabel('count') == '0'")
    s += "key Escape\nwait 1500\nkey Escape\nwait 1500\n"
    # Sell register.
    s += "click 107 215\nwait 2500\nclick 400 346\nexpect-window ui/ui_shop.lua 5000\nwait 1500\n" + PRODUCT + "expect-window ui/ui_buysell.lua 5000\nwait 800\n"
    s += wheel(4) + ex("GetLabel('count') == '4'", "GetLabel('count') == '0'")
    s += wheel(100) + ex("GetLabel('count') == '10'", "GetLabel('count') == '0'")
    s += "screenshot-logical %s\n" % shots["sell"]
    s += wheel(-100) + ex("GetLabel('count') == '0'", "GetLabel('count') == '0'")
    s += "quit\n"
    return s


def titles_and_arrows(block):
    """The ten quest titles (None when the row is hidden) and whether scrollUp / scrollDown are shown, from one window dump."""
    lines = block.splitlines()
    arrows = {}
    rows = {}
    for i, l in enumerate(lines):
        m = re.match(r'\s*Button "(scrollUp|scrollDown)" .*', l)
        if m:
            arrows[m.group(1)] = " hidden " not in l
        m = re.match(r'\s*Button "quest(\d+)" .*', l)
        if m:
            title = None
            for t in lines[i + 1:i + 6]:
                mt = re.match(r'\s*Text "label\d" .*?label="([^"]*)"', t)
                if mt and " hidden " not in t:
                    title = mt.group(1)
            rows[int(m.group(1))] = None if " hidden " in l else title
    return [rows.get(n) for n in range(1, 11)], arrows.get("scrollUp"), arrows.get("scrollDown")


def run(tag, on):
    work = os.path.join(a.workdir, tag)
    os.makedirs(work)
    shots = {k: os.path.join(work, k + ".png") for k in ("quests", "buy", "sell")}
    path = os.path.join(work, "enhance.script")
    open(path, "w").write(script(on, shots))
    cmd = [a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--log", os.path.join(work, "engine.log"),
           "--script", path]
    if on:
        cmd += ["--config", "enhancements=1"]
    r = subprocess.run(cmd, cwd=work, capture_output=True, text=True, timeout=400)
    out = r.stdout
    open(os.path.join(work, "out.txt"), "w").write(out)
    if r.returncode != 0:
        errors.append("%s: exit %d, tail %r" % (tag, r.returncode, out[-600:]))
    for bad in ("[lua-error]", "[engine-error]", "[native-error]", "[native-warning]", "FAIL"):
        if bad in out:
            errors.append("%s: output contains %s" % (tag, bad))
    log = open(os.path.join(work, "engine.log"), errors="replace").read()
    want = "[enhancements] on (choc3)" if on else "[enhancements] off"
    if want not in log:
        errors.append("%s: no '%s' line" % (tag, want))
    if len(re.findall(r"^\[script\] ok expect-", out, flags=re.M)) < 10:
        errors.append("%s: too few expect-* lines passed" % tag)
    if on and not re.search(r"\[input\] wheel \d+ \d+ notches", log):
        errors.append("%s: no wheel input in the log" % tag)
    dumps = [d for d in re.split(r"(?=^\[windows\] modal depth)", out, flags=re.M) if d.startswith("[windows]")]
    if len(dumps) != 6:
        errors.append("%s: expected 6 window dumps, got %d" % (tag, len(dumps)))
        return shots
    d = [titles_and_arrows(x) for x in dumps]
    top, down1, bottom, bottom2, top2, top3 = d
    if not (top[0][0] and top[0][1] and top[1] is False and top[2] is True):
        errors.append("%s: the quest log does not open at the top with only the down arrow: %r" % (tag, top))
    if on:
        if down1[0][:9] != top[0][1:10] or down1[1] is not True:
            errors.append("%s: one notch down did not move the list by one row: %r" % (tag, down1))
        if bottom[2] is not False or bottom[1] is not True or None in bottom[0]:
            errors.append("%s: thirty notches down did not stop at the game's last position: %r" % (tag, bottom))
        if bottom2 != bottom:
            errors.append("%s: the list over-scrolled at the bottom: %r" % (tag, bottom2))
        for name, x in (("up to the top", top2), ("past the top", top3)):
            if x != top:
                errors.append("%s: the list is not at the top after %s: %r" % (tag, name, x))
    else:
        for name, x in (("down", down1), ("bottom", bottom), ("bottom2", bottom2), ("top2", top2), ("top3", top3)):
            if x != top:
                errors.append("%s: the quest log moved on a wheel turn with enhancements off (%s)" % (tag, name))
    return shots


def png_not_black(path):
    data = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(data):
        n, typ = struct.unpack(">I4s", data[pos:pos + 8])
        if typ == b"IDAT":
            idat += data[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw = zlib.decompress(idat)
    return sum(1 for b in raw if b) > len(raw) // 100


# ---- bound keys ----
PORT, MAP = "ui/portview.lua", "ui/mapview.lua"
BOOKS = {"I": "ui/inventory.lua", "R": "ui/ui_recipes.lua", "Q": "ui/ui_questlog.lua"}
ACTIONS = {"I": "inventory -> inventory", "R": "recipes -> recipes", "Q": "quest_log -> quest_log"}


def keys_script(on, shots):
    """The script, the top window expected at each dump and the expected [keys] press lines."""
    tops, presses = [], []
    s = [INTRO.replace("type Tester\nkey Return\n", "key i\nkey r\nkey q\nkey m\nwait 300\nkey Return\n"),
         'expect-lua 100 Player.name == "irqm"\n']

    def press(k, top, line=None, wait=1500):
        s.append("key %s\nwait %d\ndump\n" % (k, wait))
        tops.append(top)
        if line and on:
            presses.append(line)

    def books(view):
        for k in "IRQ":
            press(k.lower(), BOOKS[k] if on else view, ACTIONS[k])
            if on:
                s.append("screenshot-logical %s\n" % shots["%s_%s" % (k, "port" if view == PORT else "map")])
                if k == "R":  # the other bound keys find no button in the book
                    for other in "iqm":
                        press(other, BOOKS[k], wait=500)
                if k == "R":
                    press("Escape", view, "escape -> ok")
                    press("r", BOOKS[k], ACTIONS[k])
                    press("Escape", view, "escape -> ok")
                    press("r", BOOKS[k], ACTIONS[k])
                    press("r", view, "recipes -> ok")
                    continue
                press(k.lower(), view, ACTIONS[k].split()[0] + " -> ok")  # the same key closes
                continue
            press("Return", view)

    books(PORT)
    for n in range(2):
        press("m", MAP if on else PORT, "map_port -> port_map", wait=2500)
        if on:
            if n == 0:
                books(MAP)
            press("m", PORT, "map_port -> map_port", wait=2500)
    if on:
        # A trip: M presses the game's button, whose command does nothing while travelling.
        # No random traveller encounter on the way (the test's own stand-in for the roll), and money for the fare.
        s.append("lua capetown:Unlock() Player.money = 100000 local r = RandRange "
                 "RandRange = function(lo, hi) if lo == 1 and hi == 100 then return 100 end return r(lo, hi) end\n")
        press("m", MAP, "map_port -> port_map", wait=2500)
        # capetown's marker on the map.
        s.append("move 426 270\nwait 300\nclick 426 270\nexpect-lua 2000 gTravelActive\nwait 300\n")
        press("m", MAP, "map_port -> map_port", wait=200)
        s.append("expect-lua 100 gTravelActive\n")
        for k in "IRQ":  # short waits: the flight goes on between the dialogs
            press(k.lower(), BOOKS[k], ACTIONS[k], wait=600)
            if k == "R":
                press("Escape", MAP, "escape -> ok", wait=500)
            else:
                press(k.lower(), MAP, ACTIONS[k].split()[0] + " -> ok", wait=500)
            s.append("expect-lua 100 gTravelActive\n")
        s.append('expect-lua 20000 Player.portName == "capetown" and not gTravelActive\n')
        s.append("expect-window ui/portview.lua 3000\n")
    else:
        # The ledger's recipes button: Escape leaves the book open, as in the original.
        s.append("click 56 382\nexpect-window ui/ui_recipes.lua 5000\n")
        press("Escape", BOOKS["R"])
    s.append("quit\n")
    return "".join(s), tops, presses


def run_keys(tag, on):
    work = os.path.join(a.workdir, tag)
    os.makedirs(work)
    shots = {"%s_%s" % (k, v): os.path.join(work, "%s_%s.png" % (k, v)) for k in "IRQ" for v in ("port", "map")}
    text, tops, presses = keys_script(on, shots)
    path = os.path.join(work, "keys.script")
    open(path, "w").write(text)
    cmd = [a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--script", path]
    if on:
        cmd += ["--config", "enhancements=1"]
    r = subprocess.run(cmd, cwd=work, capture_output=True, text=True, timeout=400)
    out = r.stdout
    open(os.path.join(work, "out.txt"), "w").write(out)
    if r.returncode != 0:
        errors.append("%s: exit %d, tail %r" % (tag, r.returncode, out[-600:]))
    for bad in ("[lua-error]", "[engine-error]", "[native-error]", "[native-warning]", "FAIL"):
        if bad in out:
            errors.append("%s: output contains %s" % (tag, bad))
    got = []
    for block in re.split(r"(?=^\[windows\] modal depth)", out, flags=re.M):
        if block.startswith("[windows] modal depth"):
            got.append(re.findall(r'^  Modal "[^"]*" .*? script="([^"]*)"', block, flags=re.M)[-1])
    if got != tops:
        errors.append("%s: top windows %r, expected %r" % (tag, got, tops))
    lines = re.findall(r"^\[keys\] (\S+ -> \S+)$", out, flags=re.M)
    if lines != presses:
        errors.append("%s: key presses %r, expected %r" % (tag, lines, presses))
    if on and "[keys] inventory=I recipes=R quest_log=Q map_port=M factory_status=F yes=Y no=N" not in out:
        errors.append("%s: no boot line of the keys" % tag)
    if on:
        for k, p in shots.items():
            if not os.path.exists(p) or not png_not_black(p):
                errors.append("%s: the %s screenshot is missing or black" % (tag, k))


# The factory's Change Recipe button opens the book to select; it is hidden until a tutorial quest is done, so the test shows it.
FACTORY = ('lua zur_factory:MarkOwned()\nwait 300\nclick 428 255\nwait 2500\nclick 400 346\nexpect-window ui/ui_factory.lua 5000\n'
           'wait 1000\nlua EnableWindow("configure", true)\nlua print("STATE", Player.money, Player.factories.zur_factory.current, '
           'Player.factories.zur_factory.production)\nclick 415 336\nexpect-window ui/ui_recipes.lua 5000\nwait 1500\ndump\n'
           'key Escape\nwait 2000\ndump\nlua print("STATE", Player.money, Player.factories.zur_factory.current, '
           'Player.factories.zur_factory.production)\nquit\n')


def run_factory():
    work = os.path.join(a.workdir, "factory")
    os.makedirs(work)
    path = os.path.join(work, "factory.script")
    open(path, "w").write(INTRO + FACTORY)
    r = subprocess.run([a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--script", path,
                        "--config", "enhancements=1"], cwd=work, capture_output=True, text=True, timeout=400)
    out = r.stdout
    open(os.path.join(work, "out.txt"), "w").write(out)
    if r.returncode != 0 or "[lua-error]" in out or "FAIL" in out:
        errors.append("factory: exit %d, tail %r" % (r.returncode, out[-600:]))
    got = [re.findall(r'^  Modal "[^"]*" .*? script="([^"]*)"', b, flags=re.M)[-1]
           for b in re.split(r"(?=^\[windows\] modal depth)", out, flags=re.M) if b.startswith("[windows] modal depth")]
    if got != [BOOKS["R"], "ui/ui_factory.lua"]:
        errors.append("factory: Escape did not return from the selection book to the factory: %r" % got)
    state = re.findall(r"^STATE\t(.*)$", out, flags=re.M)
    if len(state) != 2 or state[0] != state[1]:
        errors.append("factory: Escape changed the factory or the money: %r" % state)
    if "[keys] escape" in out:
        errors.append("factory: the book's own Cancel should have answered Escape")


run_factory()
run_keys("keys_on", True)
run_keys("keys_off", False)

shots = run("on", True)
for k, p in shots.items():
    try:
        d = open(p, "rb").read()
        if struct.unpack(">II", d[16:24]) != (800, 600) or not png_not_black(p):
            errors.append("the %s screenshot is wrong" % k)
    except OSError as e:
        errors.append("no %s screenshot: %s" % (k, e))
run("off", False)

if errors:
    print("FAIL\n" + "\n".join(errors))
    sys.exit(1)
print("Chocolatier 3 enhancements OK (%s)" % a.dataset)
