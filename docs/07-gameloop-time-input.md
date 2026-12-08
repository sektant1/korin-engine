# 07 — Startup, Game Loop, Time, Input (`engine/app`, `engine/input`)

## Subsystem start-up/shut-down [GEA1 §6.1]
- C++ static init order across TUs is undefined → don't rely on constructors. [GEA1 §6.1.1]
- Each manager: empty ctor/dtor, explicit `startUp()` / `shutDown()`. `main()` (or `Engine`) calls them in order, shuts down in reverse. Simple and it works. [GEA1 §6.1.2]
- Order: memory → log → platform/file → config → jobs → resources → rhi → render → physics/anim/audio → world → game.

## Game loop [GEA1 §8.1–8.3]
```
while running:
  platform.pumpEvents()
  input.update()
  time.update()
  game.update(dt)            // gameplay, AI, scripts
  physics.step(fixed dt)     // fixed timestep accumulator
  anim.update(dt)
  world.lateUpdate()
  audio.update()
  render.submit(world, camera)
  debug/imgui
  rhi.present()
  frameAllocator.reset()
```
- Windows message pump handled inside `pumpEvents`, never blocks the loop. [GEA1 §8.3.1]
- Phased update order is explicit; objects may need hooks at several phases (pre-anim, post-anim, post-physics). [GEA2 §17.6.3.1]
- Bucketed updates for inter-object dependencies (e.g. vehicle before rider). [GEA2 §17.6.3.2]
- Beware one-frame-off lag when an object reads another's state mid-update. [GEA2 §17.6.3.3]

## Time [GEA1 §8.4–8.5]
- Real time vs game time: game clock can pause, slow-mo, single-step. [GEA1 §8.4.1–8.4.2]
- Clocks are objects with `timeScale`, `paused`; many clocks (game, UI, anim local timelines). [GEA1 §8.4.3]
- Measure dt from hi-res timer; store as `u64` ticks; convert to `f32` seconds only for deltas. Float absolute clocks lose precision over time. [GEA1 §8.5.3–8.5.4]
- Clamp dt when it spikes: if measured frame time > a limit (book example: 1 s), assume you just left a breakpoint and use the target dt (1/30 or 1/60) for that frame. [GEA1 §8.5.5]
- Options for dt: last-frame dt, running average, or governed fixed rate. [GEA1 §8.5.2.2–8.5.2.4]
- Physics: fixed timestep + accumulator; render interpolates between last two states. (Common practice, not spelled out in the books. Integrator stability: [GEA2 §14.4.4]; where physics sits in the loop: [GEA2 §14.5.2].)
- V-sync vs tearing trade-off. [GEA1 §8.5.2.5]

## Input / HID [GEA1 ch9]
Layers:
1. **Raw** (platform): key/mouse/gamepad events or polled state. [GEA1 §9.2]
2. **Device state**: per-device current + previous button bitmask → `pressed/released/held` via XOR/AND. [GEA1 §9.5.4]
3. **Filtering**: analog dead zone, low-pass filter on noisy axes. [GEA1 §9.5.2–9.5.3]
4. **Actions**: map physical inputs → logical actions (`Jump`, `MoveX`). Remappable from config. [GEA1 §9.5.7]
5. **Contexts**: action map stack (game, menu, editor, vehicle); context-sensitive and disable-able. [GEA1 §9.5.8–9.5.9]
- Chords, sequences, tap/hold detection live in layer 4. [GEA1 §9.5.4]
- Multiple players → device-to-player assignment. [GEA1 §9.5.5]
- Cross-platform: game code never sees platform keycodes. [GEA1 §9.5.6]
- Gamepad backends: XInput / GameInput (Win), evdev/joystick (Linux). Rumble output via same device abstraction. [GEA1 §9.4.1]
- Editor: ImGui gets input first; if `WantCaptureMouse/Keyboard`, game input ignores it.
