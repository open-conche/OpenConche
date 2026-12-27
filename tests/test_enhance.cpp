// Enhancements (docs/design/enhancements.md): the wheel event, the two hooks, the embedded overlay and the switch.
#include <doctest/doctest.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ScriptHarness.h"
#include "gfx/TextureCache.h"
#include "script/Embedded.h"
#include "script/Enhancements.h"
#include "script/KeyActions.h"
#include "script/ScriptHost.h"
#include "ui/Input.h"
#include "ui/WindowManager.h"
#include "ui/widgets/InputWidgets.h"
#include "ui/widgets/Widgets.h"

using namespace choco;
using ui::ButtonWindow;
using ui::InputEvent;

namespace {

const char* kPush = "{'image/bt_up','image/bt_down','image/bt_over'}";

std::string buttonLua(const std::string& fields) {
  return "do local t = { typename = 'Button', " + fields + " }; GenericCreate(t); PostCreate(t, 'Button'); PopWindow() end";
}

// Runs a delivered command function the way a command runs (the window side hands it over through the sink), and
// records what was delivered.
struct Sink : ui::ScriptSink {
  lua_State* L = nullptr;
  int commands = 0;
  std::map<std::string, std::string> globals;
  void deliver(const ui::Message*, const script::LuaRef* cmd) override {
    if (!cmd) return;
    ++commands;
    callProtected(*cmd);
  }
  void runInScript(const script::LuaRef& fn) override { callProtected(fn); }
  bool callProtected(const script::LuaRef& fn) override {
    const int top = lua_gettop(L);
    fn.push(L);
    const bool ok = lua_pcall(L, 0, 0, 0) == 0;
    lua_settop(L, top);
    return ok;
  }
  void setGlobalString(const char* n, std::string_view v) override { globals[n] = std::string(v); }
};

struct Plain : ui::Window {
  Plain(ui::WindowManager& wm, const char* n) : Window(wm) { setName(n); }
};

ui::Window& addPlain(ui::Window& parent, const char* name, gfx::RectI r) {
  auto p = std::make_unique<Plain>(parent.manager(), name);
  p->setRect(r);
  return parent.adoptFront(std::move(p));
}

InputEvent wheel(float x, float y, int notches, bool inArea = true) {
  InputEvent e;
  e.type = InputEvent::Type::Wheel;
  e.x = x;
  e.y = y;
  e.wheel = notches;
  e.inArea = inArea;
  return e;
}

// A booted host over the modal fixture with the button textures; `on` sets the `enhancements` switch.
struct Env : test::ScriptEnv {
  explicit Env(bool on)
      : ScriptEnv(std::string(CHOCO_TEST_ASSETS) + "/ui/modal"),
        btnFs(std::string(CHOCO_TEST_ASSETS) + "/button", ""),
        cache(btnFs, nullptr),
        host(ctx) {
    if (on) config.set("enhancements", "1");
    wm.setTextures(&cache);
    sink.L = lua.L();
    wm.setScriptSink(&sink);  // after the host took it
    booted = host.boot();
  }
  ButtonWindow* button(const char* name) { return dynamic_cast<ButtonWindow*>(wm.findInTopModal(name)); }
  void click(float x, float y) {
    InputEvent m;
    m.type = InputEvent::Type::MouseMove;
    m.x = x;
    m.y = y;
    wm.handleInput(m);
    m.type = InputEvent::Type::MouseDown;
    wm.handleInput(m);
    m.type = InputEvent::Type::MouseUp;
    wm.handleInput(m);
  }
  assets::AssetFS btnFs;
  gfx::TextureCache cache;
  script::ScriptHost host;
  Sink sink;
  bool booted = false;
};

}  // namespace

TEST_CASE("enhance: the switch off installs nothing") {
  Env e(false);
  REQUIRE(e.booted);
  CHECK(e.log.contains("[enhancements] off"));
  CHECK(e.isNil("Enhance"));
  CHECK(e.isNil("EnhanceClose"));
  CHECK(e.isNil("EnhanceWindowExists"));
  CHECK(e.isNil("EnhanceHasButtonGraphic"));
  CHECK(e.isNil("EnhanceButtonGraphic"));
  CHECK(e.isNil("EnhanceSetText"));
  CHECK_FALSE(e.wm.hasWheelHook());
  CHECK_FALSE(static_cast<bool>(e.wm.commandHook()));
  // A wheel is dropped: nothing under it is touched and no focus or hover changes.
  const ui::WindowId focus = e.wm.focus(), hover = e.wm.hover();
  e.wm.handleInput(wheel(100, 100, 3));
  CHECK(e.wm.focus() == focus);
  CHECK(e.wm.hover() == hover);
  // A press goes through untouched.
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'ok', close = true, graphics = ") + kPush + ", command = function() gRan = 1 end")) == 0);
  e.click(5, 5);
  CHECK(e.sink.commands == 1);
  CHECK(e.getNumber("gRan") == 1);
  CHECK(e.sink.globals["gReturnValue"] == "ok");  // the original press set it
  CHECK(e.wm.pendingMessages() == 2);             // the close request and kButtonPress
  CHECK(e.wm.closePending(e.wm.topModal()->id()));
}

TEST_CASE("enhance: any value but 1 is off") {
  for (const char* v : {"", "0", "yes"}) {
    test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
    probe.config.set("enhancements", v);
    script::ScriptHost host(probe.ctx);
    REQUIRE(host.boot());
    CHECK(probe.isNil("Enhance"));
    CHECK(probe.log.contains("[enhancements] off"));
  }
}

TEST_CASE("enhance: the switch on loads the overlay, the natives and the hooks") {
  Env e(true);
  REQUIRE(e.booted);
  CHECK(e.log.contains("[enhancements] on (choc3)"));
  CHECK(e.getString("Enhance") == "table");
  CHECK(e.getString("EnhanceClose") == "function");
  CHECK(e.getString("EnhanceWindowExists") == "function");
  CHECK(e.getString("EnhanceHasButtonGraphic") == "function");
  CHECK(e.getString("EnhanceButtonGraphic") == "function");
  CHECK(e.getString("EnhanceSetText") == "function");
  CHECK(e.wm.hasWheelHook());
  CHECK(static_cast<bool>(e.wm.commandHook()));
  // The default handlers do nothing.
  e.wm.handleInput(wheel(100, 100, 1));
  REQUIRE(e.run("assert(Enhance.onWheel(1, {}) == nil and Enhance.beforeCommand('a', nil, false) == nil)") == 0);
}

