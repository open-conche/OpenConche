#pragma once

#include <functional>
#include <memory>

struct SDL_Window;

namespace choco::platform {

// Watches the mouse button events macOS delivers to one window, just before SDL handles each. Main thread only.
class MacClicks {
 public:
  // x and y are window coordinates from the top left. `seen` may push SDL events: they come before SDL's own for it.
  using Seen = std::function<void(bool down, float x, float y)>;
  MacClicks(SDL_Window* window, Seen seen);
  ~MacClicks();
  MacClicks(const MacClicks&) = delete;
  MacClicks& operator=(const MacClicks&) = delete;
  // Where the event SDL is handling now was, once. False when it is not a press (`down`) or release on the window.
  bool take(bool down, float& x, float& y);
  // Whether the mouse itself has a button down. False during a click that an automation tool posted.
  static bool physicalButtonDown();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace choco::platform
