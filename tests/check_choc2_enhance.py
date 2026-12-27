"""Chocolatier 2 enhancements: the mouse wheel on the ledger and the number pad (docs/design/enhancements.md section 5).

One fresh Story game reaches the San Francisco port (the tutor dialogs popped as in check_choc2_ledger.py); the script gives the
player money and 40 messages, then turns the wheel (`wheel X Y N`, N signed, positive up) in each place:

- ledger messages tab: the pointer over the book. Up presses scroll_up (seven lines a notch, down to line 1), down scroll_down (back
  up to the last page, where the game hides the arrow and nothing more happens);
- ledger inventory tab (three of every raw ingredient, more than one page): down moves inventoryTop by a page, up returns to 1, and up
  again stays at 1;
- the buy pad (Ferry Market, sugar at $30): up adds notches to the field and the subtotal follows, down subtracts, never below 0;
- the sell pad (Shop, ten of a product): a wheel up past the stock stops at the stock (the pad's own clamp).

It runs twice: with `--config enhancements=1` every step above changes the value, and with the default (automated runs are off)
the same wheel turns change nothing. Asserts: exit 0, no [lua-error] / [engine-error] / [native-error] / [native-warning], every
`expect-*` line ok, the `[enhancements]` line of each run, and (enhancements on) screenshots that are 800x600 and not black.

A second pair of runs covers the bound keys (docs/design/keybinds.md): the player name is typed with the four letters; I and Q
switch the ledger to its inventory and messages tabs and R opens the recipe book, on the port and on the map; with the book open
the other keys do nothing; M switches between port and map, twice in a row; during a trip M does nothing, I, Q and R still act
and the trip arrives. With the switch off the same keys do nothing.

Escape (section 10) closes the recipe book, on the port, on the map and during a trip, and no pause dialog opens; with the
switch off it leaves the book open. A further run opens the book from the factory's Change Recipe: Escape leaves it with the
factory's product and rate and the money unchanged."""
import argparse, os, re, shutil, struct, subprocess, sys, zlib

ap = argparse.ArgumentParser()
ap.add_argument("--openconche", required=True)
ap.add_argument("--assets", required=True)
ap.add_argument("--workdir", required=True)
a = ap.parse_args()
shutil.rmtree(a.workdir, ignore_errors=True)
os.makedirs(a.workdir)
errors = []

POP = "lua DoPopModal('sf_tutor'); DoPopModal('simplelogo'); DoPopModal('ui/recipebook.lua'); DoPopModal('ui/medal_award.lua')\nwait 800\n"


