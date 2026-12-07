# components/motion/

Elvind's motion system: motion tokens (durations, easing curves, springs),
named choreographies (open tab, close tab, go back, open panel), gestures and
page transitions. Every animation runs on Chromium's compositor, uses only
transform and opacity, respects the system "reduce motion" setting, and has an
automated dropped-frame budget. Work starts in phase 4.