TEST_CASE("enhance: embedded overlays by game id") {
  CHECK_FALSE(script::embeddedEnhanceShared().empty());
  CHECK_FALSE(script::embeddedEnhanceFor("choc1").empty());
  CHECK_FALSE(script::embeddedEnhanceFor("choc2").empty());
  CHECK_FALSE(script::embeddedEnhanceFor("choc3").empty());  // Reforged shares the module id
  CHECK(script::embeddedEnhanceFor("greatcc").empty());
  CHECK(script::embeddedEnhanceFor("").empty());
}

TEST_CASE("enhance: helpers") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE_MESSAGE(e.run("assert(Enhance.has({'a','b'}, 'b') and not Enhance.has({'a'}, 'c') and not Enhance.has(nil, 'c'))\n"
                        "assert(Enhance.number('12') == 12 and Enhance.number('x') == 0 and Enhance.number(nil) == 0)\n"
                        "assert(Enhance.clamp(5, 0, 3) == 3 and Enhance.clamp(-1, 0, 3) == 0 and Enhance.clamp(2, 0, 3) == 2)") == 0,
                  e.lastError);
}

TEST_CASE("enhance: the wheel hook sees every shown window under the pointer, front to back, parent after children") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  ui::Window& modal = *e.wm.topModal();
  ui::Window& outer = addPlain(modal, "outer", {100, 100, 200, 200});
  addPlain(outer, "inner", {10, 10, 50, 50});
  addPlain(outer, "front", {20, 20, 50, 50});     // adopted last: frontmost
  addPlain(outer, "away", {150, 150, 20, 20});    // does not hold the pointer
  addPlain(outer, "", {0, 0, 200, 200});          // unnamed: left out of the names
  ui::Window& hid = addPlain(outer, "hid", {0, 0, 200, 200});
  hid.setShown(false);
  addPlain(hid, "hidkid", {0, 0, 10, 10});        // under a hidden window
  REQUIRE(e.run("gNames = nil; gNotches = nil\n"
                "function Enhance.onWheel(n, names) gNames = table.concat(names, ','); gNotches = n; return true end") == 0);
  e.wm.handleInput(wheel(135, 135, 2));  // outer-relative (35, 35): inside inner (10..60) and front (20..70)
  CHECK(e.getString("gNames") == "front,inner,outer,mb");
  CHECK(e.getNumber("gNotches") == 2);
  e.wm.handleInput(wheel(410, 410, -1));  // outside outer
  CHECK(e.getString("gNames") == "mb");
  CHECK(e.getNumber("gNotches") == -1);
  // The letterbox bars: dropped.
  REQUIRE(e.run("gNames = 'untouched'") == 0);
  e.wm.handleInput(wheel(-10, 300, 1, false));
  CHECK(e.getString("gNames") == "untouched");
  // A window of a modal below the top is not offered.
  REQUIRE(e.run("PushModal('upper')") == 0);
  e.wm.handleInput(wheel(135, 135, 1));
  CHECK(e.getString("gNames") == "upper");
}

TEST_CASE("enhance: the input filter sees the wheel and can consume it") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("gCalls = 0; function Enhance.onWheel() gCalls = gCalls + 1 return true end") == 0);
  int seen = 0;
  bool eat = true;
  e.wm.setInputFilter([&](const InputEvent& ev) {
    seen += ev.type == InputEvent::Type::Wheel;
    return eat;
  });
  e.wm.handleInput(wheel(10, 10, 1));
  CHECK(seen == 1);
  CHECK(e.getNumber("gCalls") == 0);
  eat = false;
  e.wm.handleInput(wheel(10, 10, 1));
  CHECK(e.getNumber("gCalls") == 1);
}

TEST_CASE("enhance: a string result presses that button once per notch, after the call returns") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'down', x = 0, y = 0, graphics = ") + kPush + ", command = function() gDown = (gDown or 0) + 1 end")) == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'up', x = 100, y = 0, graphics = ") + kPush + ", command = function() gUp = (gUp or 0) + 1 end")) == 0);
  REQUIRE(e.run("function Enhance.onWheel(n, names)\n"
                "  gDuring = gDown or 0\n"
                "  if n > 0 then return 'up' end\n"
                "  if n < -5 then return 'missing' end\n"
                "  return 'down'\n"
                "end") == 0);
  e.wm.handleInput(wheel(300, 300, 3));
  CHECK(e.getNumber("gUp") == 3);
  CHECK(e.getNumber("gDuring") == 0);
  e.wm.handleInput(wheel(300, 300, -2));
  CHECK(e.getNumber("gDown") == 2);
  e.wm.handleInput(wheel(300, 300, -9));  // no such button: a quiet no-op
  CHECK(e.getNumber("gDown") == 2);
  // A hidden button, or one under a hidden parent, is not pressed.
  e.button("down")->setShown(false);
  e.wm.handleInput(wheel(300, 300, -1));
  CHECK(e.getNumber("gDown") == 2);
}

TEST_CASE("enhance: true, false and nil results press nothing") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'b', graphics = ") + kPush + ", command = function() gB = (gB or 0) + 1 end")) == 0);
  for (const char* r : {"true", "false", "nil"}) {
    REQUIRE(e.run(std::string("function Enhance.onWheel() return ") + r + " end") == 0);
    e.wm.handleInput(wheel(300, 300, 1));
  }
  CHECK(e.getNumber("gB") == 0);
}

TEST_CASE("enhance: a Lua error in a hook is logged once per text and counts as not handled") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'ok', close = true, graphics = ") + kPush + ", command = function() gRan = (gRan or 0) + 1 end")) == 0);
  REQUIRE(e.run("function Enhance.onWheel() error('wheel boom') end\n"
                "function Enhance.beforeCommand() error('command boom') end") == 0);
  for (int i = 0; i < 3; ++i) e.wm.handleInput(wheel(300, 300, 1));
  int wheelLines = 0, cmdLines = 0;
  for (const auto& l : e.log.lines()) {
    wheelLines += l.find("wheel boom") != std::string::npos;
    cmdLines += l.find("command boom") != std::string::npos;
  }
  CHECK(wheelLines == 1);
  e.click(5, 5);
  e.click(5, 5);
  CHECK(e.getNumber("gRan") == 2);  // the press went ahead as the original
  for (const auto& l : e.log.lines()) cmdLines += l.find("command boom") != std::string::npos;
  CHECK(cmdLines == 1);
}

