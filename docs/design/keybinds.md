# Key bindings

One key opens the inventory, the recipe book or the quest log, and one key switches between the map and the port, in
Chocolatier 1, 2 and 3 (vanilla and Reforged), and Escape closes the recipe book (section 10). The original games bind no
key to any of these. This is an
enhancement (`enhancements.md`): on by default for a player, off in automated runs, and gone when the game's Enhancements
switch is off. The Great Chocolate Chase has no overlay and so no bindings.

Statements about the games are tagged **fact** (read in the scripts or seen in a headless run) or **inference**.

## 1. Rule

**A bound key presses a button the game is showing, and nothing else.** The engine looks for the action's button in the
top modal with `WindowManager::pressButtonNamed` (`src/ui/Input.cpp`) and presses it as a click does: the game's own
command, sound, travel pause and gating run. If no such button is shown, the key goes to the windows as if it were not
bound. No binding calls a game function, opens a dialog or swaps a view itself.

## 2. Actions, keys and buttons

| action | default key | Chocolatier 1 | Chocolatier 2 | Chocolatier 3, Reforged |
|---|---|---|---|---|
| `inventory` | I | `inventory` (ledger tab) | `btn_inventory` (ledger tab) | `inventory` |
| `recipes` | R | `recipe` | `recipe` | `recipes` |
| `quest_log` | Q | `messages` (ledger tab) | `btn_messages` (ledger tab) | `quest_log` |
| `map_port` | M | `map` | `to_map`, `to_port` | `port_map`, `map_port` |
| `factory_status` | F | `factories` (ledger tab) | `btn_factories` (ledger tab) | none |
| `yes` | Y, also Enter | `yes`, `accept` | `yes`, `accept` | `yes`, `accept` |
| `no` | N | `no`, `reject` | `no`, `reject` | `no`, `reject` |

`yes` and `no` answer the popups with two such buttons: the yes/no dialogs, character offers and quest offers. A
Chocolatier 1 quest may name its buttons itself (`iwill`, `takeit`, `never` and so on, **fact**, `data/quests.lua`);
`lua/enhance_choc1.lua` lists those too. Enter and
Keypad Enter press `yes` whatever `key.yes` says, unless it is `none`. A focused text field keeps all of them. In
Chocolatier 3 and Reforged, Enter and Escape already answer these popups (`default` and `cancel`).

The letters are the same in every game and language. Chocolatier 1 and 2 have no quest log, so `quest_log` shows the
Messages tab. Chocolatier 3 and Reforged have no `factory_status` button: their ledger always shows each factory on the
port and map views, so F is not bound there.

Where the buttons are, all **fact**, seen in headless runs of all four variants:

| | port view | map view | during a trip |
|---|---|---|---|
| Chocolatier 1 | all four | all four; one button, `map`, is built for either view and its command goes to the other one (`ui/ledger.lua:30-54`) | `map`, `recipe` and `pause` hidden (`UtilDisableWindow`, `sim/travel.lua:253-255`); the two tabs stay |
| Chocolatier 2 | all four, `to_map` shown and `to_port` hidden | all four, `to_port` shown and `to_map` hidden | `to_port` hidden from the click on a port until the trip ends (`ui/map.lua:73-79`); `recipe` and the tabs stay |
| Chocolatier 3 | all four, `port_map` shown and `map_port` hidden | all four, `map_port` shown and `port_map` hidden | all stay; `map_port`'s command does nothing while `gTravelActive` (`ui/ledger.lua`); the others pause the trip and resume it |

What follows from the rule, with no code of its own:

- M does nothing during a trip in any game. In Chocolatier 3 the press still clicks, as the mouse does.
- With a dialog open, the buttons of the view under it are not reachable, so a key cannot stack dialogs or swap the view
  away under one. The exception is wanted: Chocolatier 1 and 2 dialogs that carry their own ledger tabs (the market, and
  Chocolatier 1's recipe book) answer I and Q; those only change the tab.
- The tutorials disable none of these buttons (**fact**, no script does); their dialogs block them by being on top.
- `name="inventory"` in Chocolatier 3's `ui/inventory.lua`, `name="recipe"` in Chocolatier 1's recipe book and `name="map"`
  in Chocolatier 2's map are windows, not buttons, and `pressButtonNamed` only finds buttons.
- A second press closes a popup the key's button opens (section 11). Chocolatier 3's inventory and quest log also close
  on Enter or Escape, as in the original; the recipe books get Escape from section 10.

## 3. Types and ownership

**Action table**: `src/script/KeyActions.{h,cpp}`, no SDL.

```
struct KeyAction { const char* id; const char* defaultKey; };   // the table of section 2, in that order
struct KeyBinding { std::string action, key; std::vector<std::string> buttons; };
std::vector<KeyBinding> readKeyBindings(ScriptContext&);        // table + config + Enhance.keyButtons
bool pressBinding(const std::vector<KeyBinding>&, ui::WindowManager&, const ui::KeyEvent&, Log&);
```

**Button names** are the game's business, so they live in its overlay, next to the names the wheel uses:

```lua
Enhance.keyButtons = {
	inventory = { "btn_inventory" }, recipes = { "recipe" },
	quest_log = { "btn_messages" }, map_port = { "to_map", "to_port" },
}
```

`enhance.lua` sets it to `{}`. `loadOverlay` reads it once, after both files ran cleanly, as it reads
`Enhance.hiresFolder`; no Lua runs at key time. An action without buttons is not bound. An entry of the wrong type
is ignored and logged once as `[enhancements] Enhance.keyButtons.<action> is not a list of names; ignored`.

**Key hook**: `WindowManager::setKeyHook(std::function<bool(const KeyEvent&)>)`, beside the wheel hook. `loadOverlay`
installs a lambda that owns the bindings by value; `shutdownEnhancements` clears it. It holds names, never
window pointers: every press looks the button up again.

`ui::KeyEvent` gains `gui` and `repeat` (default false), filled by `Session::routeInput`. No existing window reads
them, so their behaviour does not change.

A new action is one row in the table plus its button names in the overlays.

## 4. What happens to a key

The engine's own keys (F9, F10, F11, Alt+Enter, Ctrl/Cmd+Shift+F and +G) are taken in `Session::step` before this, and
`handleInput` pumps the message queue first, as for every event. In `WindowManager::routeKey`, after the start window is
found (the focused window, or the top modal when the focus is not in it) and before any window sees the key:

1. No hook, or the start window `wantsTextInput()`: route the key as today. Typing a name, a recipe or a quantity is
   never interrupted, and neither is an IME composition, which only exists in a text field.
2. Any of Shift, Ctrl, Alt or Cmd/Win is down, or no binding has this key: route as today.
3. It is an auto-repeat: consume it, do nothing. A held key acts once, and its repeats do not reach the dialog it opened.
4. Go through the bindings of this key in table order and press the first shown button. If one was pressed, log
   `[keys] <action> -> <button>` and consume the key; otherwise route as today.

The hook must sit before the windows, not after the bubble: Chocolatier 2's map takes the focus and consumes every key
(`src/games/choc2/Map.cpp`, `Map::onKeyDown`). Its Escape still works, because Escape is not bound.

The key is compared by name (`SDL_GetKeyName` of the key code), ignoring case. That is the letter printed on the key on
Latin layouts, AZERTY included. On non-Latin layouts (Russian, Greek) SDL's default `latin_letters` keycode option
gives the letter keys their US names, so the defaults work there too (**inference** from `SDL_hints.h`; not tried).

No text event follows into the new dialog: text input is started only while a text field has the focus.

## 5. Overriding the keys

`games.cfg`, edited by hand, for all games at once:

```
key.inventory = B
key.map_port = Space
key.quest_log = none
```

- The value is an SDL key name; surrounding spaces and case do not matter. `none` unbinds the action. A missing or empty
  line is the default.
- `GameLibrary` gets `std::map<std::string, std::string> keys` holding every `key.*` line as written, and the writer
  puts them back, unknown names included, so the launcher never loses one. An action name not in the table is logged once
  as `[keys] unknown action '<name>' in games.cfg`.
- `Session` copies them into the script config as `key.<action>`, below the `--config` overrides, in the branch that reads
  the library. So `--config key.inventory=B` works in every run, automated runs never read the library, and the web build,
  which has none, gets the defaults.
- Two actions on one key are allowed: the first in table order whose button is shown wins.
- Nothing is refused. A name SDL does not know never matches; the boot line shows what was read:
  `[keys] inventory=I recipes=R quest_log=Q map_port=M factory_status=F yes=Y no=N`.
- The value is fixed at boot, like the switch itself.

## 6. Slices

1. **Hook and table.** `KeyEvent::gui`/`repeat`, `setKeyHook`, the check in `routeKey`, `KeyActions.{h,cpp}`,
   `Enhance.keyButtons` read by `loadOverlay`, the hook removed on shutdown. Unit tests.
2. **The games.** The `keyButtons` table in each of the three overlays, and the scenarios. The feature works with
   default keys after this slice. Update `enhancements.md` (the key hook in section 3, the field in sections 4 and 5) and the
   Enhancements paragraph of `README.md`.
3. **Overrides.** `GameLibrary::keys`, load and save, the copy into the config, the unknown-action log line. Update
   `game-finder.md` section 3, and give `README.md` and `AGENTS.md` the `key.<action>` lines.
4. **Escape in the recipe books.** Section 10: `Enhance.escapeCloses`, its check in the key hook, the entry in each overlay,
   tests. Update `enhancements.md` (sections 4 and 5) and the README paragraph (the README is the only place that tells the
   player about any of these keys).

## 7. Tests

Unit, slice 1 (`tests/test_enhance.cpp`, synthetic windows):
- a bound key presses the shown button once and is consumed; the click sound and command are those of a press;
- of two candidate buttons the shown one is pressed; a hidden button, a hidden ancestor, a button under another modal and
  a non-button of that name are not, and the key then reaches the window's `onKeyDown` and posts `kPressAnyKey`;
- a focused top-modal window that consumes every key does not stop the binding (Chocolatier 2's map);
- a focused `TextEdit` gets the key; a `TextEdit` focused in a modal below does not block it;
- each modifier alone blocks the binding; a repeat is swallowed without a press;
- `none`, an override, two actions on one key, case and spaces; a malformed `keyButtons` entry; a missing table;
- switch off, a failing overlay and a destroyed host all leave no hook.

Unit, slice 3 (`tests/test_finder.cpp`): `key.*` lines survive load, save, adding and removing a game; a file without them
is written without them.

Scenarios, slice 2: extend `check_choc1_enhance.py`, `check_choc2_enhance.py` and `check_choc3_enhance.py` (vanilla and
Reforged). Each asserts through `expect-window`, `dump` and the `[keys]` log lines:
- I, R, Q on the port and on the map; M from port to map and back, twice in a row;
- a trip: M leaves the trip and the map alone, I and Q still act, R opens the book where the button is shown (not in
  Chocolatier 1), and the trip then arrives;
- with the recipe book open, M and R do nothing, and I and Q do nothing except in Chocolatier 1, where they change the
  book's ledger tabs;
- letters typed into the player name arrive as text;
- the same keys with the switch off change nothing.

By hand: a real keyboard with a held key, Cmd+M and Cmd+Q on a Mac, a non-Latin layout, and the web build in a desktop
browser.

## 8. Risks

- A mod that renames a button loses that binding quietly; the key then falls through. That is how every overlay
  feature degrades.
- A mod that reads one of these letters on a view loses it to the binding. None is known; the switch or `none` frees it.
- A trade screen in Chocolatier 1 or 2 whose quantity field has the focus takes the letters itself, so I and Q wait until
  the field is left (**inference**).

## 9. Not done

- `RegisterHotkey`: it presses hidden buttons, consumes the key when the button is missing, and is lost with each modal.
- Per-game keys, chords and several keys per action.
- A settings screen, and key letters drawn on the buttons.
- On-screen keys for tablets.

## 10. Escape closes the recipe books

**The games.** All **fact**; what each press returns was seen in headless runs, except Chocolatier 1's selection mode, which was
read in the script.

| | the book's modal | shown window only it has | button to press | what Escape does without this |
|---|---|---|---|---|
| Chocolatier 1 | `ui/dialog.lua`, shared with other dialogs | `recipelist` (`sim/item.lua:342`) | `cancel`, in both modes (`ui/recipeselect.lua:130,134`) | nothing |
| Chocolatier 2 | `ui/recipebook.lua` | `recipe_type` (`ui/recipebook.lua:97`) | the unnamed button with the label key `close`, in both modes (`:62,69`) | nothing |
| Chocolatier 3, Reforged | `ui/ui_recipes.lua` | `recipebook` | `ok`, shown only when the book is opened to read | nothing to read; presses `cancel` when it is opened to select |

The same book opens to read (the ledger, a quest reward, the laboratory, the kitchen) and to select a recipe (a
factory). Escape never selects:

- Chocolatier 1's `cancel` returns `cancel`, and the factory acts only on `select` (`sim/factory.lua:100`).
- Chocolatier 2's Close returns nil, and the factory acts only on a recipe (`ui/factory_status.lua:65`). So in these two games
  Escape in selection mode is the player's Cancel, which is also what Chocolatier 3 already does.
- Chocolatier 3 hides `ok` in selection mode, so nothing matches, and the game's own `cancel` button answers Escape as today.
  Reforged's cookbook recipe picker is the same case. Two developer pages of Reforged (`dev/dev_tips.lua`,
  `dev/dev_order_detail.lua`) open the reading form as a picker; there `ok` is the only way out, with the mouse too.

**Mechanism.** Each overlay names its book as data, read once at boot with `keyButtons`:

```lua
Enhance.escapeCloses = { window = "recipelist", button = "cancel" }   -- Chocolatier 1
Enhance.escapeCloses = { window = "recipe_type", label = "close" }    -- Chocolatier 2
Enhance.escapeCloses = { window = "recipebook", button = "ok" }       -- Chocolatier 3, Reforged
```

`readKeyBindings`' caller also reads this into `struct EscapeRule { std::string window, button, label; }`, owned by the hook
beside the bindings; a malformed table is ignored and logged once. `label` is compared with `ButtonWindow::labelKey()`, the
string the script gave, so it does not depend on the language, and is only for a button that has no name.

In the key hook, before the bindings of section 4, for an unmodified Escape:

1. An auto-repeat after an Escape that this rule consumed: consume it. Without this a held Escape would close the book and
   then open the pause dialog of the view under it. The hook keeps one flag for this; the next Escape that is not a repeat
   resets it.
2. A repeat otherwise, no rule, no shown window of that name in the top modal, no such shown button there, or a close
   already pending for the modal (`closePending`): route as today.
3. Press the button, log `[keys] escape -> <button or label>`, consume the key.

The press is the button's own, as everywhere in this design: no close message is posted and no game function is called
by the engine. The window test is what keeps Chocolatier 1's other `ui/dialog.lua` dialogs, which have a `cancel` or `ok`
of their own, out of reach. A help dialog above the book is the top modal, so Escape belongs to it, not the book. The
loop-level Escape hook (`WindowManager::setEscapeHook`) still runs first; it only touches a running factory game.

**Tests.** Unit (`tests/test_enhance.cpp`):
- the button is pressed only when window and button are both shown in the top modal: not with either hidden, not for another
  modal with the same button name, not for a book under another dialog;
- found by `label` when unnamed; a named button with that label is not pressed;
- a repeat after a consumed Escape is swallowed, and one with nothing consumed passes; a modifier passes;
- without a match, a `cancel` button still answers Escape;
- a missing or malformed table, and the switch off.

Scenarios, in the three `check_*_enhance.py` scripts:
- R then Escape on the port and on the map closes the book, the view is the top modal again and no pause dialog opens; R
  opens it again;
- in Chocolatier 2 and 3 the same during a trip, which then goes on and arrives;
- the book opened from a factory: Escape leaves it with the factory's product, rate and the player's money unchanged;
- in Chocolatier 1 another `ui/dialog.lua` dialog: Escape does what it does with the switch off;
- with the switch off, Escape leaves the reading book open in every game.

## 11. Press again to close

`Enhance.keyCloses` maps an action to the popup its button opens, in the form of `escapeCloses`: a window only that
popup has, and the button that closes it. Before the bindings open anything, the key hook checks the rules of the
pressed key and presses the close button when the top modal shows the window. A button of the window's name does not
count: Chocolatier 3's ledger has a button named `inventory`. As with Escape, only the popup's own button is pressed and
a modal with a close pending is left alone.

| action | Chocolatier 1 | Chocolatier 2 | Chocolatier 3, Reforged |
|---|---|---|---|
| `recipes` | as `escapeCloses` | as `escapeCloses` | as `escapeCloses` |
| `inventory` | none, a ledger tab | none, a ledger tab | window `inventory`, button `ok` |
| `quest_log` | none, a ledger tab | none, a ledger tab | window `questlog`, button `ok` |

A key closes only its own popup: I in the quest log does nothing. A recipe book opened to choose a recipe is cancelled by
R in Chocolatier 1 and 2 and left open in Chocolatier 3, the same as Escape.
