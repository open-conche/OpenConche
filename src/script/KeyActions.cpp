#include "script/KeyActions.h"

#include <algorithm>
#include <cctype>

#include "script/LuaApi.h"
#include "script/ScriptContext.h"
#include "ui/WindowManager.h"
#include "ui/widgets/Widgets.h"

namespace choco::script {

namespace {

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string trimmed(const std::string& s) {
  const auto from = s.find_first_not_of(" \t");
  if (from == std::string::npos) return "";
  return s.substr(from, s.find_last_not_of(" \t") - from + 1);
}

// The list of strings on top of the stack, or false when it is anything else.
bool toNames(lua_State* L, std::vector<std::string>& out) {
  if (!lua_istable(L, -1)) return false;
  for (int i = 1;; ++i) {
    lua_rawgeti(L, -1, i);
    const bool isString = lua_type(L, -1) == LUA_TSTRING;
    if (isString) out.emplace_back(lua_tostring(L, -1), lua_strlen(L, -1));
    lua_pop(L, 1);
    if (!isString) break;
  }
  // Anything besides the strings 1..n makes it no list of names.
  std::size_t entries = 0;
  lua_pushnil(L);
  while (lua_next(L, -2) != 0) {
    ++entries;
    lua_pop(L, 1);
  }
  return entries == out.size();
}

// Enhance.keyButtons: action name to button names.
std::map<std::string, std::vector<std::string>> readKeyButtons(ScriptContext& ctx) {
  std::map<std::string, std::vector<std::string>> res;
  lua_State* L = ctx.lua.L();
  const int top = lua_gettop(L);
  lua_getglobal(L, "Enhance");
  if (lua_istable(L, -1)) {
    lua_pushstring(L, "keyButtons");
    lua_gettable(L, -2);
    if (lua_istable(L, -1)) {
      for (const KeyAction& action : kKeyActions) {
        lua_pushstring(L, action.id);
        lua_gettable(L, -2);
        std::vector<std::string> names;
        if (!lua_isnil(L, -1)) {
          if (toNames(L, names)) res[action.id] = std::move(names);
          else ctx.log.write(std::string("[enhancements] Enhance.keyButtons.") + action.id + " is not a list of names; ignored");
        }
        lua_pop(L, 1);
      }
    } else if (!lua_isnil(L, -1)) {
      ctx.log.write("[enhancements] Enhance.keyButtons is not a table; ignored");
    }
  }
  lua_settop(L, top);
  return res;
}

// The first shown window under `w` (itself included, all its ancestors shown) that `match` accepts.
template <class Match>
ui::Window* findShown(ui::Window& w, const Match& match) {
  if (!w.shown()) return nullptr;
  if (match(w)) return &w;
  for (const auto& c : w.children())
    if (ui::Window* found = findShown(*c, match)) return found;
  return nullptr;
}

// The close rule in the table on top of the stack; nothing (logged as `what`) when it is not one.
std::optional<CloseRule> toCloseRule(ScriptContext& ctx, const std::string& what) {
  lua_State* L = ctx.lua.L();
  CloseRule rule;
  bool ok = lua_istable(L, -1);
  const std::pair<const char*, std::string*> fields[] = {
      {"window", &rule.window}, {"button", &rule.button}, {"label", &rule.label}};
  for (const auto& [name, out] : fields) {
    if (!ok) break;
    lua_pushstring(L, name);
    lua_gettable(L, -2);
    if (lua_type(L, -1) == LUA_TSTRING) out->assign(lua_tostring(L, -1), lua_strlen(L, -1));
    else ok = lua_isnil(L, -1);
    lua_pop(L, 1);
  }
  if (ok && !rule.window.empty() && (!rule.button.empty() || !rule.label.empty())) return rule;
  ctx.log.write("[enhancements] " + what + " is not a window with a button or label; ignored");
  return std::nullopt;
}

// Enhance.keyCloses: action name to close rule.
std::map<std::string, CloseRule> readKeyCloses(ScriptContext& ctx) {
  std::map<std::string, CloseRule> res;
  lua_State* L = ctx.lua.L();
  const int top = lua_gettop(L);
  lua_getglobal(L, "Enhance");
  if (lua_istable(L, -1)) {
    lua_pushstring(L, "keyCloses");
    lua_gettable(L, -2);
    if (lua_istable(L, -1)) {
      for (const KeyAction& action : kKeyActions) {
        lua_pushstring(L, action.id);
        lua_gettable(L, -2);
        if (!lua_isnil(L, -1))
          if (auto rule = toCloseRule(ctx, std::string("Enhance.keyCloses.") + action.id)) res[action.id] = std::move(*rule);
        lua_pop(L, 1);
      }
    } else if (!lua_isnil(L, -1)) {
      ctx.log.write("[enhancements] Enhance.keyCloses is not a table; ignored");
    }
  }
  lua_settop(L, top);
  return res;
}

// Presses the close button of the popup `rule` names, when the top modal shows it and is not already closing. Returns
// what was pressed (the button name or label), or "".
std::string pressCloseButton(const CloseRule& rule, ui::WindowManager& wm) {
  ui::ModalWindow& modal = *wm.topModal();
  if (wm.closePending(modal.id())) return "";
  const auto isPopup = [&](const ui::Window& w) {
    return w.name() == rule.window && !dynamic_cast<const ui::ButtonWindow*>(&w);
  };
  if (!findShown(modal, isPopup)) return "";
  ui::ButtonWindow* button = rule.button.empty() ? nullptr : wm.findPressableButton(rule.button);
  std::string what = rule.button;
  if (!button && !rule.label.empty()) {
    // Only an unnamed button is found by its label: the string the script gave, whatever the language.
    button = static_cast<ui::ButtonWindow*>(findShown(modal, [&](const ui::Window& w) {
      const auto* b = dynamic_cast<const ui::ButtonWindow*>(&w);
      return b && b->name().empty() && b->labelKey() == rule.label;
    }));
    what = rule.label;
  }
  if (!button) return "";
  button->press();
  return what;
}

}  // namespace

std::vector<KeyBinding> readKeyBindings(ScriptContext& ctx) {
  auto buttons = readKeyButtons(ctx);
  auto closes = readKeyCloses(ctx);
  std::vector<KeyBinding> res;
  std::string line = "[keys]";
  for (const KeyAction& action : kKeyActions) {
    std::string key = trimmed(ctx.config.get(std::string("key.") + action.id));
    if (key.empty()) key = action.defaultKey;
    line += std::string(" ") + action.id + "=" + key;
    std::vector<std::string>& names = buttons[action.id];
    if (lower(key) == "none" || names.empty()) continue;
    const auto close = closes.find(action.id);
    res.push_back({action.id, key, std::move(names),
                   close == closes.end() ? std::nullopt : std::optional<CloseRule>(close->second), {}});
    for (const char* also : action.also)
      if (also) res.back().also.push_back(also);
  }
  ctx.log.write(line);
  return res;
}

bool pressBinding(const std::vector<KeyBinding>& bindings, ui::WindowManager& wm, const ui::KeyEvent& ev, Log& log) {
  if (ev.shift || ev.ctrl || ev.alt || ev.gui) return false;
  const std::string name = lower(ev.name);
  const auto bound = [&](const KeyBinding& b) {
    return lower(b.key) == name || std::any_of(b.also.begin(), b.also.end(), [&](const std::string& k) { return lower(k) == name; });
  };
  if (std::none_of(bindings.begin(), bindings.end(), bound)) return false;
  if (ev.repeat) return true;  // a held key acts once, and its repeats do not reach the dialog it opened
  for (const KeyBinding& b : bindings) {
    if (!bound(b) || !b.close) continue;
    const std::string what = pressCloseButton(*b.close, wm);
    if (what.empty()) continue;
    log.write("[keys] " + b.action + " -> " + what);
    return true;
  }
  for (const KeyBinding& b : bindings) {
    if (!bound(b)) continue;
    for (const std::string& button : b.buttons) {
      if (!wm.pressButtonNamed(button)) continue;
      log.write("[keys] " + b.action + " -> " + button);
      return true;
    }
  }
  return false;
}

std::optional<CloseRule> readEscapeRule(ScriptContext& ctx) {
  lua_State* L = ctx.lua.L();
  const int top = lua_gettop(L);
  std::optional<CloseRule> res;
  lua_getglobal(L, "Enhance");
  if (lua_istable(L, -1)) {
    lua_pushstring(L, "escapeCloses");
    lua_gettable(L, -2);
    if (!lua_isnil(L, -1)) res = toCloseRule(ctx, "Enhance.escapeCloses");
  }
  lua_settop(L, top);
  return res;
}

bool pressEscape(const std::optional<CloseRule>& rule, bool& consumed, ui::WindowManager& wm, const ui::KeyEvent& ev, Log& log) {
  if (lower(ev.name) != "escape") return false;
  if (!ev.repeat) consumed = false;
  if (ev.shift || ev.ctrl || ev.alt || ev.gui) return false;
  // Without this a held Escape would close the book and then open the pause dialog of the view under it.
  if (ev.repeat) return consumed;
  if (!rule) return false;
  const std::string what = pressCloseButton(*rule, wm);
  if (what.empty()) return false;
  log.write("[keys] escape -> " + what);
  consumed = true;
  return true;
}

void applyKeyOverrides(const std::map<std::string, std::string>& keys, Config& config, Log& log) {
  for (const auto& [name, value] : keys) {
    const bool known = std::any_of(std::begin(kKeyActions), std::end(kKeyActions), [&](const KeyAction& a) { return name == a.id; });
    if (known) config.set("key." + name, value);
    else log.write("[keys] unknown action '" + name + "' in games.cfg");
  }
}

}  // namespace choco::script