def script(on, shots):
    def ex(expr_on, expr_off):
        return "expect-lua 100 " + (expr_on if on else expr_off) + "\n"

    s = ("expect-window ui/mainmenu.lua 20000\nwait 1500\nclick 400 345\nexpect-window ui/entername.lua 5000\nwait 500\ntype Tester\n"
         "key Return\nwait 2000\nwait 10000\nclick 400 300\nexpect-window ui/portview.lua 5000\nwait 1500\n"
         + POP * 14 + "expect-dump 5000 modal depth 2\nwait 2500\n")
    s += "lua gSim:AdjustMoney(5000); gSim.rank = 1; gSim.weeks = 1\n"
    s += "lua for i = 1, 40 do gSim:Message('Test message number ' .. i) end; gSim:FlushMessages()\nwait 1000\n"
    # The messages tab is rebuilt by leaving and coming back; it opens on the last page.
    s += "click 705 410\nwait 500\nclick 340 410\nwait 800\n"
    s += "expect-lua 100 gSim.messageTop == 24\n"
    s += "wheel 500 480 1\nwait 300\n" + ex("gSim.messageTop == 17", "gSim.messageTop == 24")
    s += "wheel 500 480 -1\nwait 300\n" + "expect-lua 100 gSim.messageTop == 24\n"
    s += "wheel 500 480 2\nwait 300\n" + ex("gSim.messageTop == 10", "gSim.messageTop == 24")
    s += "screenshot-logical {messages}\n"
    s += "wheel 500 480 9\nwait 300\n" + ex("gSim.messageTop == 1", "gSim.messageTop == 24")
    s += "wheel 500 480 1\nwait 300\n" + ex("gSim.messageTop == 1", "gSim.messageTop == 24")
    s += "wheel 500 480 -1\nwait 300\n" + ex("gSim.messageTop == 8", "gSim.messageTop == 24")
    s += "wheel 500 480 -9\nwait 300\n" + "expect-lua 100 gSim.messageTop == 24\n"
    # The factories tab has no arrows: nothing moves.
    s += "click 470 410\nwait 500\nwheel 500 480 1\nwait 300\nclick 340 410\nwait 500\nexpect-lua 100 gSim.messageTop == 24\n"
    # Inventory tab with more than a page.
    s += ("lua for _, i in pairs(LItem._ByName) do if not i.recipe then i.inventory = 3 end end; gSim:InventoryChanged()\n"
          "click 705 410\nwait 600\nexpect-lua 100 gSim.inventoryTop == 1\n")
    s += "wheel 500 480 -1\nwait 300\n" + ex("gSim.inventoryTop > 1", "gSim.inventoryTop == 1")
    s += "screenshot-logical {inventory}\n"
    s += "wheel 500 480 1\nwait 300\nexpect-lua 100 gSim.inventoryTop == 1\n"
    s += "wheel 500 480 1\nwait 300\nexpect-lua 100 gSim.inventoryTop == 1\n"
    # The buy pad.
    s += ("click 575 194\nexpect-window ui/marketui.lua 5000\nwait 800\nclick 320 185\nexpect-window ui/buysell.lua 5000\nwait 600\n"
          "expect-lua 100 gNumberPadTarget == 'sugar'\n")
    s += "wheel 400 300 3\nwait 200\n" + ex("GetLabel('sugar') == '3'", "GetLabel('sugar') ~= '3'")
    if on:
        s += "expect-label subtotal 3 x $30 = $90\n"
    s += "wheel 400 300 -1\nwait 200\n" + ex("GetLabel('sugar') == '2'", "GetLabel('sugar') ~= '2'")
    if on:
        s += "expect-label subtotal 2 x $30 = $60\n"
    s += "screenshot-logical {buy_pad}\n"
    s += "wheel 400 300 -10\nwait 200\n" + ex("GetLabel('sugar') == '0'", "GetLabel('sugar') ~= '0'")
    s += "wheel 400 300 50\nwait 200\n" + ex("GetLabel('sugar') == '50'", "GetLabel('sugar') ~= '50'")
    s += "key Escape\nwait 600\nclick 660 268\nwait 1500\n"
    # The sell pad.
    s += ("lua for _, i in pairs(LItem._ByName) do if i.recipe and not prod then prod = i end end; prod.inventory = 10; "
          "gSim:InventoryChanged()\nwait 500\n"
          "click 646 275\nexpect-window ui/chartalk.lua 5000\nwait 800\nclick 300 303\nexpect-window ui/shopui.lua 5000\nwait 800\nclick 403 150\nexpect-window ui/buysell.lua 5000\nwait 600\n")
    s += "wheel 400 300 4\nwait 200\n" + ex("GetLabel(gNumberPadTarget) == '4'", "GetLabel(gNumberPadTarget) ~= '4'")
    s += "wheel 400 300 50\nwait 200\n" + ex("GetLabel(gNumberPadTarget) == '10'", "GetLabel(gNumberPadTarget) ~= '10'")
    s += "screenshot-logical {sell_pad}\n"
    s += "wheel 400 300 -50\nwait 200\n" + ex("GetLabel(gNumberPadTarget) == '0'", "GetLabel(gNumberPadTarget) ~= '0'")
    s += "quit\n"
    return s.format(**shots)