TEST_CASE("enhance: the command hook leaves a press alone on nil, replaces it with a function") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'ok', close = true, graphics = ") + kPush + ", command = function() gOrig = (gOrig or 0) + 1 end")) == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'plain', x = 100, graphics = ") + kPush)) == 0);  // no command, no close
  REQUIRE(e.run("gArgs = ''\n"
                "function Enhance.beforeCommand(name, original, closes)\n"
                "  gArgs = gArgs .. name .. ':' .. type(original) .. ':' .. tostring(closes) .. ';'\n"
                "  return nil\n"
                "end") == 0);
  // nil: the press is exactly as it was: the command, the close request and kButtonPress.
  e.click(5, 5);
  CHECK(e.getNumber("gOrig") == 1);
  CHECK(e.sink.globals["gReturnValue"] == "ok");
  CHECK(e.wm.pendingMessages() == 2);
  CHECK(e.getString("gArgs") == "ok:function:true;");
}

TEST_CASE("enhance: a replacement runs where a command runs and decides whether to call the original and close") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'ok', close = true, graphics = ") + kPush + ", command = function() gOrig = (gOrig or 0) + 1 end")) == 0);
  // A replacement that does nothing: no command, no close request, no gReturnValue; kButtonPress still posts.
  REQUIRE(e.run("function Enhance.beforeCommand(name, original, closes) return function() gRep = (gRep or 0) + 1 end end") == 0);
  e.click(5, 5);
  CHECK(e.getNumber("gRep") == 1);
  CHECK(e.isNil("gOrig"));
  CHECK(e.sink.commands == 1);
  CHECK(e.sink.globals.count("gReturnValue") == 0);
  CHECK(e.wm.pendingMessages() == 1);
  e.wm.dispatchMessages();
  // A replacement that calls the original and closes with Enhance.close.
  REQUIRE(e.run("function Enhance.beforeCommand(name, original, closes)\n"
                "  return function() original() Enhance.close(name) end\n"
                "end") == 0);
  e.click(5, 5);
  CHECK(e.getNumber("gOrig") == 1);
  CHECK(e.getString("gReturnValue") == "ok");  // EnhanceClose sets it through the host
  CHECK(e.wm.pendingMessages() == 2);          // the close request and kButtonPress
}

TEST_CASE("enhance: the command hook is not consulted for a button with neither command nor close") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'plain', graphics = ") + kPush)) == 0);
  REQUIRE(e.run("gCalled = 0; function Enhance.beforeCommand() gCalled = gCalled + 1 end") == 0);
  e.click(5, 5);
  CHECK(e.getNumber("gCalled") == 0);
}

TEST_CASE("enhance: EnhanceWindowExists looks at the top modal") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'go', graphics = ") + kPush + ", command = function() gGo = 1 end")) == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'nocmd', x = 100, graphics = ") + kPush)) == 0);
  REQUIRE_MESSAGE(e.run("assert(EnhanceWindowExists('go') and EnhanceWindowExists('nocmd') and not EnhanceWindowExists('nope'))") == 0,
                  e.lastError);
  e.button("go")->setShown(false);
  REQUIRE(e.run("assert(not EnhanceWindowExists('go'))") == 0);
  REQUIRE(e.run("PushModal('upper')") == 0);
  REQUIRE_MESSAGE(e.run("assert(not EnhanceWindowExists('nocmd'))") == 0, e.lastError);
}

TEST_CASE("enhance: EnhanceHasButtonGraphic sees a shown button by its idle graphic, EnhanceButtonGraphic names the pressed one") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'go', graphics = ") + kPush + ", command = function() end")) == 0);
  REQUIRE_MESSAGE(e.run("assert(EnhanceHasButtonGraphic('image/bt_up') and not EnhanceHasButtonGraphic('image/bt_down'))\n"
                        "assert(not EnhanceHasButtonGraphic('image/none') and EnhanceButtonGraphic() == nil)") == 0,
                  e.lastError);
  REQUIRE(e.run("function Enhance.beforeCommand(name, original, closes) gSeen = EnhanceButtonGraphic() end") == 0);
  e.click(5, 5);
  CHECK(e.getString("gSeen") == "image/bt_up");
  REQUIRE(e.run("assert(EnhanceButtonGraphic() == nil)") == 0);
  e.button("go")->setShown(false);
  REQUIRE(e.run("assert(not EnhanceHasButtonGraphic('image/bt_up'))") == 0);
}

TEST_CASE("enhance: EnhanceSetText sets a TextEdit as typing would, running its onkey") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE_MESSAGE(e.run("gKeys = 0\n"
                        "do local t = { typename = 'TextEdit', name = 'count', x = 0, y = 0, w = 100, h = 20, length = 7, label = '0',\n"
                        "  clearinitial = true, ignore = kNumbersOnly, onkey = function() gKeys = gKeys + 1 gSeen = GetLabel('count') end }\n"
                        "  GenericCreate(t); PostCreate(t, 'TextEdit'); PopWindow() end") == 0,
                  e.lastError);
  auto* edit = dynamic_cast<ui::TextEditWindow*>(e.wm.findInTopModal("count"));
  REQUIRE(edit);
  const auto before = e.wm.pendingMessages();
  REQUIRE_MESSAGE(e.run("assert(EnhanceSetText('count', '42') == true)") == 0, e.lastError);
  CHECK(edit->text() == "42");
  CHECK(e.getNumber("gKeys") == 1);
  CHECK(e.getString("gSeen") == "42");
  CHECK(e.wm.pendingMessages() == before + 1);  // kTextEditChanged
  CHECK_FALSE(edit->initialPending());
  // Plain SetLabel does not run onkey; and the pending initial text is not cleared again by the next key.
  REQUIRE(e.run("SetLabel('count', '7')") == 0);
  CHECK(e.getNumber("gKeys") == 1);
  REQUIRE(e.run("assert(EnhanceSetText('count', '8'))") == 0);
  CHECK(edit->text() == "8");
  CHECK(e.getNumber("gKeys") == 2);
  // No such field, not a TextEdit, or a missing argument: false, nothing changes.
  REQUIRE_MESSAGE(e.run(buttonLua(std::string("name = 'b', graphics = ") + kPush)) == 0, e.lastError);
  REQUIRE(e.run("assert(EnhanceSetText('nope', '1') == false and EnhanceSetText('b', '1') == false and EnhanceSetText('count') == false)") == 0);
  CHECK(e.getNumber("gKeys") == 2);
}

