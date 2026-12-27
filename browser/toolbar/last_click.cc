// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/last_click.h"

#include "base/no_destructor.h"
#include "base/time/time.h"
#include "ui/aura/env.h"
#include "ui/aura/window.h"
#include "ui/aura/window_tracker.h"
#include "ui/events/event.h"
#include "ui/events/event_observer.h"
#include "ui/events/event_target.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/point_conversions.h"

namespace elvind {

namespace {

class ClickWatcher : public ui::EventObserver {
 public:
  ClickWatcher() {
    aura::Env* const env = aura::Env::GetInstance();
    env->AddEventObserver(this, env,
                          {ui::EventType::kMousePressed,
                           ui::EventType::kTouchPressed,
                           ui::EventType::kKeyPressed});
  }

  std::optional<gfx::Point> Get(const aura::Window* window) const {
    if (!window || root_.windows().empty() ||
        root_.windows().front() != window->GetRootWindow() ||
        base::TimeTicks::Now() - time_ > base::Minutes(2)) {
      return std::nullopt;
    }
    return point_;
  }

  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override {
    if (event.IsKeyEvent()) {
      const ui::KeyboardCode key = event.AsKeyEvent()->key_code();
      if (key == ui::VKEY_RETURN || key == ui::VKEY_SPACE) {
        root_.RemoveAll();
      }
      return;
    }
    if (!event.IsLocatedEvent() || !event.target()) {
      return;
    }
    aura::Window* const root =
        static_cast<aura::Window*>(event.target())->GetRootWindow();
    root_.RemoveAll();
    if (root) {
      root_.Add(root);
    }
    // Observers get the root location already in screen coordinates.
    point_ = gfx::ToRoundedPoint(event.AsLocatedEvent()->root_location_f());
    time_ = base::TimeTicks::Now();
  }

 private:
  aura::WindowTracker root_;
  gfx::Point point_;
  base::TimeTicks time_;
};

ClickWatcher& Watcher() {
  static base::NoDestructor<ClickWatcher> watcher;
  return *watcher;
}

}  // namespace

void WatchClicks() {
  Watcher();
}

std::optional<gfx::Point> GetLastClick(gfx::NativeWindow window) {
  return Watcher().Get(window);
}

}  // namespace elvind
