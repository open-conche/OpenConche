# In-memory cache of loose game files

Status: built.

## 1. Problem and decision

Reopening a screen reads nearly all its files again: `TextureCache::trim()` drops the pictures of a closed window, and
`dofile` reads its script every time. Where opening a file is slow (a synced folder, a scanner that checks every open,
a slow disk) the game stops for seconds each time. Vanilla installs are hardly affected, because `assets.pfp` is held in
memory; Reforged ships about 2,750 loose files.

**Decision.** `AssetFS` keeps each loose file's bytes after the first successful read, for the rest of the run. A hit
touches no disk: no open, no date or size check. `--no-file-cache` turns it off, for people who edit game files while
playing. `--cheatmode` does not imply it. There is no warm-up and no background loading.

**What scripts see.** The same bytes, results and errors, as long as nobody edits the files during the run.

**What it does not fix.** The first visit to a screen costs as much as without the cache. Measured headless on Reforged
in one run (new Story game, opening dialogs, port, then each screen twice), sounds excluded:

| phase | file opens | of these, first time | first-time size |
|---|---|---|---|
| boot to main menu | 125 | 102 | 5.6 MB |
| Story to the port, with the opening dialogs | 106 | 82 | 0.9 MB |
| Recipes, 1st / 2nd visit | 53 / 47 | 46 / 0 | 0.3 MB |
| Quests, 1st / 2nd visit | 28 / 28 | 19 / 0 | 0.2 MB |
| Ingredients (`ui_catalogue`), 1st / 2nd visit | 51 / 50 | 30 / 0 | 0.3 MB |

With 100 ms per open, the first Recipes visit still takes about 4.6 s instead of 5.3 s, and Story about 8 s instead of
10.6 s. Later visits drop from about 4.7 s to nothing.

## 2. Where it lives

In `AssetFS`, between the index lookup and `AssetSource::read`. `AssetFS` already knows which reads are index files and
which are real paths, it does the slow-read timing, and any fake `AssetSource` can test it. (In `DirectorySource`,
callers could not opt out without changing the source interface; a wrapping source would repeat the index.)

```cpp
// AssetSource.h
virtual bool inMemory() const { return false; }  // read() never touches the disk: nothing to gain from caching
// PfpSource: return lazyPath_.empty();

// AssetFS.h, public
void enableFileCache();  // off by default; call once, before any other thread reads
// Neither looks in the cache nor adds to it: for callers that keep the bytes themselves (sounds, fonts).
std::optional<Bytes> readFileUncached(std::string_view path) const;
struct FileCacheStats { bool on; std::size_t files, bytes, reads; };
FileCacheStats fileCacheStats() const;

// AssetFS.h, private
bool cacheOn_ = false;
mutable std::mutex cacheMutex_;  // guards the two below
mutable std::unordered_map<std::string, Bytes> cache_;  // by index key (normalize()); entries never change or go away
mutable std::size_t reads_ = 0;  // readFile() calls that went to a source that is not inMemory(), cache on or off
```

`readFile` keeps its signature. For a name found in the index:

1. If the cache is on and the source is not `inMemory()`: lock, look up the key, take a pointer to the entry, unlock.
   On a hit, return a copy. The pointer stays valid because entries are never replaced or erased.
2. On a miss, read from the source with no lock held.
3. If that succeeded, lock and `emplace` a copy. If two threads read the same file at once, the first one's entry stays.

**Not cached**
- `user:` files and `::` names that exist on disk. `::assets/x` that falls back to the index is cached like `x`.
- **Sounds.** Every sound goes through the one loader lambda in `Session::setup` (`App.cpp`), which switches to
  `readFileUncached`. `SoundCache` keeps PCM and raw bytes for the run and also remembers missing files. The prefetch
  worker does not keep raw bytes, so a sound can be read at most twice (once there, once by a later `bytes()`).
- **Fonts.** `FontCache::get` also switches to `readFileUncached`: it keeps every font's bytes for the run, and
  Reforged's Chinese, Japanese and Korean fonts are 12 to 31 MB each.
- `assets.pfp` entries (`inMemory()`). `CadSource` holds only audio, which is covered by the sound rule.

**Threads.** The only second thread is the audio prefetch worker, and it uses `readFileUncached`, so it never touches the
cache. The mutex stays anyway: `readFile` is const and safe from any thread today, and an uncontended lock costs nothing
next to a read.

**Lifetime.** The switcher ends the `Session` and `main` starts a new one with a new `AssetFS`, so switching games frees
the cache. The flag is in `Options`, which `takeReboot` carries over.

**The flag.** `Options::fileCache = true`; `--no-file-cache` clears it. `Session::setup` calls `enableFileCache()` right
after a successful mount. The finder's probe and the unit tests build their own `AssetFS` and get no cache.

**Copying on a hit** is fine. A whole Recipes visit copies about 0.3 MB and the largest file read again, a string table,
is about 2 MB; decoding the PNGs costs far more. Returning shared bytes would change every caller for no visible gain.

