#include "app/FrameMeter.h"

#include <algorithm>
#include <cstdio>

#include "app/Diagnostics.h"
#include "script/LuaApi.h"

namespace choco::app {

namespace {

constexpr std::uint64_t kShowWindowNs = 500'000'000;  // the overlay's averaging window
constexpr std::uint64_t kLogWindowNs = 1'000'000'000;
constexpr gfx::RectI kRect{4, 4, 500, 48};
constexpr const char* kPhaseNames[FrameMeter::kPhases] = {"meter", "input", "animate", "script", "audio", "prepare", "draw", "present"};
constexpr int kWarmupFrames = 30;
constexpr double kStallMs = 250;

double ms(std::uint64_t ns) { return static_cast<double>(ns) / 1e6; }

// Per-frame averages: "60 fps  16.7 ms (max 18.0)  work 2.5 (max 4.0)  draw 2.1  present 14.2 ms", then the draw calls,
// split in two at `sep`. Work is the whole frame but the present: what the engine itself spends, so 1000 / work is the
// frame rate it could reach. The present includes SDL's own command encoding and the wait for the next frame buffer,
// which under vsync, or a compositor that hands buffers back at its own pace, is most of it.
void describe(const auto& t, const char* sep, char* line1, std::size_t n1, char* line2, std::size_t n2) {
  const double f = std::max(1, t.frames);
  const double avg = t.frameMs / f;
  std::snprintf(line1, n1, "%.0f fps  %.1f ms (max %.1f)  work %.2f (max %.1f)  draw %.2f  present %.1f ms",
                avg > 0 ? 1000.0 / avg : 0.0, avg, t.maxFrameMs, t.workMs / f, t.maxWorkMs, t.drawMs / f, t.presentMs / f);
  std::snprintf(line2, n2, "%.0f draw calls (max %d): %.0f batches %.0f fills%s%.0f clips  %.0f quads  %.0f uploads",
                t.calls / f, t.maxCalls, t.batches / f, t.fills / f, sep, t.clips / f, t.quads / f, t.uploads / f);
}

}  // namespace

void FrameMeter::toggle() {
  shown_ = !shown_;
  now_ = {};
  log_ = {};
  windowStart_ = logStart_ = lastFrame_ = frameStart_ = 0;
  usualMs_ = 0;
  warmup_ = slow_ = 0;
  text_.reset();
  diag::out("[fps] overlay %s\n", shown_ ? "on" : "off");
}

int FrameMeter::luaKb() const { return lua_ ? lua_getgccount(lua_) : -1; }

void FrameMeter::mark(Phase p, std::uint64_t nowNs) {
  marks_[p] = nowNs;
  if (!shown_) return;
  luaAt_[p] = luaKb();
}

// Up to the end of the present: the wait of a backgrounded window after it is no stall.
void FrameMeter::checkStall() const {
  if (!marks_[kPresent]) return;
  const double total = ms(marks_[kPresent] - frameStart_);
  if (total < kStallMs) return;
  char line[256];
  int n = std::snprintf(line, sizeof line, "[stall] a frame took %.0f ms:", total);
  std::uint64_t prev = frameStart_;
  for (int p = 0; p < kPhases; ++p) {
    if (!marks_[p]) continue;
    n += std::snprintf(line + n, sizeof line - n, " %s %.0f", kPhaseNames[p], ms(marks_[p] - prev));
    prev = marks_[p];
  }
  diag::out("%s\n", line);
}

void FrameMeter::checkSlow(std::uint64_t nowNs) {
  const double dt = ms(nowNs - frameStart_);
  // The average frame time is the refresh interval under vsync. The time spent waiting in the present says nothing:
  // Metal sometimes returns the next drawable at once and sometimes a refresh later while the display still gets a
  // frame every refresh, so short and long waits alternate. Only our own work can make a frame miss its refresh.
  usualMs_ = usualMs_ <= 0 ? dt : usualMs_ * 0.95 + dt * 0.05;
  // Not work either: the wait in the present, and the rest after it (the backgrounded window's sleep).
  const double wait = (marks_[kDraw] && marks_[kPresent] ? ms(marks_[kPresent] - marks_[kDraw]) : 0) +
                      (marks_[kPresent] ? ms(nowNs - marks_[kPresent]) : 0);
  for (Totals* t : {&now_, &log_}) {
    t->workMs += dt - wait;
    t->maxWorkMs = std::max(t->maxWorkMs, dt - wait);
  }
  if (++warmup_ <= kWarmupFrames || dt - wait <= usualMs_) return;
  ++slow_;
  // Each phase from the end of the one before; "rest" is from the present to this frame's start (a background sleep).
  char line[512];
  int n = std::snprintf(line, sizeof line, "[slow] %.1f ms of work (frame %.1f, usual %.1f):", dt - wait, dt, usualMs_);
  std::uint64_t prev = frameStart_;
  int lua = luaAtStart_;
  const char* collectedIn = nullptr;
  int collectedKb = 0;
  for (int p = 0; p < kPhases; ++p) {
    if (!marks_[p]) continue;
    n += std::snprintf(line + n, sizeof line - n, " %s %.1f", kPhaseNames[p], ms(marks_[p] - prev));
    prev = marks_[p];
    if (lua >= 0 && luaAt_[p] >= 0 && luaAt_[p] < lua && lua - luaAt_[p] > collectedKb) {
      collectedKb = lua - luaAt_[p];
      collectedIn = kPhaseNames[p];
    }
    lua = luaAt_[p];
  }
  n += std::snprintf(line + n, sizeof line - n, " rest %.1f", ms(nowNs - prev));
  if (luaAtStart_ >= 0) {
    n += std::snprintf(line + n, sizeof line - n, " | lua %d KB", lua);
    if (collectedIn) std::snprintf(line + n, sizeof line - n, ", a collection freed %d KB in %s", collectedKb, collectedIn);
  }
  diag::out("%s\n", line);
}

void FrameMeter::frameStart(std::uint64_t nowNs) {
  if (stallLog_ && frameStart_) checkStall();
  if (shown_ && frameStart_) checkSlow(nowNs);
  frameStart_ = nowNs;
  for (auto& m : marks_) m = 0;
  luaAtStart_ = shown_ ? luaKb() : -1;
  if (lastFrame_) {
    const double dt = ms(nowNs - lastFrame_);
    for (Totals* t : {&now_, &log_}) {
      ++t->frames;
      t->frameMs += dt;
      t->maxFrameMs = std::max(t->maxFrameMs, dt);
    }
  }
  lastFrame_ = nowNs;
  if (!windowStart_) windowStart_ = logStart_ = nowNs;
  if (!shown_) return;
  if (nowNs - windowStart_ >= kShowWindowNs && now_.frames > 0) {
    rebuildText();
    now_ = {};
    windowStart_ = nowNs;
  }
  if (nowNs - logStart_ >= kLogWindowNs && log_.frames > 0) {
    char a[160], b[160];
    describe(log_, ", ", a, sizeof a, b, sizeof b);
    char c[96] = "";
    if (lua_) std::snprintf(c, sizeof c, " | lua %d KB (collects at %d)", lua_getgccount(lua_), lua_getgcthreshold(lua_));
    diag::out("[fps] %s | %s | slow %d%s\n", a, b, slow_, c);
    slow_ = 0;
    log_ = {};
    logStart_ = nowNs;
  }
}

void FrameMeter::drawEnd(std::uint64_t nowNs, platform::SdlRenderer& r) {
  const platform::SdlRenderer::Stats s = r.takeStats();
  if (!shown_) return;
  const int calls = s.batches + s.fills;
  for (Totals* t : {&now_, &log_}) {
    t->drawMs += ms(nowNs - drawStart_);
    t->calls += calls;
    t->maxCalls = std::max(t->maxCalls, calls);
    t->batches += s.batches;
    t->fills += s.fills;
    t->clips += s.clips;
    t->quads += s.quads;
    t->uploads += s.uploads;
  }
}

void FrameMeter::presentEnd(std::uint64_t nowNs) {
  if (!shown_) return;
  for (Totals* t : {&now_, &log_}) t->presentMs += ms(nowNs - presentStart_);
}

void FrameMeter::rebuildText() {
  char a[160], b[160];
  describe(now_, "\n", a, sizeof a, b, sizeof b);
  using namespace gfx::text;
  TextStyle ts;
  ts.font = fonts_.builtin();
  ts.fonts = &fonts_;
  ts.size = 11;
  ts.color = {1, 1, 0.4f, 1};
  ts.flags = kHAlignLeft + kVAlignCenter;
  text_ = TextLayout::build(std::string(a) + "\n" + b, ts, kRect.w - 8, kRect.h);
}

void FrameMeter::draw(gfx::Renderer& r) {
  if (!shown_ || !text_) return;
  r.fillRect({float(kRect.x), float(kRect.y), float(kRect.w), float(kRect.h)}, {0, 0, 0, 0.72f}, gfx::Blend::Normal);
  text_->draw(r, gfx::PointF{float(kRect.x + 4), float(kRect.y)});
}

}  // namespace choco::app