TEST_CASE("enhance: a close button is pressed once however many notches arrive") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'ok', close = true, graphics = ") + kPush + ", command = function() gRan = (gRan or 0) + 1 end")) == 0);
  REQUIRE(e.run("function Enhance.onWheel() return 'ok' end") == 0);
  e.wm.handleInput(wheel(300, 300, 3));
  CHECK(e.getNumber("gRan") == 1);
  CHECK(e.wm.pendingMessages() == 2);
}

TEST_CASE("enhance: the notch loop stops when the press changed the top modal") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'more', graphics = ") + kPush +
                          ", command = function() gMore = (gMore or 0) + 1; PushModal('next') end")) == 0);
  REQUIRE(e.run("function Enhance.onWheel() return 'more' end") == 0);
  e.wm.handleInput(wheel(300, 300, 4));
  CHECK(e.getNumber("gMore") == 1);
}

TEST_CASE("enhance: the wheel finds the children of a modal smaller than they are") {
  Env e(true);
  REQUIRE(e.booted);
  REQUIRE(e.run("PushModal('mb')") == 0);
  ui::Window& modal = *e.wm.topModal();
  modal.setRect({0, 0, 50, 50});
  ui::Window& big = addPlain(modal, "big", {0, 0, 400, 400});
  addPlain(big, "far", {200, 200, 50, 50});
  REQUIRE(e.run("gNames = nil; function Enhance.onWheel(n, names) gNames = table.concat(names, ','); return true end") == 0);
  e.wm.handleInput(wheel(220, 220, 1));  // outside the modal's own rect, inside its child
  CHECK(e.getString("gNames") == "far,big,mb");
}

TEST_CASE("enhance: destroying the host removes both hooks") {
  test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
  probe.config.set("enhancements", "1");
  {
    script::ScriptHost host(probe.ctx);
    REQUIRE(host.boot());
    CHECK(probe.wm.hasWheelHook());
    CHECK(static_cast<bool>(probe.wm.commandHook()));
  }
  CHECK_FALSE(probe.wm.hasWheelHook());
  CHECK_FALSE(static_cast<bool>(probe.wm.commandHook()));
}

TEST_CASE("enhance: every embedded overlay compiles and runs cleanly for its game") {
  for (const char* id : {"choc1", "choc2", "choc3"}) {
    CAPTURE(id);
    test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
    script::loadOverlay(probe.ctx, id, script::embeddedEnhanceShared(), script::embeddedEnhanceFor(id));
    CHECK(probe.log.contains(std::string("[enhancements] on (") + id + ")"));
    CHECK_FALSE(probe.log.contains("[enhancements] off"));
    for (const auto& l : probe.log.lines()) CHECK_MESSAGE(l.find("[engine-error]") == std::string::npos, l);
    CHECK(probe.getString("Enhance") == "table");
    CHECK(probe.wm.hasWheelHook());
    CHECK(static_cast<bool>(probe.wm.commandHook()));
    // The handlers feature-detect: with none of the game's windows or globals present they return nil.
    REQUIRE_MESSAGE(probe.run("assert(not Enhance.onWheel(1, {}) and not Enhance.onWheel(-1, {'x'}))\n"
                              "assert(Enhance.beforeCommand('x', nil, false) == nil)") == 0,
                    probe.lastError);
  }
}

TEST_CASE("enhance: a failing overlay boots as off") {
  const char* bad[] = {"error('boom')", "this is not lua ("};
  for (const char* gameCode : bad) {
    CAPTURE(gameCode);
    test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
    script::loadOverlay(probe.ctx, "choc3", script::embeddedEnhanceShared(), gameCode);
    CHECK(probe.log.contains("[enhancements] enhance_choc3.lua"));
    CHECK(probe.log.contains("[enhancements] off"));
    CHECK_FALSE(probe.log.contains("[enhancements] on"));
    CHECK(probe.isNil("Enhance"));
    for (const char* n : {"EnhanceClose", "EnhanceWindowExists", "EnhanceHasButtonGraphic", "EnhanceButtonGraphic", "EnhanceSetText"})
      CHECK_MESSAGE(probe.isNil(n), n);
    CHECK_FALSE(probe.wm.hasWheelHook());
    CHECK_FALSE(static_cast<bool>(probe.wm.commandHook()));
  }
  // The shared file failing is the same.
  test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
  script::loadOverlay(probe.ctx, "choc3", "error('shared boom')", script::embeddedEnhanceFor("choc3"));
  CHECK(probe.log.contains("[enhancements] enhance.lua"));
  CHECK(probe.isNil("Enhance"));
  CHECK_FALSE(probe.wm.hasWheelHook());
}

namespace {

// The real host as the script sink (Main is a coroutine waiting for messages), over the button textures.
struct CoEnv : test::ScriptEnv {
  CoEnv()
      : ScriptEnv(std::string(CHOCO_TEST_ASSETS) + "/enhance/main"),
        btnFs(std::string(CHOCO_TEST_ASSETS) + "/button", ""),
        cache(btnFs, nullptr),
        host(ctx) {
    config.set("enhancements", "1");
    wm.setTextures(&cache);
    booted = host.boot();
  }
  void click(float x, float y) {
    InputEvent m;
    m.type = InputEvent::Type::MouseMove;
    m.x = x;
    m.y = y;
    wm.handleInput(m);
    m.type = InputEvent::Type::MouseDown;
    wm.handleInput(m);
    m.type = InputEvent::Type::MouseUp;
    wm.handleInput(m);
  }
  assets::AssetFS btnFs;
  gfx::TextureCache cache;
  script::ScriptHost host;
  bool booted = false;
};

}  // namespace

