# Sharper item pictures (hi-res items)

Status: built for items: slice A (levels and cache, `TextureCache::setDetailFolder`), slice B (`SdlRenderer::drawTexture` draws the
picked level; scenario `tests/check_hires_items.py`) and slice C (the switch: `Enhance.hiresFolder` in the three overlays, read by
`loadOverlay`, section 5). Not built: section 7 (`@2x` and `_big` for all images, user files, `drawGeometry` picking) and the Great
Chocolate Chase (no overlay).

## 1. Problem and what must not change

The games draw many item pictures at 32x32 (Chocolatier 1: 64x32) and also ship a larger `<name>_big.png`. When the window is scaled above 1, the small picture is stretched and looks soft. This optional enhancement draws the pixels of the big file in its place.

Must stay the same: window sizes, positions, hit tests, `dump` output, what the scripts see, and every pixel at output scale 1 (also for a picture a script enlarges: the rule is on the output scale, section 4). With the switch off (all automated runs), nothing changes.

It works below Lua: a script says `items/mint`, `BitmapWindow::loadTexture` (`src/ui/widgets/Widgets.cpp`) asks `TextureCache::load`, and the cache adds the sharper pixels. Native code that calls `load` gets it too.

## 2. What the data holds

Measured on local installs (archives parsed by a script following `docs/re/pfp.md`). Every statement in this section is a **fact** about those files unless marked.

| game | pairs | small -> big |
|---|---|---|
| Chocolatier 1 | 66 (products only), `item/` | 64x32 -> 128x64 |
| Chocolatier 2, Windows and Mac (byte-identical) | 116, `item/` | 32 -> 64 |
| Chocolatier 3, Windows and Mac (byte-identical) | 134, `items/` | 62 at 64, 72 at 128 |
| Reforged | 179, `items/` | 107 at 64, 72 at 128 |
| The Great Chocolate Chase | 0 | |

All are PNG to PNG, with no mask file and no sheet (`.xml`, `.anm`) of the same name. Outside these folders the only pair in any game is Reforged's `image/entername` (415x35 -> 415x60, not a scaled copy).

**Pair difference.** Reduce the big image to the small size (box average, premultiplied colour). Then take the mean absolute channel difference (0..255) over the pixels that either image covers:

- `ant` (Chocolatier 2): 46.0 (46.59 with the built check, which compares premultiplied colour and alpha). The big file shows three ants, the small one shows one.
- The worst good pair: Reforged `rosemary`, 16.8. Worst in the originals: 8.3 (Chocolatier 3 `cardamom`).
- Deliberately wrong pairs (item A small, item B big, all combinations in one game): at a limit of 24 between 1.1% (Reforged) and 9.1% (Chocolatier 1) pass. Those are the similar chocolates.

Seen by eye (the worst 6 to 20 pairs per game): only `ant` is a different picture. Many Chocolatier 2 and 3 big files have a dark outline that the small file lacks (`caramel`, `coffee`, `mint`). Reforged's big files are sharper versions of the same drawing.

## 3. Choice: extra levels, picked at draw time

The small texture stays the `Texture` everyone holds. It also carries sharper *detail levels*, and the renderer picks one for each draw.

Replacing the small texture's pixels (the starting idea) was rejected:

- The renderer filters with LINEAR and has no mipmaps (`SdlRenderer::upload`), so 128 -> 32 would skip pixels. Simulated mean error against a true area average: 3.16 with 128 px pixels, and about 2.4 for the small file merely because it is different art.
- Scale 1 would no longer show the original pixels, and every resize would need a new upload.
- The half-texel inset and hit masks would need care. With levels they do not.

Levels for a 4x file: 1x (small file), 2x (box average of the 4x file, premultiplied), 4x. For a 2x file: 1x, 2x. The 2x step matters: 128 -> 48 has error 2.01 directly, 1.11 through 64, and 5.31 for the stretched small file.

## 4. Types and ownership

- `gfx::Texture` gains `std::vector<std::shared_ptr<const Texture>> details_` (2x first) and a read accessor. Levels are ordinary textures, and they never have details of their own, so there is no cycle. The base owns its levels and they cannot outlive the uploader any more than the base can.
- The 2x or 4x level that is the shipped file **is** the cache entry for `x_big`, loaded through an internal path that does no pairing. If the game also asks for `x_big`, it gets the same GPU texture at its own full logical size. The derived 2x level is a `makeFromPixels` entry with the key `$detail:<path>`, so `trim` and `reuploadAll` already handle it.
- `width()`, `height()`, `pixelWidth()`, `pixelHeight()`, `path()` and the cache key of the base do not change. `alphaOf`, `loadMask`, `loadImage` (cursors, logo, colour mask) and `PulseSprite` read the small file as today.
- `TextureCache::setDetailFolder(std::string)`: empty (default) means off. `load` pairs only if all hold:
  1. the file lies directly in that folder, is a `.png`, has no mask and its base name does not end in `_big`;
  2. `<base>_big.png` exists (quiet check, no log);
  3. both sizes have the same whole ratio, 2 or 4, on both axes;
  4. the pair difference of section 2 is at most **24**.
  Otherwise the texture is plain. A failed decode or upload of the big file is also plain; only a different picture and an undecodable file are remembered for the session, an upload failure is tried again at the next load. Condition 4 is logged once (`[gfx] <big> is a different picture; not used`).
