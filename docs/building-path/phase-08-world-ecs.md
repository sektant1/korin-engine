# Phase 8 — World / ECS (2–3 weeks)

> **Folders:** `engine/world`, `engine/reflect`, `engine/render` (render list) · **Needs:** Phase 2, 7 · **Unlocks:** Phase 9–15
> **Docs:** [11 gameplay/world](../11-gameplay-world.md), [08 world data](../08-resource-assets.md)

## Goal
The scene is data: entities, components, systems — serializable, queryable, and renderable.

## Why now
The editor (Phase 9) edits this data; physics, anim, audio and gameplay all attach as components/systems. Reflection built here powers serialization *and* the property grid.

## Concepts — be able to explain
- [ ] Object model options: hierarchy, object+components, pure ECS, property-centric; trade-offs. [GEA2 §17.2]
- [ ] Sparse-set vs archetype storage; cost of add/remove vs iteration. 
- [ ] Entity handle = index + generation. [GEA2 §17.5.3]
- [ ] Deferred structural changes (command buffer) and sync points.
- [ ] Transform hierarchy: local vs world, parents-before-children propagation.
- [ ] Phased/bucketed updates; inconsistent reads + one-frame lag. [GEA2 §17.6.3]
- [ ] Events: queued vs immediate, registration of interest. [GEA2 §17.8]
- [ ] Reflection without RTTI: type descriptors, field offsets, macros/codegen.
- [ ] World chunk = spawners + overrides vs schema defaults. [GEA2 §17.3.3]

## Tasks
**M1 — core ECS**
- [ ] `Entity` handle + entity allocator with free list + generations.
- [ ] Component storage (pick: sparse set **or** archetype) using Phase 2 containers.
- [ ] `world.add<T>/remove<T>/get<T>/has<T>`, `world.query<A,B>().each(fn)`.
- [ ] Command buffer for deferred create/destroy/add/remove; flush at sync points.

**M2 — systems & hierarchy**
- [ ] System registry with phase (pre-update, update, post-physics, …) and declared reads/writes. [GEA2 §17.7.4]
- [ ] `Parent`, `LocalTransform`, `WorldTransform`; propagation system (sorted / dirty flags).
- [ ] Renderer reads `MeshRenderer + WorldTransform` → render list (replaces hard-coded scene).

**M3 — reflection & serialization**
- [ ] `TypeInfo { name, size, align, fields[] { name, offset, type } }` via macros. 
- [ ] JSON serializer (dev) driven by reflection; binary (cooked) serializer. [GEA2 §17.3]
- [ ] Entity references in files as stable IDs → remapped to handles on load.

**M4 — events**
- [ ] Queued event bus (StringId type + small payload), subscribe by type, dispatch at phase boundary. [GEA2 §17.8.9]

## Sketch
```cpp
struct Velocity { Vec3 v; };
KR_REFLECT(Velocity, KR_FIELD(v));

void moveSystem(World& w, f32 dt) {
  w.query<LocalTransform, const Velocity>().each([&](Entity, LocalTransform& t, const Velocity& vel) {
    t.position += vel.v * dt;
  });
}
```

## Learn
**Read first (books):** GEA2 ch16, ch17 (§17.2, §17.3, §17.5, §17.6, §17.8). Doc 11.

**Online**
- Sander Mertens — "Building an ECS" series (Medium, author of flecs): archetypes, queries, relationships.
- Michele Caini (skypjack) — "ECS back and forth" series (skypjack.github.io, author of EnTT): sparse sets, groups.
- Niklas Frykholm — "Building a Data-Oriented Entity System" (Bitsquid blog, 2014).
- Timothy Ford — "Overwatch Gameplay Architecture and Netcode" (GDC 2017).
- Richard Fabian — *Data-Oriented Design* (free at dataorienteddesign.com/dodbook).
- Robert Nystrom — *Game Programming Patterns*: "Component", "Event Queue", "Data Locality", "Object Pool".
- Andre Weissflog — "Handles are the better pointers" (re-read).

**Code to read**
- *EnTT* (sparse set), *flecs* (archetype), *Unity Entities* docs (concept of archetype chunks), *Bevy ECS* docs (scheduling by access).

## Definition of Done
- [ ] Scene file with 10k entities loads, renders, saves back **byte-identical** (JSON).
- [ ] A system moves objects; hierarchy (parent rotates → children follow) correct.
- [ ] Events fire between two systems, delivered next phase, in deterministic order.
- [ ] Stale entity handle detected (returns null / asserts).
- [ ] Destroy during iteration is safe (deferred).
- [ ] Iteration of 100k entities with 2 components: measured, < 1 ms in Profile build.
- [ ] Tests: add/remove/query, generation reuse, serializer round-trip.

## Verify
- Fuzz: random create/destroy/add/remove for 10k steps vs a naive reference model.
- Profile `query.each` vs naive array-of-structs loop.

## Pitfalls
- Building the "general" ECS of your dreams. Write what the sandbox needs; add features when a system demands them.
- Logic in components / virtuals in components.
- One entity per voxel block. Terrain is a chunk grid in its own module; ECS holds players, mobs, items. [doc 11 voxel terrain]
- Pointers to components stored across frames → invalidated on storage move.
- Reflection that requires RTTI or heavy templates → slow compiles.
- Immediate events recursing → order bugs. [GEA2 §17.8.10]

## Stretch
- Parallel system scheduling from read/write sets (after Phase 11).
- Prefabs (entity templates with overrides). 
- Relationships / tags; change detection.

## Notes / decisions log
- _Storage: sparse set or archetype? — why:_

---
[← phase-07-resources-asset-pipeline.md](phase-07-resources-asset-pipeline.md) · [Index](README.md) · [phase-09-editor-shell.md →](phase-09-editor-shell.md)