TEST_CASE("enhance: a replacement resumed into Main may open a modal") {
  CoEnv e;
  REQUIRE(e.booted);
  for (int i = 1; i <= 3; ++i) e.host.tick(i * 17.0);
  REQUIRE(e.host.state() == script::ScriptHost::CoState::WaitingMessage);
  REQUIRE(e.run("PushModal('mb')") == 0);
  REQUIRE(e.run(buttonLua(std::string("name = 'ok', close = true, graphics = ") + kPush + ", command = function() gOrig = 1 end")) == 0);
  REQUIRE(e.run("function Enhance.beforeCommand(name, original, closes)\n"
                "  return function() PushModal('inner'); gOpened = 1 end\n"
                "end") == 0);
  const ui::WindowId before = e.wm.topModal()->id();
  e.click(5, 5);
  CHECK(e.getNumber("gOpened") == 1);
  CHECK(e.isNil("gOrig"));
  CHECK(e.wm.topModal()->id() != before);
  CHECK(e.host.state() == script::ScriptHost::CoState::WaitingMessage);
}

namespace {

// A harness with its own texture cache, for the item-picture switch (docs/design/hires-items.md section 5).
struct HiresEnv : test::ScriptEnv {
  HiresEnv() : ScriptEnv(std::string(CHOCO_TEST_ASSETS) + "/ui/modal"), btnFs(std::string(CHOCO_TEST_ASSETS) + "/button", ""), cache(btnFs, nullptr) {
    wm.setTextures(&cache);
  }
  void load(std::string_view gameCode) { script::loadOverlay(ctx, "choc3", script::embeddedEnhanceShared(), gameCode); }
  assets::AssetFS btnFs;
  gfx::TextureCache cache;
};

}  // namespace

TEST_CASE("enhance: Enhance.hiresFolder reaches the texture cache only from a clean overlay") {
  SUBCASE("every embedded overlay names its folder") {
    for (const char* id : {"choc1", "choc2", "choc3"}) {
      CAPTURE(id);
      HiresEnv e;
      script::loadOverlay(e.ctx, id, script::embeddedEnhanceShared(), script::embeddedEnhanceFor(id));
      CHECK(e.cache.detailFolder() == (std::string(id) == "choc3" ? "items" : "item"));
    }
  }
  SUBCASE("through the host: off leaves it empty, on sets it") {
    Env off(false);
    CHECK(off.cache.detailFolder().empty());
    Env on(true);
    CHECK(on.cache.detailFolder() == "items");
  }
  SUBCASE("a string is applied") {
    HiresEnv e;
    e.load("Enhance.hiresFolder = 'pics'");
    CHECK(e.cache.detailFolder() == "pics");
  }
  SUBCASE("missing leaves it empty") {
    HiresEnv e;
    e.load("local x = 1");
    CHECK(e.cache.detailFolder().empty());
    CHECK_FALSE(e.log.contains("hiresFolder"));
  }
  SUBCASE("a wrong type is ignored and logged") {
    for (const char* v : {"true", "42", "{}", "function() end"}) {
      CAPTURE(v);
      HiresEnv e;
      e.load(std::string("Enhance.hiresFolder = ") + v);
      CHECK(e.cache.detailFolder().empty());
      CHECK(e.log.contains("[enhancements] Enhance.hiresFolder is not a string; ignored"));
      CHECK(e.log.contains("[enhancements] on (choc3)"));
    }
  }
  SUBCASE("a broken overlay leaves it empty, even after the flag was assigned") {
    for (const char* code : {"Enhance.hiresFolder = 'items'\nerror('boom')", "Enhance.hiresFolder = 'items'\nthis is not lua ("}) {
      HiresEnv e;
      e.load(code);
      CHECK(e.cache.detailFolder().empty());
      CHECK(e.log.contains("[enhancements] off"));
    }
    HiresEnv e;
    script::loadOverlay(e.ctx, "choc3", "Enhance = {} Enhance.hiresFolder = 'items' error('shared boom')", "Enhance.hiresFolder = 'items'");
    CHECK(e.cache.detailFolder().empty());
  }
  SUBCASE("a failure clears a folder set earlier") {
    HiresEnv e;
    e.cache.setDetailFolder("items");
    e.load("error('boom')");
    CHECK(e.cache.detailFolder().empty());
  }
  SUBCASE("shutdown clears it") {
    HiresEnv e;
    e.load("Enhance.hiresFolder = 'items'");
    REQUIRE(e.cache.detailFolder() == "items");
    script::shutdownEnhancements(e.ctx);
    CHECK(e.cache.detailFolder().empty());
  }
  SUBCASE("destroying the host clears it") {
    HiresEnv e;
    e.config.set("enhancements", "1");
    {
      script::ScriptHost host(e.ctx);
      REQUIRE(host.boot());
      CHECK(e.cache.detailFolder() == "items");
    }
    CHECK(e.cache.detailFolder().empty());
  }
  SUBCASE("no texture cache is fine") {
    test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
    probe.wm.setTextures(nullptr);
    script::loadOverlay(probe.ctx, "choc3", script::embeddedEnhanceShared(), "Enhance.hiresFolder = 'items'");
    CHECK(probe.log.contains("[enhancements] on (choc3)"));
    script::shutdownEnhancements(probe.ctx);
  }
}

// ---- key bindings (docs/design/keybinds.md) ---------------------------------------------------------------------

namespace {

// Records the keys that reach it, and consumes them all or none.
struct KeyEater : ui::Window {
  KeyEater(ui::WindowManager& wm, bool all) : Window(wm), eat(all) { setName("eater"); }
  bool onKeyDown(const ui::KeyEvent& ev) override {
    seen += ev.name;
    return eat;
  }
  bool eat;
  std::string seen;
};

const char* kBindings =
    "Enhance.keyButtons = { inventory = { 'btn_inv' }, recipes = { 'recipe' }, quest_log = { 'msgs' },\n"
    "  map_port = { 'to_map', 'to_port' } }";

// A host with the switch off, over which a test loads its own key table; a modal `mb` on top.
struct KeyEnv : Env {
  KeyEnv() : Env(false) { wm.setSoundHook([this](const std::string& f, bool) { sounds.push_back(f); }); }
  void load(std::string_view gameCode = kBindings) {
    script::loadOverlay(ctx, "choc3", script::embeddedEnhanceShared(), gameCode);
    REQUIRE(run("PushModal('mb')") == 0);
  }
  // A button that counts its presses in the global g_<name>.
  void add(const std::string& name, const char* fields = "") {
    REQUIRE_MESSAGE(run(buttonLua("name = '" + name + "', " + fields + "graphics = " + kPush + ", command = function() g_" + name +
                                  " = (g_" + name + " or 0) + 1 end")) == 0,
                    lastError);
  }
  double presses(const std::string& name) { return getNumber(("g_" + name).c_str()); }
  KeyEater& eater(bool all) {
    auto p = std::make_unique<KeyEater>(wm, all);
    auto& res = static_cast<KeyEater&>(wm.topModal()->adoptFront(std::move(p)));
    wm.setFocus(res.id());
    return res;
  }
  void key(ui::KeyEvent ev) {
    InputEvent e;
    e.type = InputEvent::Type::Key;
    e.key = std::move(ev);
    wm.handleInput(e);
  }
  void key(const char* name) { key(ui::KeyEvent{name}); }
  std::vector<std::string> sounds;
};

}  // namespace

