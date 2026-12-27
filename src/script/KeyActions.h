#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ui/Input.h"

namespace choco::ui {
class WindowManager;
}

namespace choco::script {

class Config;
class Log;
struct ScriptContext;

// Key bindings (docs/design/keybinds.md). A bound key presses a button the game is showing, and nothing else.
struct KeyAction {
  const char* id;
  const char* defaultKey;  // an SDL key name
  // Keys that always work beside it, whatever games.cfg says (`none` unbinds them too).
  const char* also[2] = {nullptr, nullptr};
};

// The actions, in the order two actions on one key are tried.
inline constexpr KeyAction kKeyActions[] = {{"inventory", "I"}, {"recipes", "R"}, {"quest_log", "Q"}, {"map_port", "M"}, {"factory_status", "F"},
                                         {"yes", "Y", {"Return", "Keypad Enter"}}, {"no", "N"}};

// A popup and the button that closes it: while the top modal shows a window of the name `window` (a button of that name
// does not count), the shown button named `button` is it, or else the shown unnamed one whose label key is `label`.
struct CloseRule {
  std::string window, button, label;
};

// An action as bound in the booted game: its key name, the game's button names for it and, when the action opens a
// popup, how its key closes it again.
struct KeyBinding {
  std::string action, key;
  std::vector<std::string> buttons;
  std::optional<CloseRule> close;
  std::vector<std::string> also;  // the action's fixed extra keys
};

// The bindings from the action table, the config keys `key.<action>` (`none` unbinds, empty or missing is the default)
// and the overlay's Enhance.keyButtons and Enhance.keyCloses. An action without a key or without buttons is left out. Logs the keys read.
std::vector<KeyBinding> readKeyBindings(ScriptContext& ctx);

// What a key does: closes the popup of a binding of this key, or else presses the first shown button, in the top modal,
// of the bindings of this key. Returns true when the
// key is consumed (a button was pressed, or it is an auto-repeat of a bound key). A key with a modifier is never bound.
bool pressBinding(const std::vector<KeyBinding>& bindings, ui::WindowManager& wm, const ui::KeyEvent& ev, Log& log);

// Escape in the recipe book (keybinds.md section 10): the overlay's Enhance.escapeCloses, or nothing when it is missing
// or malformed (then logged).
std::optional<CloseRule> readEscapeRule(ScriptContext& ctx);

// What an Escape does under the rule: returns true when it is consumed. `consumed` is the caller's memory of whether the
// last Escape that was no repeat pressed the button, so that a held key's repeats are swallowed with it.
bool pressEscape(const std::optional<CloseRule>& rule, bool& consumed, ui::WindowManager& wm, const ui::KeyEvent& ev, Log& log);

// Copies the `key.*` lines of games.cfg (keyed by action name) into the config, below the --config overrides. A name
// that is no action is logged.
void applyKeyOverrides(const std::map<std::string, std::string>& keys, Config& config, Log& log);

}  // namespace choco::script