def run(tag, on):
    work = os.path.join(a.workdir, tag)
    os.makedirs(work)
    path = os.path.join(work, "enhance.script")
    shots = {k: os.path.join(work, k + ".png") for k in ("messages", "inventory", "buy_pad", "sell_pad")}
    open(path, "w").write(script(on, shots))
    cmd = [a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--log", os.path.join(work, "engine.log"),
           "--script", path]
    if on:
        cmd += ["--config", "enhancements=1"]
    r = subprocess.run(cmd, cwd=work, capture_output=True, text=True, timeout=300)
    out = r.stdout
    open(os.path.join(work, "out.txt"), "w").write(out)
    if r.returncode != 0:
        errors.append("%s: exit %d, tail %r" % (tag, r.returncode, out[-600:]))
    for bad in ("[lua-error]", "[engine-error]", "[native-error]", "[native-warning]", "FAIL"):
        if bad in out:
            errors.append("%s: output contains %s" % (tag, bad))
    log = open(os.path.join(work, "engine.log"), errors="replace").read()
    want = "[enhancements] on (choc2)" if on else "[enhancements] off"
    if want not in log:
        errors.append("%s: no '%s' line" % (tag, want))
    if len(re.findall(r"^\[script\] ok expect-", out, flags=re.M)) < 20:
        errors.append("%s: too few expect-* lines passed" % tag)
    if on and not re.search(r"\[input\] wheel \d+ \d+ notches", log):
        errors.append("%s: no wheel input in the log" % tag)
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
PORT, MAP, BOOK = "ui/portview.lua", "ui/map.lua", "ui/recipebook.lua"
NEW_GAME = ("expect-window ui/mainmenu.lua 20000\nwait 1500\nclick 400 345\nexpect-window ui/entername.lua 5000\nwait 500\n"
            "key i\nkey r\nkey q\nkey m\nwait 300\ndump\nkey Return\nwait 2000\nwait 10000\nclick 400 300\n"
            "expect-window ui/portview.lua 5000\nwait 1500\n" + POP * 14 + "expect-dump 5000 modal depth 2\nwait 2500\n")


def keys_script(on, shots):
    """The script, the (top window, ledger tab) expected at each dump and the expected [keys] press lines."""
    states, presses = [("ui/entername.lua", None)], []
    s = [NEW_GAME]

    def step(command, top, tab, line=None, wait=800):
        s.append("%s\nwait %d\ndump\n" % (command, wait))
        states.append((top, None if top == BOOK else tab))
        if line and on:
            presses.append(line)

    def view_keys(view, tag):
        """I, Q and R in one view, from the factories tab; the ledger is left on messages."""
        step("click 470 410", view, "factories")
        step("key i", view, "inventory" if on else "factories", "inventory -> btn_inventory")
        if on:
            s.append("screenshot-logical %s\n" % shots["inventory_" + tag])
        step("key q", view, "messages" if on else "factories", "quest_log -> btn_messages")
        step("key f", view, "factories", "factory_status -> btn_factories")
        step("key q", view, "messages" if on else "factories", "quest_log -> btn_messages")
        step("key r", BOOK if on else view, "factories", "recipes -> recipe", wait=1200)
        if on:
            s.append("screenshot-logical %s\n" % shots["recipes_" + tag])
            for k in "iqm":
                step("key " + k, BOOK, None, wait=300)
            step("key Escape", view, "messages", "escape -> close")
            step("key r", BOOK, None, "recipes -> recipe", wait=1200)
            step("key Escape", view, "messages", "escape -> close")
            step("key r", BOOK, None, "recipes -> recipe", wait=1200)
            step("key r", view, "messages", "recipes -> close")

    view_keys(PORT, "port")
    if on:
        step("key m", MAP, "messages", "map_port -> to_map", wait=1500)
        view_keys(MAP, "map")
        step("key m", PORT, "messages", "map_port -> to_port", wait=1500)
        step("key m", MAP, "messages", "map_port -> to_map", wait=1500)
        step("key m", PORT, "messages", "map_port -> to_port", wait=1500)
        # A trip to New York: the Port button is hidden until it ends.
        step("key m", MAP, "messages", "map_port -> to_map", wait=1500)
        s.append("move 205 88\nwait 500\nclick 205 88\nwait 200\nexpect-lua 100 StillTravelling()\n")
        step("key m", MAP, "messages", wait=100)
        step("key i", MAP, "inventory", "inventory -> btn_inventory", wait=100)
        step("key q", MAP, "messages", "quest_log -> btn_messages", wait=100)
        step("key r", BOOK, None, "recipes -> recipe", wait=300)
        step("key Escape", MAP, "messages", "escape -> close", wait=100)
        s.append("expect-window ui/portview.lua 8000\n")
    else:
        step("key m", PORT, "factories")
        step("click 192 417", MAP, "factories", wait=1500)
        view_keys(MAP, "map")
        step("key m", MAP, "factories")
        # The ledger's Recipes button: Escape leaves the book open, as in the original.
        step("click 120 410", BOOK, None, wait=1500)
        step("key Escape", BOOK, None)
    s.append("quit\n")
    return "".join(s), states, presses


