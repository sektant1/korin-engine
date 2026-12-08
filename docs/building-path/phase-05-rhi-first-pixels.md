# Phase 5 — RHI: first pixels (2–4 weeks)

**Goal:** GPU draws through your own RHI, not raw API calls in game code.

**Build (milestones):** device + swapchain → clear color → triangle → vertex/index buffers + depth (reversed-Z) → uniform/constant buffer + camera → texture + sampler (load via stb_image *temporarily*, move to cooker in Phase 7) → PSO cache → frames-in-flight + fences. [GEA2 §11.4.7–11.4.9]
- GPU debug: validation layers / debug layer always on in Debug; RenderDoc capture works. [RTR §18.1, GEA2 §12.9.4]

**Read:** RTR ch2–3, GEA2 §11.3–11.4, RTR §4.7. Doc 09.

**Done when:** spinning textured cube with free-fly camera at stable frame time, zero validation errors.

**Pitfall:** don't design the "perfect" RHI first. Write the triangle raw, then extract the abstraction from working code.

---
[← phase-04-game-loop-clocks-input.md](phase-04-game-loop-clocks-input.md) · [Index](README.md) · [phase-06-debug-tooling.md →](phase-06-debug-tooling.md)
