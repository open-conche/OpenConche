#include "platform/MacClick.h"

#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>

#include <utility>

namespace choco::platform {

struct MacClicks::Impl {
  Seen seen;
  id monitor = nil;
  bool fresh = false, down = false;
  float x = 0, y = 0;
};

MacClicks::MacClicks(SDL_Window* window, Seen seen) : impl_(std::make_unique<Impl>()) {
  impl_->seen = std::move(seen);
  const NSEventMask downs = NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown | NSEventMaskOtherMouseDown;
  const NSEventMask ups = NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp | NSEventMaskOtherMouseUp;
  Impl* impl = impl_.get();
  impl_->monitor = [NSEvent
      addLocalMonitorForEventsMatchingMask:downs | ups
                                   handler:^NSEvent*(NSEvent* event) {
                                     NSWindow* native = (__bridge NSWindow*)SDL_GetPointerProperty(
                                         SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
                                     int width = 0, height = 0;
                                     impl->fresh = native && event.window == native && SDL_GetWindowSize(window, &width, &height);
                                     if (impl->fresh) {
                                       impl->down = (NSEventMaskFromType(event.type) & downs) != 0;
                                       impl->x = static_cast<float>(event.locationInWindow.x);
                                       impl->y = static_cast<float>(height - event.locationInWindow.y);
                                       impl->seen(impl->down, impl->x, impl->y);
                                     }
                                     return event;
                                   }];
}

MacClicks::~MacClicks() {
  if (impl_->monitor) [NSEvent removeMonitor:impl_->monitor];
}

bool MacClicks::physicalButtonDown() { return [NSEvent pressedMouseButtons] != 0; }

bool MacClicks::take(bool down, float& x, float& y) {
  if (!impl_->fresh || impl_->down != down) return false;
  impl_->fresh = false;
  x = impl_->x;
  y = impl_->y;
  return true;
}

}  // namespace choco::platform
