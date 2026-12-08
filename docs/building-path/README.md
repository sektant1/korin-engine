# Building Path — Korin Engine Roadmap (index)

Map from empty repo to a small editor-driven 3D engine. Each phase:
**Goal** → **Build** → **Read first** → **Done when** (a visible result in `sandbox`).
Rule: never start a phase until the previous "Done when" is true. Never build a system nobody uses yet. [GEA1 §1.5 layering]

Docs = `docs/00..13`. Book refs: GEA1/GEA2 = Gregory Vol I/II, RTR = Real-Time Rendering 4e.

---

## Phases
0. [Phase 0 — Decide & set up](phase-00-decide-set-up.md)
1. [Phase 1 — Platform + core basics](phase-01-platform-core-basics.md)
2. [Phase 2 — Memory, containers, strings](phase-02-memory-containers-strings.md)
3. [Phase 3 — Math](phase-03-math.md)
4. [Phase 4 — Game loop, clocks, input](phase-04-game-loop-clocks-input.md)
5. [Phase 5 — RHI: first pixels](phase-05-rhi-first-pixels.md)
6. [Phase 6 — Debug tooling](phase-06-debug-tooling.md)
7. [Phase 7 — Resources & asset pipeline](phase-07-resources-asset-pipeline.md)
8. [Phase 8 — World / ECS](phase-08-world-ecs.md)
9. [Phase 9 — Editor shell](phase-09-editor-shell.md)
10. [Phase 10 — Renderer: make it look good](phase-10-renderer-make-it-look-good.md)
11. [Phase 11 — Job system](phase-11-job-system.md)
12. [Phase 12 — Physics](phase-12-physics.md)
13. [Phase 13 — Animation](phase-13-animation.md)
14. [Phase 14 — Audio](phase-14-audio.md)
15. [Phase 15 — Gameplay & polish](phase-15-gameplay-polish.md)

---

## Dependency graph (short)
```
0 setup → 1 platform → 2 memory → 3 math → 4 loop/input → 5 RHI
5 → 6 debug tools → 7 assets → 8 ECS → 9 editor
8 → 10 renderer polish | 11 jobs | 12 physics | 13 anim | 14 audio  (any order)
all → 15 game
```

## Habits for every phase
- Read the cited sections **before** coding; take your own notes.
- Tests for core code; sanitizers in CI.
- Profile before optimizing. [RTR §18.2]
- Small commits; one feature per branch.
- Keep `sandbox` runnable at all times.
- When a doc rule turns out wrong for you, change the doc — docs follow the engine, not the other way around.

Time estimates assume part-time solo work and are rough guesses, not from the books.
