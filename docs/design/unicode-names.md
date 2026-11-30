# Unicode names

Players can name themselves (and their company and recipes) with accented Latin letters such as "Zoë", "François" or
"Müller", in all four games, on every platform. Dead keys and other composed input are shown while they are being
typed. Facts about the original's text edit come from `docs/re/fonts-and-text.md` section 4 (cited as FT §4).

## 1. The problem and what must be preserved

- **The original refuses it.** `OnUTF8Char` rejects every byte >= 0x80 unless the field has `utf8` or `password`
  (FT §4). Only Chocolatier 3's `ui/serversubmit.lua` sets `utf8` (Reforged also sets it on `ui_entername.lua` and
  `ui_kitchen.lua`). `TextEditWindow::typeCharacter` copies this, so a composed "ë" is dropped.
- **Dead keys show nothing.** On macOS the dead key's "¨" arrives as `SDL_EVENT_TEXT_EDITING` (SDL's Cocoa backend
  sends it from `setMarkedText` whatever `SDL_HINT_IME_IMPLEMENTED_UI` says), which `platform::Window::pollEvents`
  ignores. Native apps show the pending mark at the caret until the next key commits it, and the engine should do the
  same.
- **No game font has combining marks.** Text that arrives decomposed (NFD: "e" plus U+0308, from some IMEs, Linux
  compose or a script) can't be drawn unless it is composed first.