TEST_CASE("keys: a bound key presses the shown button once, as a click does, and is consumed") {
  KeyEnv e;
  e.load();
  e.add("btn_inv", "sound = 'sfx/click', ");
  KeyEater& w = e.eater(false);
  const auto before = e.wm.pendingMessages();
  e.key("I");
  CHECK(e.presses("btn_inv") == 1);
  CHECK(e.sink.commands == 1);
  CHECK(e.sounds == std::vector<std::string>{"sfx/click"});
  CHECK(e.wm.pendingMessages() == before + 1);  // kButtonPress only: no kPressAnyKey
  CHECK(w.seen.empty());
  CHECK(e.log.contains("[keys] inventory=I recipes=R quest_log=Q map_port=M factory_status=F yes=Y no=N"));
  CHECK(e.log.contains("[keys] inventory -> btn_inv"));
}

TEST_CASE("keys: Y and Enter press a popup's yes or accept, N its no or reject") {
  KeyEnv e;
  e.load("Enhance.keyButtons = { yes = { 'yes', 'accept' }, no = { 'no', 'reject' } }");
  e.add("accept");
  e.add("reject");
  e.key("Y");
  e.key("Return");
  e.key("Keypad Enter");
  CHECK(e.presses("accept") == 3);
  e.key("N");
  CHECK(e.presses("reject") == 1);
  ui::KeyEvent held{"Return"};
  held.repeat = true;
  e.key(held);
  CHECK(e.presses("accept") == 3);
}

TEST_CASE("keys: of two candidate buttons the shown one is pressed") {
  KeyEnv e;
  e.load();
  e.add("to_map");
  e.add("to_port");
  e.button("to_map")->setShown(false);
  e.key("M");
  CHECK(e.presses("to_port") == 1);
  e.button("to_map")->setShown(true);
  e.button("to_port")->setShown(false);
  e.key("M");
  CHECK(e.presses("to_map") == 1);
  CHECK(e.presses("to_port") == 1);
}

TEST_CASE("keys: without a shown button the key goes to the windows as if it were not bound") {
  KeyEnv e;
  e.load();
  auto falls = [&](KeyEater& w) {
    const auto before = e.wm.pendingMessages();
    e.key("I");
    CHECK(w.seen == "I");
    CHECK(e.wm.pendingMessages() == before + 1);  // kPressAnyKey
    CHECK_FALSE(e.log.contains("[keys] inventory ->"));
    CHECK(e.presses("btn_inv") == 0);
  };
  SUBCASE("no button") { falls(e.eater(false)); }
  SUBCASE("hidden button") {
    e.add("btn_inv");
    e.button("btn_inv")->setShown(false);
    falls(e.eater(false));
  }
  SUBCASE("hidden ancestor") {
    REQUIRE(e.run("GenericCreate({ typename = 'Window', name = 'holder', x = 0, y = 0, w = 200, h = 200 })") == 0);
    e.add("btn_inv");
    REQUIRE(e.run("PopWindow()") == 0);
    ui::Window* holder = e.wm.findInTopModal("holder");
    REQUIRE(holder);
    REQUIRE(holder->find("btn_inv"));
    holder->setShown(false);
    falls(e.eater(false));
  }
  SUBCASE("a button under another modal") {
    e.add("btn_inv");
    REQUIRE(e.run("PushModal('upper')") == 0);
    falls(e.eater(false));
  }
  SUBCASE("a window that is no button") {
    addPlain(*e.wm.topModal(), "btn_inv", {0, 0, 10, 10});
    falls(e.eater(false));
  }
}

TEST_CASE("keys: a focused window that consumes every key does not stop the binding") {
  KeyEnv e;
  e.load();
  e.add("recipe");
  KeyEater& w = e.eater(true);
  e.key("R");
  CHECK(e.presses("recipe") == 1);
  CHECK(w.seen.empty());
  e.key("X");  // unbound: as before
  CHECK(w.seen == "X");
}

TEST_CASE("keys: a focused text field gets the key; one focused under the top modal does not block") {
  KeyEnv e;
  e.load();
  e.add("btn_inv");
  REQUIRE_MESSAGE(e.run("do local t = { typename = 'TextEdit', name = 'field', x = 0, y = 100, w = 100, h = 20, length = 9, label = '' }\n"
                        "GenericCreate(t); PostCreate(t, 'TextEdit'); PopWindow() end") == 0,
                  e.lastError);
  ui::Window* field = e.wm.findInTopModal("field");
  REQUIRE(field);
  e.wm.setFocus(field->id());
  e.key("I");
  CHECK(e.presses("btn_inv") == 0);
  REQUIRE(e.run("PushModal('upper')") == 0);
  e.add("recipe");
  e.wm.setFocus(field->id());  // focus left behind in the modal below
  e.key("R");
  CHECK(e.presses("recipe") == 1);
}

TEST_CASE("keys: a modifier blocks the binding, a repeat is swallowed without a press") {
  KeyEnv e;
  e.load();
  e.add("btn_inv");
  KeyEater& w = e.eater(false);
  for (int m = 0; m < 4; ++m) {
    ui::KeyEvent ev{"I"};
    (m == 0 ? ev.shift : m == 1 ? ev.ctrl : m == 2 ? ev.alt : ev.gui) = true;
    e.key(ev);
  }
  CHECK(w.seen == "IIII");
  CHECK(e.presses("btn_inv") == 0);
  ui::KeyEvent held{"I"};
  held.repeat = true;
  e.key(held);
  CHECK(w.seen == "IIII");
  CHECK(e.presses("btn_inv") == 0);
  e.button("btn_inv")->setShown(false);
  e.key(held);  // bound, so swallowed even with nothing to press
  CHECK(w.seen == "IIII");
}