## 3. Memory: no limit

- All of Reforged without sounds, fonts and translations is 89 MB. A translation adds about 3 MB for each language
  chosen during the run. The session above held 7 MB.
- That worst case needs every picture in the game to be shown in one run. A limit would need eviction, which would bring
  the pauses back and make entry lifetimes harder.
- **Web build: off** (`#ifndef __EMSCRIPTEN__` around the call). The data package is already in memory there, so a
  cache would only double it.

## 4. Edge cases

- **Missing files.** The index answers plain names with no disk access, and still does. Only `user:` and `::` names
  check the disk.
- **Failed or short read.** `readWholeFile` returns `nullopt`, nothing is stored, and the next request tries again.
- **File being written during its first read.** If the size seen at open was read in full, those bytes stay for the run.
  Restart to get the new ones. An empty file is a valid entry.
- **Who expects a second read to see new data?** The engine writes only below the user folder, and Reforged's
  `WriteToFile` goes there too. Language switching reads different paths (`languages/<lang>/`). `--run` and F9 read their
  file without `AssetFS`. No scenario test edits assets during a run. The only users are Reforged's dev toolbar buttons
  "Reload Current Port" (`dofile` of the port script) and the string reload in `dev/dev_utils.lua`: with the cache on
  they run again on the old text.
- **What the flag does not do.** It gives a fresh read whenever the game asks for a file, nothing more. Pictures still on
  screen, fonts and sounds keep their loaded copy, and a file added after the start is not in the index until a restart.
- **`[io] slow read`.** The timer stays around the whole call in both read functions. A slow first read logs its line
  and hits log nothing, so with the cache a file normally appears once per run. The existing test is unaffected (the
  cache is off by default, and it reads each file once).

## 5. What the user sees

- After the `[assets]` line, `[io] loose files are kept in memory after the first read (--no-file-cache rereads them)`,
  or `[io] file cache off (--no-file-cache)`. Not printed on the web.
- The diagnostics report (F10, script command `diag`) gets
  `file cache: on, 277 files, 6853 KB, 277 disk reads (sounds and fonts not counted)`.
- `--help`, and in `AGENTS.md`: the option list, "Play-testing fast" (editing game files needs the flag, also with
  `--cheatmode`) and the slow-read line under "Diagnosing a hang".

## 6. Slices

1. `inMemory()`, the cache, `readFileUncached` and the stats, with the unit tests. Nothing turns it on yet.
2. The flag, `enableFileCache()` in `setup`, the sound and font call sites, the log line, the report line, the docs and
   the scenario test.

## 7. Tests

`tests/test_assets.cpp`, with a fake source that counts reads per path:
- Cache on: a second read, also with other case or slashes, gives equal bytes and no second source read.
- Cache off (the default): every read reaches the source.
- A source that fails once: `nullopt`, then a real read, then hits.
- `readFileUncached` always reaches the source and adds nothing to the cache.
- An `inMemory()` source adds nothing. `user:` files are reread after a change, and so is an existing `::` file.
- Temporary directory: read a file, delete it from disk, read it again: same bytes.
- Lock not held during a read: one thread blocks inside the fake source, and the main thread then reads another file and
  a cached one. The blocked read gives up after 5 s and records that as a failure, so a regression cannot hang the suite.
- Many threads reading the same few files all get correct bytes, and each file is stored once.
- A slow file read twice with the cache on logs one `[io] slow read` line.

`tests/test_args.cpp`: the flag is parsed, the default is on, and `--cheatmode` leaves it on.

**Real run:** `tests/check_file_cache.py`, CTest `reforged_file_cache`, headless with its own `--userdir`. Start a Story
game as `check_ledger.py` does, open Recipes (`DisplayDialog{'ui/ui_recipes.lua'}`), close it
(`FadeCloseWindow('recipebook','ok')`), run `diag`, open and close it again, run `diag`. The `disk reads` number must be
equal in both reports, and `dump` must show the screen really opened and closed each time (Escape does not close it).
The same script with `--no-file-cache` must show the number growing, which proves the check can fail.

## 8. Files to touch

`src/assets/AssetSource.h`, `src/assets/AssetFS.{h,cpp}`, `src/app/Args.{h,cpp}`, `src/app/App.cpp`,
`src/app/Diagnostics.cpp`, `src/gfx/text/Font.cpp`, `tests/test_assets.cpp`, `tests/test_args.cpp`,
`tests/check_file_cache.py`, `CMakeLists.txt` (the CTest entry), `AGENTS.md`.

## 9. Risks and what is left out

- Someone edits a file, sees no change and is puzzled. The startup line is there for that.
- The new startup line shows up once in every output comparison against an older baseline.
- Left out: warm-up, change detection, eviction, keeping decoded pictures instead of files, and making first visits
  open fewer files.