- **Repertoire.** A face can list a Latin-1 letter (U+00C0 to U+00FF) in its glyph table without drawing it: some
  point every code point they were never given at one shared box outline. The shipped faces that do not draw them all:
  | Face | Letters it does not draw | How |
  |---|---|---|
  | Chocolatier 1 and 2 `bolton` (Chocolatier 1's `stdFontFace`) | all of them | box for all but ß, which is unlisted |
  | Chocolatier 1 and 2 `noir-et-blanc` | all of them | box |
  | Chocolatier 3 `choco3` | ý | box |
  | `humanistic` | ÅÆÇÐØÞæðøýþÿ | unlisted |
  | `romanuncial` | ÆÇÐØÞßðøýþÿ | unlisted |
  | `baldur`, `edda` | ÐÞðþ | unlisted |
  | Great Chocolate Chase `edwardian_medium` | all of them | unlisted |

  Every other shipped face draws all of them. No face draws any Latin Extended-A letter (no ł, ő, č or œ).
  Chocolatier 1 to 3 ship no `fonts/default.mvec`, so the engine falls back to its built-in ASCII font. Great
  Chocolate Chase's embedded executable font (the fallback the engine uses) has all of Latin-1.
- **What the scripts see.** A name is a Lua string of UTF-8 bytes. Lua 5.0 counts and slices bytes, and
  `string.upper` and `string.lower` map single bytes in the C locale, so `string.upper("Zoë")` is `"ZOë"`.
  Chocolatier 2's telegrams and Chocolatier 3's delivery notes and button labels uppercase whole strings. The
  serialisers of Chocolatier 1 to 3 write strings with `%q`, which passes bytes >= 0x80 through, and `loadstring` reads them back, so saves
  round-trip. A sweep of the shipped scripts found no `sub`, `len` or `format` width applied to a name beyond the
  emptiness checks. `IsNameInUse` is an exact byte compare (`docs/re/prefs-and-saves.md` section 4).
- **Downstream is already UTF-8 clean.** `UserStore` keeps names as UTF-8 (`validName`), `escape` leaves high bytes
  alone in `users.txt` and `hiscore.dat`, and every user-folder path goes through `platform::pathFromUtf8` (so Windows
  uses wide paths). The Chocolatier 3 `prefs.dat` importer already reads a non-UTF-8 name as Windows-1252. The
  original builds can't type non-ASCII names, so imported names are ASCII. Nothing is exported to the original
  formats. Great Chocolate Chase keeps its own save format.

Two existing byte-count bugs show up as soon as a field holds a two-byte character:
- `TextEditWindow::testEnable` decides from `text_.size() + delta`, so after Backspace deletes a lone "ë" the
  `enablewindow` button stays enabled. This already happens in Reforged's `utf8` name field.
- `textEditDisablesButton` (Great Chocolate Chase) tests `t.size() > 1`, so Backspace on a lone "ë" leaves OK
  enabled.


## 2. Decisions

Everything here is **always on**, in every game and every run; there is no switch. Accepting a letter the original
refused is a departure from the original that no script relies on: the scripts never test for ASCII, and an ASCII
player sees no difference. Automated runs type ASCII, so the suite's existing expectations hold.

1. **Fields.** These non-`utf8`, non-`password` fields accept accented letters:
   | Game | Field (`name`, `ignore` global) | Script |
   |---|---|---|
   | Chocolatier 1 | `text`, `kIgnoreBadNameChars` (player) · `name`, `kIgnoreBadSignChars` (company) | `ui/entername.lua`, `ui/logobuilder.lua` |
   | Chocolatier 2 | `namefield`, `kIgnoreBadNameChars` (player) · `nameedit`, `kIgnoreBadSignChars` (company) | `ui/entername.lua`, `ui/logoedit.lua`, `ui/logoedit_basic.lua` |
   | Chocolatier 3 and Reforged | `entry`, `kIllegalNameChars` (player) · `product_name` and `product_desc`, `kIllegalProductChars` (recipe) | `ui/ui_entername.lua`, `ui/ui_kitchen.lua` (Reforged's are already `utf8`, so the list is never consulted) |
   | Great Chocolate Chase | `entername_name_textedit`, `kIllegalNameChars` (player) | `scripts/entername.lua` |

   The list is engine data in each game module's `GameProfile` (`unicodeFields`, pairs of window name and global
   name). A field matches only when its name is listed and its `ignore` string equals the current value of the
   listed Lua global, so a same-named field elsewhere doesn't match, and a missing global (a mod) matches nothing.
   These stay ASCII:
   - numeric fields (`kNumbersOnly` lists ASCII only, so é would otherwise get into a quantity),
   - high-score and account submission fields (the servers are gone),
   - Chocolatier 3's `sign_basic` designer ("NOT YET IMPLEMENTED"),
   - developer screens.
2. **Repertoire** of a listed field: every Latin-1 letter U+00C0 to U+00FF except × (U+00D7) and ÷ (U+00F7), whatever
   its fonts draw, since each can be shown (decision 6). Letters only, because the `ignore` lists ban punctuation;
   nothing beyond Latin-1, because no font draws it. The `ignore` lists apply unchanged.
3. **Length.** A listed field holds `textLimit()` characters (`length - 1`, or what `Enhance.textLimit` returns),
   counted in code points; after NFC composition each accepted letter is one code point, so "Zoë" counts 3 and is at
   most 6 bytes. `utf8` fields keep the original rule (`length` code points).
4. **Case.** `string.upper` and `string.lower` also map the Latin-1 letter pairs (à and À, and so on), keeping the
   byte length: ß, ÿ and ASCII are unchanged. Chocolatier 2's telegram to Zoë reads "ZOË". The kitchen's
   duplicate-recipe check (`string.lower`) treats "Éclair" and "éclair" as the same, as it does for ASCII.
   `IsNameInUse` stays an exact compare, as in the original. This also capitalises accented letters in any localised
   string table the scripts uppercase, where the original left them lower case.
5. **Profile folders keep the name's letters** ("Zoë" gets `profiles/Zoë`). What that needs:
   - *Normal form.* The folder name is built from the NFC name (`composeNfc` in `sanitiseFolder`), and `users.txt`
     stores the folder string the engine wrote, which is what every later path is built from. The engine never takes a
     folder name from a directory listing, so the NFD names HFS+ returns are never read back as folder names; APFS
     (macOS) and NTFS (Windows) look names up normalisation-insensitively and byte-exactly respectively, and both open
     the NFC path the engine stored. `listFiles` (the `.choco3` iterator) returns names as the file system lists them,
     so every name it gives opens, on a byte-exact file system too.
   - *Case clashes.* NTFS and default APFS are case-insensitive for É/é as well as for ASCII. `uniqueFolder` compares
     candidates with `latin1::lower(composeNfc(...))`, so "ZOË" after "Zoë" in one session gets `ZOË-2` even before either folder exists on disk; the existing `fs::exists` check still catches clashes with
     folders the engine didn't make. On Linux (case-sensitive) this only costs a `-2` that wasn't strictly needed.
   - *`sanitiseFolder`* otherwise stays as it is: non-ASCII bytes pass through, the 40-byte cut stays on a UTF-8
     boundary, trailing dots and spaces go, reserved device names get `_`. Windows forbids none of the Latin-1 letters.
   - *Narrow APIs.* Every user-folder path goes through `platform::pathFromUtf8` (`UserStore`, `AssetFS::writeFile`,
     `Finder`, `Diagnostics`, the importer); the Windows user root comes from `SHGetKnownFolderPath` as wide text.
     The one narrow construction, `fs::path(assetsRoot)` in `GreatCCWorld::findEmbeddedFont`, is an install path, not
     a name; it is converted with `pathFromUtf8` in slice 6 since the slice touches paths anyway.
6. **Letters a face lacks.** A face *draws* a Latin-1 letter when it lists it with an outline of its own
   (`Font::drawsLetter`). A non-empty outline program that eight or more of a face's glyphs share, byte for byte, is a
   placeholder, and a letter that has it counts as absent. In the shipped faces a real outline serves five code points
   at most (hyphens and other look-alikes) and a placeholder twelve or more. `TextLayout` draws a Latin-1 letter with
   the run's font if it draws it, else with the default chain if that draws it, else as its ASCII fold
   (`latin1::asciiFold`: é as e, ß as ss, Æ as AE) in the run's font. The stored string keeps the accent: Chocolatier 1,
   whose name face is `bolton`, holds "Zoë" and shows "Zoe". The original draws a box or nothing there; a fold is never
   worse, and no script measures text, so this is always on too. A two-letter fold is one caret position and is never
   split by wrapping. The launcher's `missingAsBox` applies to the fold's letters.
7. **Composition** (section 4): always shown; it is input plumbing no script can observe.

## 3. Types, ownership and interaction

| Piece | Where | Role |
|---|---|---|
| `latin1` helpers (pure functions, no state) | `src/gfx/text/Latin1.{h,cpp}` | `isLetter(cp)`; `compose(base, mark)` for the seven marks U+0300 to U+0303, U+0308, U+030A and U+0327, giving a Latin-1 letter or 0; `composeNfc(utf8)` (anything it can't compose passes through unchanged); `upper(utf8)` and `lower(utf8)` (byte-length preserving); `asciiFold(cp)` (one or two ASCII characters, or empty); `codePoints(utf8)` |
| `Font::drawsLetter` | `gfx/text/Font.{h,cpp}` | whether a face really draws a Latin-1 letter (decision 6), worked out when the font is parsed |
| `GameProfile::unicodeFields` | `script/GameModule.h`, filled in each `*Module.cpp` | `std::vector<UnicodeField>`, `UnicodeField{const char* window; const char* ignoreGlobal;}` |
| `WindowManager::UnicodeFieldHook` | `ui/WindowManager.h` | `bool(const std::string& name, const std::string& ignore)`; installed by `ScriptHost` at boot from the profile (it reads the global on the main Lua state, as the text-limit hook does), removed in its destructor |
| Case mapping | `ScriptHost` boot, after the string library opens | replaces `string.upper` and `string.lower` with C functions over `latin1::upper` / `lower` |
| `InputEvent::Type::Composition` | `ui/Input.h` | `text` is the pending composition (empty means it ended) |
| `TextEditWindow::preedit_` | `ui/widgets/InputWidgets.{h,cpp}` | a string owned by the field; not part of `text_`, not counted, sends no messages |
| composing window | `ui/WindowManager.h` | the id of the window showing a composition, so that a change of focus can end it |
| composition flag | `platform/Window.cpp` | whether the last editing event left a non-empty composition that no text has committed (the key rule in section 4) |
| `Font::draws` | `gfx/text/Font.{h,cpp}` | whether a face draws any character with an outline of its own (the stand-in rule in section 4) |

Nothing holds a pointer across frames. The hook is a `std::function` that dies with the script host; the composition
is a value inside the focused field, so a destroyed field takes it with it.

**Accepting a character** (`typeCharacter`, one code point `ch` with `b0 >= 0x80`):
- a `password` field accepts it, as now;
- a `utf8` field applies the glyph test (field font, then the default chain), then its length rule;
- any other field first needs the hook to return true for `(name(), ignore_)`. If it does not, the character is
  dropped with no key hit, as the engine does for every unlisted field;
- a listed field then needs `isLetter(cp)` and `codePoints(text_) < textLimit()` (a pending initial text counts as
  empty); there is no glyph test. A refused character goes through `keyHit(kReject)`.

ASCII never reaches the glyph test, and ASCII typed into all-ASCII text never reaches the hook, so ASCII typing is
unchanged. When a listed field holds non-ASCII text, its length limit counts code points for ASCII characters too;
every other non-`utf8` field keeps counting bytes.

**Composing** (`onText`): incoming text goes through `latin1::composeNfc` first. If it begins with a combining mark
and the character before the caret composes with it, that character is replaced by the composed letter (through the
same acceptance test); otherwise a lone combining mark is refused like any other character.

## 4. Composition and event order

`pollEvents` turns `SDL_EVENT_TEXT_EDITING` into a `Composition` event. The engine doesn't set
`SDL_HINT_IME_IMPLEMENTED_UI`: an IME keeps its native composition UI where it has one, and SDL's Cocoa and Wayland
backends send editing events regardless. `WindowManager` routes the event to the focused window
(`Window::onComposition`, default no-op, no bubbling).

`TextEditWindow` stores the composition and shows `text_[0, caret) + preedit_ + text_[caret, end)`; while a
`clearinitial` text is pending, the composition is shown in its place and the initial text comes back if the
composition is cancelled. A `password` field shows no composition. The caret is drawn after the composition. It is
cleared by a `Text` event, an empty `Composition`, `setText` and loss of focus. When the focused field changes or text
input stops, the app calls `SDL_ClearComposition`. SDL's Cocoa backend does not implement that call: stopping text
input removes its field editor and so drops the pending key, but when the focus moves from one field straight to
another the dead key stays pending in the system and the next key composes into the new field.

**Stand-ins.** A dead key's mark is a spacing character that several faces lack or draw as a placeholder box
(Chocolatier 1's `bolton` boxes ¨ and ´ and lists neither ˆ nor ˜; the built-in font has none of them). Where the face
that would draw it does not (`Font::draws`), the display shows the ASCII look-alike: ¨ as `"`, ´ as `'`, ¸ as `,`,
ˆ as `^`, ˚ as `o`, ˜ as `~`. A character nothing can draw is left out of the display. `bolton` and `noir-et-blanc`
box some of the look-alikes too (`^` in both, `~` in `noir-et-blanc`); the box still marks the pending key.

**Event order on macOS** (SDL 3.4, `SDL_cocoakeyboard.m`). With text input on, a key-down is held back while the
system's input handling runs, and `setMarkedText` and `unmarkText` discard it:

- A dead key (including Option+e, Option+u and the like) sends editing `"¨"` and no key-down.
- The key that commits sends editing `""` and then the text, with no key-down. Any other key that changes or ends a
  composition through those two calls sends no key-down either.
- An Option key that is not a dead key (Option+o) sends a key-down with Alt, then the text.
- Press and hold (SDL leaves `SDL_HINT_MAC_PRESS_AND_HOLD` on): the first press is an ordinary key-down and text, and
  held repeats are key-downs without text. Choosing an accent sends no editing event: it sends the choosing key's
  key-down if a key chose it, then a synthetic Backspace, then the accented letter as text. The Backspace removes the
  plain letter, so the field must act on it.

**The key rule.** A key-down can still arrive while a composition is pending, when the input method handles a key
without touching the marked text. That key belongs to the IME. While the composition flag is set, `pollEvents` drops a
key-down for Backspace, Delete, Left, Right, Home, End, Return, Keypad Enter, Escape or Tab (logged to the `--log`
file), so it cannot delete committed text or cancel the dialog under a pending mark. Printable keys are unaffected. The
flag is cleared by an empty editing event, a text event, `clearComposition` and text input starting or stopping, so
the first key after a composition ends is the user's own.

**Window focus.** When the window loses the focus, SDL stops text input itself and starts it again on focus gain, so
the pending key can be dropped with no editing event. On `SDL_EVENT_WINDOW_FOCUS_LOST`, `pollEvents` calls
`clearComposition` (SDL's composition and the flag) and, if a composition was pending, reports an empty `Composition`
so that the field drops its preedit.

**Alt keys.** A focused field consumes a printable key only without Ctrl or Alt, so a script's Alt hotkey fires while a
name field has the focus; Reforged's `ui/hiscore_submit.lua` and the original game's `ui/serversubmit.lua` rely on
this for `alt-s`. A dead key sends no key-down, so typing an accent with one fires no hotkey. An Option key that is not
a dead key sends a key-down with Alt before its text, and a dialog that binds that chord acts on it.

Web: `packaging/web/index.html` forwards a commit from `compositionend` (and `insertText` when not composing), and
leaves `kbd.value` alone while `isComposing`. It also sends the composition through a new `choco_web_compose`
export that injects a `Composition` event. A key-down with `isComposing` or key code 229 (the input method's; Safari
sends the committing key after `compositionend`) is not forwarded. A composition ended because the engine stopped
wanting text is dropped, and a tap on the canvas commits a pending one before the tap reaches the engine.

Dead keys compose only in a focused input, and a name dialog opens with its field already active. With a fine pointer
(`(pointer: fine)`: a mouse or trackpad) the page therefore focuses the hidden input as soon as the engine wants text.
On a touch screen the focus waits for a tap, which is what raises the on-screen keyboard. While the input has the
focus, SDL gets no key events, so no hotkey beyond Enter, Escape, Tab and the editing keys reaches the engine.


## 5. Slices (in order, each with its tests)

1. **`latin1` helpers.** Unit: every Latin-1 letter composes from base plus mark and round-trips `upper`/`lower`;
   `upper("zoë ß ÿ")` gives `"ZOË ß ÿ"` with unchanged byte length; ASCII and non-Latin text come back
   byte-identical from `upper`, `lower` and `composeNfc`; `composeNfc("Zoë")` gives `"Zoë"`; folds (é to e,
   Æ to AE, ß to ss); `codePoints`.
2. **Edit fixes.** NFC in `onText`, including a mark that arrives in its own event; glyph test for `utf8` fields;
   `testEnable` and `textEditDisablesButton` count characters. Unit (`test_inputwidgets.cpp`): NFD into a `utf8`
   field stores NFC; a `utf8` field refuses a code point its fonts lack; Backspace on a lone "ë" disables the
   `enablewindow` target and the Great Chocolate Chase button; a non-ASCII letter into an unlisted field is refused.
3. **Listed fields.** `GameProfile::unicodeFields` for the four modules, `UnicodeFieldHook`, the acceptance rule.
   Unit (synthetic fixture): a listed field takes "Zoë" and holds `length - 1` characters; × is refused; a letter
   missing from the font is accepted; the right name with the wrong `ignore` is refused; the global missing is refused.
   Scenario per game (Chocolatier 1, 2, 3, Reforged, Great Chocolate Chase): type `Zoë` as a new player, check
   `GetCurrentUserName()` with `expect-lua`, save and reload (name in the save and in `users.txt`), the player list
   shows it; typing `Zoë` into a quantity field leaves no `ë`.
4. **Composition.** `Composition` event, `Window::onComposition`, preedit display, stand-ins and caret, clearing, the
   key rule, the focus-loss reset, `SDL_ClearComposition`, and a script command `compose <text>` (empty ends it)
   injected through the injected-user-event path like `type`. Unit (dummy driver, `SDL_PushEvent`): the translation;
   the editing keys are dropped while a composition is pending and delivered after an empty editing event or a `Text`,
   and `e` always; losing the window focus reports an empty `Composition` and delivers the editing keys again. Unit: a
   modal's Alt hotkey fires with a field focused. Unit: a preedit is shown, `text()` excludes it, no change message,
   loss of focus ends it. Scenario (in the per-game name scenario of slice 3): `compose ¨` shows at the caret (the
   screenshot differs), Backspace and Escape leave field and dialog alone, then `type ë` gives `Zoë`. **Manual** on
   each OS: dead ¨ then e, then Backspace, then Escape, then space; macOS Option+u then e, Option+i then o, and
   press-and-hold e choosing the accent with a digit, with a click, and with the arrows and Return; Windows
   US-International " then e; Linux compose key; on each, switch to another window and back with a mark pending, then
   Backspace and Escape act.
5. **Web composition.** `index.html` and `choco_web_compose`. Manual in Playwright WebKit and on a tablet keyboard.
6. **Case mapping and folders.** `string.upper`/`lower` replaced at boot; `uniqueFolder` and `sanitiseFolder` NFC and
   Latin-1 case-insensitive; `findEmbeddedFont` uses `pathFromUtf8`. Unit: `string.upper("zoë")` is "ZOË", ASCII
   identical; `string.gsub("à", "%s+$", "")` keeps both bytes (a guard against anyone calling `setlocale`); "Zoë" gets
   `profiles/Zoë`, "ZOË" after it gets `ZOË-2`, and an NFD "Zoë" after NFC "Zoë" gets `Zoë-2`; an existing folder from
   `users.txt` still loads. Scenario (Chocolatier 2): a telegram to Zoë reads "ZOË". Windows CI: a user dir whose path
   contains "ë" round-trips a save for a player called Zoë.
7. **Plain-letter fold.** `Font::drawsLetter`, and `TextLayout::addGlyph` draws the fold when neither font draws a
   Latin-1 letter. Unit, with synthetic fonts: letters sharing one box outline are not drawn and seven look-alikes are;
   the run font, then the default, then the fold; "é" lays out as "e", with width; a two-letter fold is one caret
   position and wraps as a whole; a code point with no fold still draws nothing. Unit on the shipped faces: no letter of
   a Reforged face counts as a placeholder, and of Chocolatier 3's `choco3` only ý does.

## 6. Risks, and what is not done

- **Mac event order.** Section 4 rests on SDL's `SDL_cocoakeyboard.m`; which of its calls macOS makes for a given key
  (Backspace or Escape under a dead key, the keys of the press-and-hold chooser) is the system's, and only the manual
  checks of slice 4 cover it. If Return chooses a press-and-hold accent, its key-down precedes the letter and reaches
  the dialog.
- **Press and hold in a full or ASCII field.** The synthetic Backspace and the letter are separate input: a field that
  refused the plain letter (full) loses its previous character, and a field that refuses the accented one is left
  without the plain letter.
- **Great Chocolate Chase's name face** (`edwardian_medium`) draws accented letters from the embedded font, in a
  different style from the rest of the name. It is legible and is what the original's own fallback draws.
- **Placeholder rule.** A mod's face that gives eight or more code points one identical outline on purpose would have
  the Latin-1 letters among them drawn from the default chain or folded.
- **Localised string tables** that the scripts uppercase now show capital accented letters.
- **A profile copied between machines** keeps working: the folder string in `users.txt` is the one on disk. A
  profile copied from HFS+ by a tool that rewrote names to NFD would not match on Linux; not handled.
- **Not done:** paste (the engine has none; when added it must feed the same per-character test); candidate lists
  and CJK (no font draws them); Latin Extended-A (no font has it); case- or accent-insensitive name uniqueness (the
  original is exact); the sign designer and submission fields; changes to `utf8` fields beyond the original's glyph
  test (which asks whether a code point is listed, placeholder or not); import or export changes (the importer's Windows-1252 path covers the only case).

**For `re-analyst`:** confirm the order of the checks in `KeyHitUTF8` and `OnUTF8Char` (the glyph test before or
after the `ignore` swallow and the length test) and whether a glyph miss takes the type-5 reject path, which
`RTextEditDisable` observes. Slice 2 assumes `ignore`, then glyph, then length, reject on a miss (FT §4's order).