def top_state(block):
    """The top modal's script and the shown ledger tab in it, from one window dump."""
    top = re.split(r'(?=^  Modal ")', block, flags=re.M)[-1]
    m = re.match(r'  Modal "[^"]*" .*? script="([^"]*)"', top)
    tabs = [t.group(1) for t in re.finditer(r'^\s*DynamicWindow "(messages|factories|inventory)" [^\n]*', top, flags=re.M)
            if " hidden " not in t.group(0)]
    return (m.group(1) if m else None, tabs[0] if tabs else None)


def run_keys(tag, on):
    work = os.path.join(a.workdir, tag)
    os.makedirs(work)
    shots = {"%s_%s" % (k, v): os.path.join(work, "%s_%s.png" % (k, v)) for k in ("inventory", "recipes") for v in ("port", "map")}
    text, states, presses = keys_script(on, shots)
    path = os.path.join(work, "keys.script")
    open(path, "w").write(text)
    cmd = [a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--script", path]
    if on:
        cmd += ["--config", "enhancements=1"]
    r = subprocess.run(cmd, cwd=work, capture_output=True, text=True, timeout=300)
    out = r.stdout
    open(os.path.join(work, "out.txt"), "w").write(out)
    if r.returncode != 0:
        errors.append("%s: exit %d, tail %r" % (tag, r.returncode, out[-600:]))
    for bad in ("[lua-error]", "[engine-error]", "[native-error]", "[native-warning]", "FAIL"):
        if bad in out:
            errors.append("%s: output contains %s" % (tag, bad))
    blocks = [b for b in re.split(r"(?=^\[windows\] modal depth)", out, flags=re.M) if b.startswith("[windows]")]
    got = [top_state(b) for b in blocks]
    if got != states:
        errors.append("%s: (window, tab) %r, expected %r" % (tag, got, states))
    if not blocks or not re.search(r'TextEdit "namefield" [^\n]*label="irqm"', blocks[0]):
        errors.append("%s: the letters did not arrive in the name field" % tag)
    lines = re.findall(r"^\[keys\] (\S+ -> \S+)$", out, flags=re.M)
    if lines != presses:
        errors.append("%s: key presses %r, expected %r" % (tag, lines, presses))
    if on:
        for k, p in shots.items():
            if not os.path.exists(p) or not png_not_black(p):
                errors.append("%s: the %s screenshot is missing or black" % (tag, k))


# Brickhouse Square's factory: the keeper's OK, then Change Recipe on the status dialog opens the book to select. The status
# dialog is hidden under the book, where expect-window does not find it, so the dumps check the windows.
FACTORY_STATE = 'lua print("STATE", gSim.money, gFac.product.name, gFac.rate)\n'
FACTORY = ("lua gFac=LBuilding:ByName('sf_factory')\nclick 190 300\nwait 2000\nclick 300 303\n"
           "expect-window ui/factory_status.lua 5000\nwait 800\n" + FACTORY_STATE +
           "click 197 200\nwait 2000\ndump\nkey Escape\nwait 1500\ndump\n" + FACTORY_STATE +
           "quit\n")


def run_factory():
    work = os.path.join(a.workdir, "factory")
    os.makedirs(work)
    path = os.path.join(work, "factory.script")
    open(path, "w").write(NEW_GAME + FACTORY)
    r = subprocess.run([a.openconche, "--headless", "--assets", a.assets, "--userdir", os.path.join(work, "user"), "--script", path,
                        "--config", "enhancements=1"], cwd=work, capture_output=True, text=True, timeout=300)
    out = r.stdout
    open(os.path.join(work, "out.txt"), "w").write(out)
    if r.returncode != 0 or "[lua-error]" in out or "FAIL" in out:
        errors.append("factory: exit %d, tail %r" % (r.returncode, out[-600:]))
    blocks = [b for b in re.split(r"(?=^\[windows\] modal depth)", out, flags=re.M) if b.startswith("[windows]")]
    got = [top_state(b)[0] for b in blocks[-2:]]
    if got != [BOOK, "ui/factory_status.lua"]:
        errors.append("factory: Escape did not return from the selection book to the factory: %r" % got)
    state = re.findall(r"^STATE\t(.*)$", out, flags=re.M)
    if len(state) != 2 or state[0] != state[1]:
        errors.append("factory: Escape changed the factory or the money: %r" % state)
    if "[keys] escape -> close" not in out:
        errors.append("factory: Escape did not press Close")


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
print("Chocolatier 2 enhancements OK")
