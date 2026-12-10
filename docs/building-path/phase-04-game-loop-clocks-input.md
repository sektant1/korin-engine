# Phase 4 — Game loop, clocks, input (1 week)

> **Folders:** `engine/app`, `engine/input`, `core/config` · **Needs:** Phase 1, 2, 3 · **Unlocks:** Phase 5 (camera control), Phase 6 (debug camera/pause)
> **Docs:** [07 loop/time/input](../07-gameloop-time-input.md), [05 config](../05-debug-log-profile.md)

## Goal
A real frame loop with clocks and layered input driving something interactive.

## Why now
Every system plugs into the loop. Clocks with pause/scale/step make debugging possible. Input actions (not raw keys) let gameplay and editor share bindings.

## Concepts — be able to explain
- [ ] Loop phases and why order matters (input → game → physics → anim → render). [GEA1 §8.2, GEA2 §17.6.3]
- [ ] Variable vs fixed vs semi-fixed timestep; accumulator; render interpolation. [GEA1 §8.5.2, doc 07]
- [ ] Real time vs game time; clock objects with scale/pause/step. [GEA1 §8.4]
- [ ] dt clamping after breakpoints. [GEA1 §8.5.5]
- [ ] V-sync, tearing, frame pacing. [GEA1 §8.5.2.5]
- [ ] Input layers: raw → device state → filtering → actions → contexts. [GEA1 §9.5]
- [ ] Pressed/released via current XOR previous bitmask. [GEA1 §9.5.4]
- [ ] Dead zones (axial vs radial). [GEA1 §9.5.2]

## Tasks
**M1 — loop & clocks**
- [ ] `Engine::run()` with explicit phases (see doc 07 pseudocode); `frameAllocator.reset()` at end.
- [ ] `Clock` (ticks, `timeScale`, `paused`, `singleStep()`), real clock + game clock. [GEA1 §8.4.3]
- [ ] dt clamp (>250 ms → target dt). [GEA1 §8.5.5]
- [ ] Fixed-step accumulator `fixedUpdate(1/60)` + `alpha` for interpolation.
- [ ] Optional frame limiter / sleep when v-sync off.

**M2 — input devices**
- [ ] Keyboard + mouse state from Phase 1 event queue (current/prev bitsets, mouse delta, wheel).
- [ ] Gamepad backend: XInput/GameInput (Win) or evdev (Linux). [GEA1 §9.4]
- [ ] Engine key codes (`Key::W`), never platform codes above the platform layer. [GEA1 §9.5.6]
- [ ] Dead zone + optional low-pass filter for sticks. [GEA1 §9.5.2–9.5.3]

**M3 — actions & contexts**
- [ ] Action map: `Jump` (button), `Move` (2D axis), `Look` (delta) bound to multiple inputs.
- [ ] Context stack (game / menu / editor), top consumes first. [GEA1 §9.5.8]
- [ ] Bindings loaded from JSON config; hot-reload in Dev. [GEA1 §6.5]
- [ ] Tap / hold / chord detection. [GEA1 §9.5.4]

**M4 — config**
- [ ] Config file loader (JSON lib from allowlist) + command-line overrides. [GEA1 §6.5.1–6.5.2]

## Sketch
```cpp
while (running) {
  platform::pumpEvents(win);
  input.update();                 // prev = cur; read events
  realClock.tick(); gameClock.advance(realClock.dt());
  acc += gameClock.dt();
  while (acc >= kFixedDt) { game.fixedUpdate(kFixedDt); acc -= kFixedDt; }
  game.update(gameClock.dt(), acc / kFixedDt);
  render(); frameAlloc.reset();
}
```

## Learn
**Read first (books):** GEA1 ch8, ch9, §6.5. Doc 07.

**Online**
- Glenn Fiedler — "Fix Your Timestep!" (gafferongames.com). Must read.
- Robert Nystrom — *Game Programming Patterns* (gameprogrammingpatterns.com): "Game Loop", "Update Method", "Command", "Double Buffer".
- *Handmade Hero* — input + gamepad + frame timing episodes (days ~6–20).
- Microsoft Learn — XInput / GameInput docs. Linux kernel docs — "Input subsystem / evdev".
- *SDL_GameControllerDB* (GitHub) — community gamepad mappings (data you can parse).
- Alen Ladavac — "The Elusive Frame Timing" (GDC 2019) — frame pacing.

**Code to read**
- *SDL3* `src/joystick/`, *GLFW* input code; Unreal *Enhanced Input* docs (concept of actions + contexts).

## Definition of Done
- [ ] Keys/gamepad drive a value shown in window title (e.g. a 2D position).
- [ ] Pause, 0.25× slow-mo, single-step work on game clock while real clock keeps running.
- [ ] Hitting a breakpoint 10 s then continuing doesn't explode dt.
- [ ] Bindings come from a config file; changing file + reload remaps without restart (Dev).
- [ ] Context switch (e.g. `Esc` pushes "menu") blocks game actions.
- [ ] Unit tests: clock scaling/pause, pressed/released edge logic, dead zone math.

## Verify
- Log fixed-step count per second → exactly 60 at any render rate (test with v-sync on and off).
- Unplug/replug gamepad while running → no crash, reconnect works.

## Pitfalls
- Reading input mid-frame from several places → inconsistent state. Snapshot once per frame.
- Float game time accumulating forever → precision drift. Keep ticks.
- Spiral of death: fixed step can't keep up → cap steps per frame.
- Mouse look using absolute position instead of raw delta.

## Stretch
- Raw mouse input (WM_INPUT / relative pointer on Wayland).
- Input recording + playback for deterministic repro.
- Rumble output through the same device abstraction.

## Notes / decisions log
- _Fixed dt: 1/60? —_

---
[← phase-03-math.md](phase-03-math.md) · [Index](README.md) · [phase-05-rhi-first-pixels.md →](phase-05-rhi-first-pixels.md)
