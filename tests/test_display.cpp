#include <doctest/doctest.h>

#include <SDL3/SDL.h>

#include <string>
#include <vector>

#include "platform/DisplayMode.h"
#include "platform/Window.h"

using choco::platform::chooseScale;

TEST_CASE("scale fallback") {
  CHECK(chooseScale(2, 2560, 1440) == 2);
  CHECK(chooseScale(2, 1920, 1080) == 1);  // 1200 tall does not fit 1080
  CHECK(chooseScale(2, 1600, 1200) == 2);
  CHECK(chooseScale(2, 1599, 1200) == 1);
  CHECK(chooseScale(1, 1920, 1080) == 1);
  CHECK(chooseScale(2, 640, 480) == 1);  // never below 1
  CHECK(chooseScale(0, 4000, 4000) == 1);
  CHECK(chooseScale(1.5, 1920, 1080) == 1.5);  // 1200x900 fits
  CHECK(chooseScale(1.5, 1100, 1080) == 1);    // 1200 wide does not: the whole number below
  CHECK(chooseScale(3.5, 2560, 1440) == 2);    // 3.5 and 3 do not fit 1440 tall, 2 does
  CHECK(choco::platform::scaledWindowSize(800, 1.5) == 1200);
  CHECK(choco::platform::scaledWindowSize(600, 1.25) == 750);
  CHECK(choco::platform::scaledWindowSize(800, 1.37) == 1096);
}

TEST_CASE("the cursor colour key: pure magenta becomes transparent, everything else stays") {
  // The shipped cursor pictures (cursor/cursor, cursor/gun_aimer?simple, image/cursor, image/gun_aimer) are the only
  // pfp art without a tRNS chunk: 8-bit paletted PNGs whose transparency is the (255,0,255) key.
  choco::gfx::ImageData img;
  img.width = 3;
  img.height = 1;
  img.rgba = {
      255, 0, 255, 255,  // magenta: the key
      255, 0, 254, 200,  // near-magenta: not the key (the art's anti-aliased edges keep their own alpha)
      10, 20, 30, 255,   // ordinary art
  };
  CHECK(choco::platform::Window::applyCursorColourKey(img));
  CHECK(img.rgba[0] == 255);  // the magenta pixel keeps its colour, only the alpha zeroes
  CHECK(img.rgba[3] == 0);
  CHECK(img.rgba[4] == 255);  // the near-magenta pixel is untouched (rgb and alpha)
  CHECK(img.rgba[5] == 0);
  CHECK(img.rgba[7] == 200);
  CHECK(img.rgba[8] == 10);  // ordinary art
  CHECK(img.rgba[9] == 20);
  CHECK(img.rgba[11] == 255);
  choco::gfx::ImageData empty;
  CHECK_FALSE(choco::platform::Window::applyCursorColourKey(empty));  // a broken image: no key, no crash
}

namespace {

struct Keyboard {
  choco::platform::Platform platform{true};
  choco::platform::WindowConfig cfg = [] {
    choco::platform::WindowConfig c;
    c.headless = true;
    return c;
  }();
  choco::platform::Window window{platform, cfg};

  static void editing(const char* text) {
    SDL_Event ev{};
    ev.type = SDL_EVENT_TEXT_EDITING;
    ev.edit.text = text;
    SDL_PushEvent(&ev);
  }
  static void text(const char* utf8) {
    SDL_Event ev{};
    ev.type = SDL_EVENT_TEXT_INPUT;
    ev.text.text = utf8;
    SDL_PushEvent(&ev);
  }
  static void key(SDL_Keycode k) {
    SDL_Event ev{};
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.key = k;
    ev.key.down = true;
    SDL_PushEvent(&ev);
  }
  std::vector<std::string> poll() {
    using T = choco::platform::InputEvent::Type;
    std::vector<std::string> out;
    for (const auto& e : window.pollEvents()) {
      if (e.type == T::Composition) out.push_back("C" + e.key);
      else if (e.type == T::Text) out.push_back("T" + e.key);
      else if (e.type == T::Key) out.push_back("K" + e.key);
    }
    return out;
  }
};

using Seen = std::vector<std::string>;

}  // namespace

TEST_CASE("composition: editing events become Composition events, and a dead key's commit arrives as text") {
  Keyboard k;
  REQUIRE(k.window.ok());
  k.poll();
  // SDL's Cocoa order for dead key then e: the mark, then "" and the composed letter, with no key-down for either.
  Keyboard::editing("\xc2\xa8");
  Keyboard::editing("");
  Keyboard::text("\xc3\xab");
  CHECK(k.poll() == Seen{"C\xc2\xa8", "C", "T\xc3\xab"});
}

TEST_CASE("composition: an editing key is dropped only while a composition is pending") {
  Keyboard k;
  REQUIRE(k.window.ok());
  k.poll();
  Keyboard::editing("\xc2\xa8");
  for (SDL_Keycode key : {SDLK_BACKSPACE, SDLK_DELETE, SDLK_LEFT, SDLK_RIGHT, SDLK_HOME, SDLK_END, SDLK_RETURN,
                          SDLK_KP_ENTER, SDLK_ESCAPE, SDLK_TAB})
    Keyboard::key(key);
  Keyboard::key(SDLK_E);
  CHECK(k.poll() == Seen{"C\xc2\xa8", "KE"});
  Keyboard::key(SDLK_BACKSPACE);
  CHECK(k.poll().empty());
  Keyboard::editing("");
  Keyboard::key(SDLK_BACKSPACE);
  CHECK(k.poll() == Seen{"C", "KBackspace"});
  Keyboard::editing("\xc2\xa8");
  Keyboard::text("x");
  Keyboard::key(SDLK_ESCAPE);
  CHECK(k.poll() == Seen{"C\xc2\xa8", "Tx", "KEscape"});
  Keyboard::editing("\xc2\xa8");
  k.poll();
  k.window.clearComposition();
  Keyboard::key(SDLK_RETURN);
  CHECK(k.poll() == Seen{"KReturn"});
  k.window.injectComposition("\xc2\xa8");
  REQUIRE(k.window.injectKey("Backspace"));
  k.window.injectComposition("");
  REQUIRE(k.window.injectKey("Backspace"));
  k.window.injectComposition("\xc2\xa8");
  k.window.injectText("\xc3\xab");
  REQUIRE(k.window.injectKey("Tab"));
  CHECK(k.poll() == Seen{"C\xc2\xa8", "C", "KBackspace", "C\xc2\xa8", "T\xc3\xab", "KTab"});
}

TEST_CASE("composition: losing the window focus ends a pending composition") {
  Keyboard k;
  REQUIRE(k.window.ok());
  k.poll();
  Keyboard::editing("\xc2\xa8");
  CHECK(k.poll() == Seen{"C\xc2\xa8"});
  k.window.injectForeground(false);
  k.window.injectForeground(true);
  CHECK(k.poll() == Seen{"C"});
  for (SDL_Keycode key : {SDLK_BACKSPACE, SDLK_ESCAPE, SDLK_RETURN}) Keyboard::key(key);
  CHECK(k.poll() == Seen{"KBackspace", "KEscape", "KReturn"});
  k.window.injectForeground(false);
  CHECK(k.poll().empty());
}