- `std::size_t pickDetail(const Texture&, RectF src, RectF dst, PointF scale)`: a pure function. Level 0 whenever the output scale itself (the larger of `scale.x` and `scale.y`) is at most `1 + 1/64`, so output scale 1 is the original pixels even for a picture a script enlarges (Reforged's recipe popup draws `items/unknown` at `scale=2`). Otherwise `ratio` is the larger of `|dst.w| * scale.x / width` and the same for height. Level 0 when `ratio <= 1 + 1/64`; otherwise the smallest level whose factor is at least `ratio`, else the largest. If `src` is not the whole texture, the answer is always level 0.
- `SdlRenderer::drawTexture` builds the same vertices from the **base** size (texture coordinates are 0..1, so they fit any level) and draws the picked level's handle. `drawGeometry` does not pick (no item picture uses it).

At output scale 1 no level is used. Scale 1.5 uses 2x, scale 2 uses 2x, scale 3 and 4 use 4x where it exists and else the 2x stretched. Lua `scale=0.75` at output 2 is ratio 1.5. Lua 0.5 at output 2 is ratio 1 and keeps the small file. High-DPI needs nothing special: `impl_->scale` is in output pixels. No code runs on resize.

Because a level is never drawn below half size, plain LINEAR is enough. The software renderer (headless only) filters rectangles with LINEAR but has no filter in its triangle code (`SDL_triangle.c`), so a rotated item is blocky there today and stays so.

## 5. The switch

It stays inside `enhancements.md`: the overlay sets a flag that native code reads, like `Enhance.smoothMoney`.

- `Enhance.hiresFolder = "item"` in `enhance_choc1.lua` and `enhance_choc2.lua`, `"items"` in `enhance_choc3.lua`.
- `loadOverlay` (`src/script/Enhancements.cpp`) reads it after both overlay files ran without error, and calls `ctx.wm.textures()->setDetailFolder` (guard null). `shutdownEnhancements` clears it. So no engine code names a game folder, and a broken overlay leaves it off.
- Boot order is safe: the cache is made at `App.cpp:510`, the switch is set at `App.cpp:633-641`, and `bootEnhancements` runs in the `ScriptHost` constructor before the entry script. Only `--test-scene` loads textures earlier, and they are not items.
- The Great Chocolate Chase has no overlay, no flag and no checkbox, as before.
- A change of the switch applies at the next start. The in-game switcher builds a new `Session` with a new cache, so it needs nothing.
- The web build has enhancements on, so it gets this too.

`enhancements.md` needs the new flag in section 5 and "installs no hook" wording extended to "and loads no extra pixels" (slice C).

## 6. Cost

- Big pixels for **every** pair loaded at once: 2.1 MB (Chocolatier 1), 1.9 (2), 5.5 (3), 6.2 (Reforged), plus about 1.1 MB GPU and 1.1 MB CPU for the derived 2x levels (72 files of 16 KB). In play only open screens hold them, because `trim` drops the rest.
- Decoding every big file with `stb_image` took 4 to 22 ms on the first run and 15 to 41 ms on the second (a Mac; noisy). The cost returns each time a screen with many items opens, and is paid at scale 1 too.
- Measured with the built check (Release, headless software renderer, scale 1, extra time for all item loads of a scripted session over the small files' own load, GPU upload not included): Chocolatier 1 80 loads 4.8 ms; Chocolatier 2 Windows 78 loads 2.9 ms; Chocolatier 2 Mac 78 loads 4.9 ms (9.6 cold); Chocolatier 3 Windows 62 loads 2.7 ms; Reforged 112 loads 15 to 38 ms.
- Pairs accepted by the built check: Chocolatier 1 66 of 66, Chocolatier 2 115 of 116 (`ant` refused), Chocolatier 3 134 of 134, Reforged 179 of 179.

## 7. `_big` for all images, and user-made files

The user asked about "if `x_big` exists, use it" for everything.

- **No shipped gain.** There is no usable pair outside the item folders. The rule would only serve files that users add.
- **`_big` is a poor name for that.** It is also a real asset with its own size: `GetAppearanceBig` draws `items/<name>_big` at full or given scale. Replacing `allspice_big` with a 256 px file would enlarge it on screen, and sharpening it would need `allspice_big_big`. Both meanings cannot share one suffix.
- **A separate suffix is clean.** No image in any game has `@` in its name. `x@2x.png` / `x@4x.png` beside the name `x` (so `allspice_big@2x.png` works too) would mean "same picture, more pixels", and an `@` file would win over a shipped `_big`.
- **Ant.** The engine does not know ant by name. Under the item rule, condition 4 rejects it, so Lua's `item/ant` keeps the small picture. A user's `ant@2x.png` would be used without any comparison, because the user chose it.
- **Where user files live.** `<userdir>/hires/<asset path>@2x.png`, read-only for the engine. It must be a separate index and not an `AssetFS` source: natives list folders (`AssetFS::list`, `listBySuffix`), so extra files there could change behaviour. Placing files in the game install is possible for the user but should not be required. The web build has no such folder.
- **Size authority.** Always the original small file, so it must still be decoded (its pixels are level 0). A user file of any other ratio is refused and logged.

What general images need beyond items:

| issue | finding |
|---|---|
| sheets, split9, cropped frames | same vertices and 0..1 coordinates, so frame rectangles and the half-texel inset stay right. Drop the whole-texture rule; a level cannot bleed across frames, because the inset is at least one level pixel and the box average follows base-pixel borders |
| JPG + `.mask.png`, explicit masks | the masks are merged only at equal size (`TextureCache::loadPixels`), so an upscaled JPG would lose its transparency: the user file must be a PNG with alpha and replace both |
| hit masks, `alphaOf` | keep reading the original files |
| Great Chocolate Chase | it draws sprites through `drawGeometry` (`VSprite.cpp`, `TiledObject.cpp`, `KDial.cpp`), so picking must be added there from the vertices |
| `loadImage` users, `makeFromPixels` | logo, colour mask, cursors stay at 1x |
| GPU limits | largest side today 1020 in the originals, 2656 in Reforged (4x = 10624, above an 8192 limit). Upload failure falls back to 1x |
| memory, time | an 800x600 background is 1.8 MB, 7.3 at 2x and 29 at 4x. Every image of Chocolatier 3 together: 209 MB at 1x, so 4x only works because `trim` drops closed screens. Decoding a 4x background on a screen change could be a visible hitch (estimate) |

**Recommendation:** build the item feature now. Leave out `_big` for everything. Keep `@2x` / `@4x` as a possible later step: the levels and the picker are the same, and the extra is the second index, the mask rule, `drawGeometry`, and documentation, about the size of the item feature again.

## 8. Slices

| slice | files | after |
|---|---|---|
| A. levels and cache | `gfx/Texture.h`, `gfx/TextureCache.{h,cpp}`, `gfx/Detail.{h,cpp}` (pair difference, 2x box average, `pickDetail`), `tests/test_gfx.cpp`, `CMakeLists.txt` | - |
| B. renderer | `platform/SdlRenderer.cpp`, a headless scenario test | A |
| C. switch and text | `script/Enhancements.cpp`, `lua/enhance_choc{1,2,3}.lua`, `tests/test_enhance.cpp`, `docs/design/enhancements.md` | A |

A first. Then B and C in parallel: they share no files. A to C each leave the suite green, and the feature is invisible until C.

## 9. Tests (synthetic images, made in the test or in `tests/assets/`)

1. Cache: 32/64, 32/128 and 64x32/128x64 pairs get levels; base `width`, `height`, `path`, `alphaOf` unchanged. No levels: folder unset, other folder, ratio 3, unequal axes, missing big, mask, `x_big` itself, different picture.
2. The same `Texture` pointer serves `x_big` and the level; `trim` frees both; `reuploadAll` renews both; a failing upload leaves a plain texture.
3. Pair difference: 0 for a box-reduced copy, above 24 for another shape; transparent pixels of any colour do not count.
4. `pickDetail` at ratios 0.5, 1, 1.01, 1.5, 2, 3, 4 and 6 with one and two levels; a cropped `src` gives 0.
5. Scenario: one synthetic item through `--headless --scale 2`: pixels differ from the switch-off run, and at `--scale 1` the PNGs are equal; `dump` equal in all four runs.
6. Enhancements: flag off, missing, wrong type and broken overlay leave the folder empty; destroying the host clears it.

## 10. Risks and left out

- A mod that recolours one file of a pair slightly (below 24) shows the other file's look when scaled up. A very different recolour is caught.
- The picture changes character when the threshold is crossed (the outlines). No item picture is known to animate its scale across it, but Reforged's scripts were not searched for that.
- Edge colour: 91% (Chocolatier 3) and 67% (Reforged) of the hidden pixels next to opaque ones in the big files have a very different colour. LINEAR with straight alpha then gives a thin rim. The small files are similar (91% and 59%), so the rim only gets thinner. Not changed.
- Not done: mipmaps, loading on first need, background decoding, a list of names.