TEST_CASE("keys: overrides, none, two actions on one key, case and spaces") {
  KeyEnv e;
  e.config.set("key.inventory", "  space ");
  e.config.set("key.recipes", "NONE");
  e.config.set("key.quest_log", "M");  // shares map_port's key
  e.config.set("key.map_port", "");    // empty is the default
  e.load();
  e.add("btn_inv");
  e.add("recipe");
  e.add("msgs");
  e.add("to_map");
  CHECK(e.log.contains("[keys] inventory=space recipes=NONE quest_log=M map_port=M factory_status=F yes=Y no=N"));
  e.key("I");
  e.key("R");
  CHECK(e.presses("btn_inv") == 0);
  CHECK(e.presses("recipe") == 0);
  e.key("Space");
  CHECK(e.presses("btn_inv") == 1);
  // The first action in table order whose button is shown wins.
  e.key("M");
  CHECK(e.presses("msgs") == 1);
  CHECK(e.presses("to_map") == 0);
  e.button("msgs")->setShown(false);
  e.key("M");
  CHECK(e.presses("to_map") == 1);
}

TEST_CASE("keys: a malformed keyButtons entry is ignored and logged once, a missing table binds nothing") {
  SUBCASE("entries") {
    KeyEnv e;
    e.load("Enhance.keyButtons = { inventory = 'btn_inv', recipes = { 'recipe', 2 }, quest_log = { a = 'msgs' },\n"
           "  map_port = { 'to_map' } }");
    for (const char* n : {"btn_inv", "recipe", "msgs", "to_map"}) e.add(n);
    for (const char* k : {"I", "R", "Q", "M"}) e.key(k);
    CHECK(e.presses("btn_inv") == 0);
    CHECK(e.presses("recipe") == 0);
    CHECK(e.presses("msgs") == 0);
    CHECK(e.presses("to_map") == 1);
    for (const char* a : {"inventory", "recipes", "quest_log"}) {
      const std::string line = std::string("[enhancements] Enhance.keyButtons.") + a + " is not a list of names; ignored";
      int n = 0;
      for (const auto& l : e.log.lines()) n += l == line;
      CHECK_MESSAGE(n == 1, a);
    }
  }
  SUBCASE("no table") {
    for (const char* code : {"local x = 1", "Enhance.keyButtons = nil"}) {
      KeyEnv e;
      e.load(code);
      e.add("btn_inv");
      e.key("I");
      CHECK(e.presses("btn_inv") == 0);
      CHECK_FALSE(e.log.contains("keyButtons"));
    }
  }
}

TEST_CASE("keys: the switch off, a failing overlay and a destroyed host leave no hook") {
  Env off(false);
  CHECK_FALSE(off.wm.hasKeyHook());
  KeyEnv bad;
  bad.load("error('boom')");
  CHECK_FALSE(bad.wm.hasKeyHook());
  test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
  probe.config.set("enhancements", "1");
  {
    script::ScriptHost host(probe.ctx);
    REQUIRE(host.boot());
    CHECK(probe.wm.hasKeyHook());
  }
  CHECK_FALSE(probe.wm.hasKeyHook());
}

TEST_CASE("keys: each embedded overlay binds all four actions") {
  for (const char* id : {"choc1", "choc2", "choc3"}) {
    CAPTURE(id);
    test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
    script::loadOverlay(probe.ctx, id, script::embeddedEnhanceShared(), script::embeddedEnhanceFor(id));
    CHECK(probe.wm.hasKeyHook());
    REQUIRE_MESSAGE(probe.run("for _, a in ipairs({'inventory', 'recipes', 'quest_log', 'map_port'}) do\n"
                              "  assert(table.getn(Enhance.keyButtons[a]) > 0, a) end") == 0,
                    probe.lastError);
  }
}

TEST_CASE("keys: games.cfg overrides go into the config below --config; an unknown action is logged") {
  script::Config config;
  config.override("key.recipes", "X");
  script::Log log;
  log.setEcho(false);
  log.setKeep(true);
  script::applyKeyOverrides({{"inventory", "B"}, {"recipes", "C"}, {"jump", "J"}}, config, log);
  CHECK(config.get("key.inventory") == "B");
  CHECK(config.get("key.recipes") == "X");
  CHECK(config.find("key.jump") == nullptr);
  CHECK(log.contains("[keys] unknown action 'jump' in games.cfg"));
  CHECK(log.lines().size() == 1);
}

// ---- Escape in the recipe books (docs/design/keybinds.md section 10) --------------------------------------------

namespace {

const char* kByName = "Enhance.escapeCloses = { window = 'book', button = 'ok' }";
const char* kByLabel = "Enhance.escapeCloses = { window = 'book', label = 'close' }";

struct BookEnv : KeyEnv {
  ui::Window& book() { return addPlain(*wm.topModal(), "book", {0, 0, 10, 10}); }
  // A button without a name, counting its presses in g_<counter>.
  void addUnnamed(const std::string& counter, const std::string& fields) {
    REQUIRE_MESSAGE(run(buttonLua(fields + "graphics = " + kPush + ", command = function() g_" + counter + " = (g_" + counter +
                                  " or 0) + 1 end")) == 0,
                    lastError);
  }
  void escape(bool repeat = false) {
    ui::KeyEvent ev{"Escape"};
    ev.repeat = repeat;
    key(ev);
  }
  int escapeLines() const { return log.count("[keys] escape ->"); }
};

}  // namespace

TEST_CASE("keys: Escape presses the book's button only when window and button are shown in the top modal") {
  BookEnv e;
  e.load(kByName);
  e.log.setKeep(true);
  SUBCASE("both shown") {
    e.book();
    e.add("ok", "sound = 'sfx/click', ");
    KeyEater& w = e.eater(true);
    e.escape();
    CHECK(e.presses("ok") == 1);
    CHECK(e.sounds == std::vector<std::string>{"sfx/click"});
    CHECK(w.seen.empty());
    CHECK(e.log.contains("[keys] escape -> ok"));
  }
  auto passes = [&] {
    KeyEater& w = e.eater(true);
    e.escape();
    CHECK(w.seen == "Escape");
    CHECK(e.presses("ok") == 0);
    CHECK(e.escapeLines() == 0);
  };
  SUBCASE("no window") {
    e.add("ok");
    passes();
  }
  SUBCASE("hidden window") {
    e.book().setShown(false);
    e.add("ok");
    passes();
  }
  SUBCASE("hidden button") {
    e.book();
    e.add("ok");
    e.button("ok")->setShown(false);
    passes();
  }
  SUBCASE("another dialog with a button of that name") {
    e.book();
    REQUIRE(e.run("PushModal('upper')") == 0);
    e.add("ok");
    passes();
  }
  SUBCASE("the book under another dialog") {
    e.book();
    e.add("ok");
    REQUIRE(e.run("PushModal('upper')") == 0);
    passes();
  }
}

