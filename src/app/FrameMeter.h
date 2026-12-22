#pragma once

#include <cstdint>
#include <optional>

#include "gfx/text/Font.h"
#include "gfx/text/TextLayout.h"
#include "platform/SdlRenderer.h"

struct lua_State;

namespace choco::app {

// The frame-rate overlay (Ctrl/Cmd+Shift+F, or --fps): frames per second, frame time, the CPU time of the draw and of
// the present, and what each frame sent to SDL. Averages over half a second; while shown, the same numbers go to the
// log once a second as an "[fps]" line, so a player can paste them. Drawn top-left in the engine's built-in font.
// Also while shown: a frame whose own work (everything but the wait in the present) takes longer than the usual frame
// time, so it cannot have made its refresh, logs a "[slow]" line with the time each phase of it took and the Lua heap at
// each phase boundary. Lua 5.0 frees memory only in a garbage collection, which stops everything until it is done, so a
// fall in the heap names the phase a collection ran in.
// Shown or not, once setStallLog(true): a frame of kStallMs or more logs a "[stall]" line with the time of each phase.
class FrameMeter {
 public:
  // The parts of a frame, in order. App marks the end of each with mark(); kMeter is the meter's own work at the start.
  enum Phase { kMeter, kInput, kAnimate, kScript, kAudio, kPrepare, kDraw, kPresent, kPhases };

  bool shown() const { return shown_; }
  void toggle();
  void setLua(lua_State* L) { lua_ = L; }  // the game's Lua state, for the heap figures (null: none shown)
  void setStallLog(bool on) { stallLog_ = on; }
  void mark(Phase p, std::uint64_t nowNs);

  // Around the draw (beginFrame .. endFrame) and the present; frameStart once per step.
  void frameStart(std::uint64_t nowNs);
  void drawBegin(std::uint64_t nowNs) { drawStart_ = nowNs; }
  // Ends the draw timing and takes the renderer's counts for the frame (called every frame, shown or not, so the
  // counts never pile up). Draw the overlay after this, so its own text is not counted.
  void drawEnd(std::uint64_t nowNs, platform::SdlRenderer& r);
  void presentBegin(std::uint64_t nowNs) { presentStart_ = nowNs; }
  void presentEnd(std::uint64_t nowNs);

  void draw(gfx::Renderer& r);

 private:
  struct Totals {
    int frames = 0;
    double frameMs = 0, maxFrameMs = 0, drawMs = 0, presentMs = 0, workMs = 0, maxWorkMs = 0;
    long long calls = 0, batches = 0, fills = 0, clips = 0, quads = 0, uploads = 0;
    int maxCalls = 0;
  };
  void rebuildText();
  void checkSlow(std::uint64_t nowNs);  // the frame that just ended, against the usual frame time
  void checkStall() const;
  int luaKb() const;

  bool shown_ = false;
  bool stallLog_ = false;
  std::uint64_t lastFrame_ = 0, drawStart_ = 0, presentStart_ = 0, windowStart_ = 0, logStart_ = 0;
  Totals now_, log_;
  gfx::text::FontCache fonts_;  // no AssetFS: the built-in font only
  std::optional<gfx::text::TextLayout> text_;
  lua_State* lua_ = nullptr;
  std::uint64_t frameStart_ = 0;
  std::uint64_t marks_[kPhases] = {};  // when each phase of the current frame ended; 0 = not reached
  int luaAtStart_ = -1;
  int luaAt_[kPhases] = {};
  double usualMs_ = 0;  // a running average of the frame time, slow frames left out
  int warmup_ = 0;      // frames seen since the overlay came on; the first ones (loading) are not judged
  int slow_ = 0;        // slow frames since the last [fps] line
};

}  // namespace choco::app
