"""Hi-res item pictures through the renderer (docs/design/hires-items.md section 9 item 5).

A synthetic Chocolatier 2 style fixture (tests/assets/hires: `item/mint` 32x32 with `item/mint_big` 64x64, `item/plain` with
no big file) is shown headless four ways: output scale 1 and 2, each with `--config enhancements=1` and without.
Asserts: exit 0 and no errors; `dump` identical in all four runs (sizes and positions never change); at scale 1 the two PNGs
are identical; at scale 2 they differ inside the `mint` picture and nowhere else (the `plain` picture, which has no sharper
file, and the rest of the frame are pixel-identical); the half-size `mint` (ratio 1) is unchanged too. `mint_big2` draws `mint` at Lua scale 2: at output scale 1 it must
stay pixel-equal (the sharper level is for output scales above 1 only), at scale 2 it differs."""
import argparse, os, re, struct, subprocess, sys, zlib

ap = argparse.ArgumentParser()
ap.add_argument("--openconche", required=True)
ap.add_argument("--assets", required=True)
ap.add_argument("--workdir", required=True)
a = ap.parse_args()
os.makedirs(a.workdir, exist_ok=True)
errors = []


def read_png(path):
    data = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(data):
        n, typ = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if typ == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and ctype in (2, 6)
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
            l = line[i - bpp] if i >= bpp else 0
            u = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + l) & 255
            elif f == 2: line[i] = (line[i] + u) & 255
            elif f == 3: line[i] = (line[i] + (l + u) // 2) & 255
            elif f == 4:
                p = l + u - c
                pa, pb, pc = abs(p - l), abs(p - u), abs(p - c)
                line[i] = (line[i] + (l if pa <= pb and pa <= pc else (u if pb <= pc else c))) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, bpp, rows


def run(scale, on):
    tag = "s%d_%s" % (scale, "on" if on else "off")
    work = os.path.join(a.workdir, tag)
    os.makedirs(work, exist_ok=True)
    png = os.path.join(work, "frame.png")
    script = os.path.join(work, "hires.script")
    open(script, "w").write("wait 300\ndump\nscreenshot %s\nquit\n" % png)
    cmd = [a.openconche, "--headless", "--game", "choc2", "--assets", a.assets, "--userdir", os.path.join(work, "user"),
           "--log", os.path.join(work, "engine.log"), "--scale", str(scale), "--script", script]
    if on:
        cmd += ["--config", "enhancements=1"]
    r = subprocess.run(cmd, cwd=work, capture_output=True, text=True, timeout=120)
    out = r.stdout + r.stderr
    if r.returncode != 0:
        errors.append("%s: exit %d, tail %r" % (tag, r.returncode, out[-400:]))
    for bad in ("[lua-error]", "[engine-error]", "[native-error]", "FAIL"):
        if bad in out:
            errors.append("%s: output contains %s" % (tag, bad))
    log = open(os.path.join(work, "engine.log"), errors="replace").read()
    want = "[enhancements] on (choc2)" if on else "[enhancements] off"
    if want not in log:
        errors.append("%s: no '%s' line" % (tag, want))
    tree = out[out.find("[windows]"):]
    tree = "\n".join(l for l in tree.splitlines() if not l.startswith(("[screenshot]", "[app]", "[save]", "[text]")))
    return tree, read_png(png)


runs = {(s, on): run(s, on) for s in (1, 2) for on in (False, True)}

trees = {k: v[0] for k, v in runs.items()}
if "mint_half" not in trees[(1, False)] or "rect=100,100,32,32" not in trees[(1, False)]:
    errors.append("the dump does not show the fixture's pictures")
if len(set(trees.values())) != 1:
    errors.append("dump differs between the four runs")

w1, h1, _, off1 = runs[(1, False)][1]
_, _, _, on1 = runs[(1, True)][1]
if (w1, h1) != (800, 600) or off1 != on1:
    errors.append("scale 1: the PNGs differ (or are not 800x600)")

w2, h2, _, off2 = runs[(2, False)][1]
w2b, h2b, _, on2 = runs[(2, True)][1]
if (w2, h2) != (1600, 1200) or (w2b, h2b) != (w2, h2):
    errors.append("scale 2: unexpected PNG size")
else:
    bpp = len(off2[0]) // w2
    diff = [(x, y) for y in range(h2) for x in range(w2)
            if off2[y][x * bpp:x * bpp + bpp] != on2[y][x * bpp:x * bpp + bpp]]
    if not diff:
        errors.append("scale 2: switching on changed no pixel")
    else:
        xs, ys = [p[0] for p in diff], [p[1] for p in diff]
        box = (min(xs), min(ys), max(xs), max(ys))
        # `mint` is at logical 100,100 size 32x32: output 200..264.
        # `mint_big2` is at logical 400,100 size 64x64: output 800..928, 200..328.
        def inside(x, y):
            return (200 <= x < 264 and 200 <= y < 264) or (800 <= x < 928 and 200 <= y < 328)
        if any(not inside(x, y) for x, y in diff):
            errors.append("scale 2: pixels differ outside the mint pictures: %s" % (box,))
        if not any(800 <= x < 928 for x, _ in diff):
            errors.append("scale 2: the enlarged mint did not change")
        print("scale 2: %d pixels differ, within %s" % (len(diff), box))

if errors:
    print("FAIL\n" + "\n".join(errors))
    sys.exit(1)
print("hi-res items scenario OK")