TEST_CASE("keys: the key that opened a popup presses its close button, and only in that popup") {
  BookEnv e;
  e.load("Enhance.keyButtons = { inventory = { 'open' } }\n"
         "Enhance.keyCloses = { inventory = { window = 'book', button = 'ok' } }");
  e.add("open");
  e.add("ok");
  e.key("I");  // no popup: the key opens
  CHECK(e.presses("open") == 1);
  CHECK(e.presses("ok") == 0);
  REQUIRE(e.run("PushModal('popup')") == 0);
  e.add("ok");
  e.key("I");  // an OK button in a dialog that is not this popup
  CHECK(e.presses("ok") == 0);
  e.book();
  ui::KeyEvent held{"I"};
  held.repeat = true;
  e.key(held);
  CHECK(e.presses("ok") == 0);
  e.key("I");
  CHECK(e.presses("ok") == 1);
  CHECK(e.log.contains("[keys] inventory -> ok"));
}

TEST_CASE("keys: a button with the popup's name is not the popup") {
  BookEnv e;
  e.load("Enhance.keyButtons = { inventory = { 'inventory' } }\n"
         "Enhance.keyCloses = { inventory = { window = 'inventory', button = 'ok' } }");
  e.add("inventory");
  e.add("ok");
  e.key("I");
  CHECK(e.presses("inventory") == 1);
  CHECK(e.presses("ok") == 0);
}

TEST_CASE("keys: an unnamed button is found by its label key, a named one with that label is not") {
  BookEnv e;
  e.load(kByLabel);
  e.book();
  e.add("named", "label = 'close', ");
  KeyEater& w = e.eater(true);
  e.escape();
  CHECK(e.presses("named") == 0);
  CHECK(w.seen == "Escape");
  e.addUnnamed("other", "label = 'help', ");
  e.addUnnamed("close", "label = 'close', ");
  e.escape();
  CHECK(e.getNumber("g_close") == 1);
  CHECK(e.getNumber("g_other") == 0);
  CHECK(e.log.contains("[keys] escape -> close"));
}

TEST_CASE("keys: the repeats of a consumed Escape are swallowed, others pass; a modifier passes") {
  BookEnv e;
  e.load(kByName);
  e.book();
  e.add("ok");
  KeyEater& w = e.eater(true);
  e.escape(true);  // nothing was consumed
  CHECK(w.seen == "Escape");
  for (int m = 0; m < 4; ++m) {
    ui::KeyEvent ev{"Escape"};
    (m == 0 ? ev.shift : m == 1 ? ev.ctrl : m == 2 ? ev.alt : ev.gui) = true;
    e.key(ev);
  }
  CHECK(e.presses("ok") == 0);
  w.seen.clear();
  e.escape();
  CHECK(e.presses("ok") == 1);
  e.button("ok")->setShown(false);  // the book is gone
  e.escape(true);
  e.escape(true);
  CHECK(w.seen.empty());
  e.escape();  // a new press resets it
  CHECK(w.seen == "Escape");
  e.escape(true);
  CHECK(w.seen == "EscapeEscape");
}

TEST_CASE("keys: with a close pending Escape is left to the windows") {
  BookEnv e;
  e.load(kByName);
  e.book();
  e.add("ok", "close = true, ");
  KeyEater& w = e.eater(true);
  // The command and close request are queued until the messages are dispatched.
  e.button("ok")->press();
  REQUIRE(e.wm.closePending(e.wm.topModal()->id()));
  e.escape();
  CHECK(w.seen == "Escape");
  CHECK(e.escapeLines() == 0);
}

TEST_CASE("keys: without a match a cancel button still answers Escape") {
  BookEnv e;
  e.load(kByName);
  e.book();
  e.add("abort", "cancel = true, ");
  e.escape();
  CHECK(e.presses("abort") == 1);
  CHECK(e.escapeLines() == 0);
}

TEST_CASE("keys: a missing or malformed escapeCloses does nothing, and the switch off has no rule") {
  SUBCASE("malformed, logged once") {
    for (const char* v : {"true", "{}", "{ window = 'book' }", "{ button = 'ok' }", "{ window = 3, button = 'ok' }",
                          "{ window = 'book', button = 'ok', label = 1 }"}) {
      CAPTURE(v);
      BookEnv e;
      e.load(std::string("Enhance.escapeCloses = ") + v);
      e.book();
      e.add("ok");
      e.escape();
      CHECK(e.presses("ok") == 0);
      int n = 0;
      for (const auto& l : e.log.lines()) n += l.find("Enhance.escapeCloses is not") != std::string::npos;
      CHECK(n == 1);
    }
  }
  SUBCASE("missing") {
    BookEnv e;
    e.load("local x = 1");
    e.book();
    e.add("ok");
    e.escape();
    CHECK(e.presses("ok") == 0);
    CHECK_FALSE(e.log.contains("escapeCloses"));
  }
  SUBCASE("switch off") {
    Env off(false);
    CHECK_FALSE(off.wm.hasKeyHook());
  }
}

TEST_CASE("keys: each embedded overlay names its recipe book") {
  for (const char* id : {"choc1", "choc2", "choc3"}) {
    CAPTURE(id);
    test::ScriptEnv probe(std::string(CHOCO_TEST_ASSETS) + "/ui/modal");
    script::loadOverlay(probe.ctx, id, script::embeddedEnhanceShared(), script::embeddedEnhanceFor(id));
    const auto rule = script::readEscapeRule(probe.ctx);
    REQUIRE(rule.has_value());
    CHECK_FALSE(rule->window.empty());
    CHECK(rule->button.empty() != rule->label.empty());
    CHECK_FALSE(probe.log.contains("escapeCloses"));
  }
}
