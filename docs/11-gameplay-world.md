# 11 — Gameplay Foundation: World, Objects/ECS, Events, Scripting (`engine/world`)

Refs: GEA2 ch16–17.

## Pieces of the gameplay foundation [GEA2 §17.1]
Runtime object model, level management/streaming, real-time object update, messaging/events, scripting, object references/queries, game flow.

## Static vs dynamic world [GEA2 §16.1]
Static geometry (batched, baked, never "objects") vs dynamic game objects. World split into chunks. [GEA2 §16.1.1–16.1.2]

### Voxel terrain (target game, doc 00)
- Terrain is the "static world" here, even though the player edits it: a grid of chunks (`HashMap<ChunkCoord, Chunk*>` in a `VoxelWorld` module) holding block ids + light. **Never one entity per block.**
- Players, mobs, dropped items, falling blocks are ECS entities. Blocks with state (chests, furnaces) = block id in the grid + entity keyed by block position.
- Streaming: generate/load chunks in a radius around the player, unload outside radius + hysteresis; priority by distance; generation → light → mesh run as jobs (doc 06).
- Chunk shape is an open decision (doc 00): cubic sections stream vertically and keep meshes small; columns are simpler with a fixed world height.
- Gameplay reads/writes blocks through `VoxelWorld` (`getBlock`, `setBlock` → dirty mesh + light update + save flag), never by touching chunk arrays.

## Object model options [GEA2 §17.2]
| Model | Idea | Ref |
|---|---|---|
| Monolithic class hierarchy | `GameObject → Actor → Pawn → ...` | GEA2 §17.2.1.2 — avoid: deep/wide hierarchy problems, "bubble-up" effect GEA2 §17.2.1.3 |
| Object + components | `Entity` owns component pointers | GEA2 §17.2.1.4–17.2.1.5 |
| Pure components (ECS) | entity = ID; components in per-type arrays; systems iterate | GEA2 §17.2.1.6 |
| Property-centric | object = set of properties in tables | GEA2 §17.2.2 |
Tool-side model (what designer sees) can differ from runtime model. [GEA2 §16.2.2]

Suggestion: **ECS** with archetype or sparse-set storage. Fits your custom containers + job system, cache-friendly.

## ECS rules
1. `Entity` = 32-bit index + generation (handle). Never a pointer. [GEA2 §17.5.3]
2. Components = POD structs, no virtuals, no logic.
3. Systems = functions over component queries; declare reads/writes → scheduler runs non-conflicting systems as parallel jobs. [GEA2 §17.7.4]
4. Structural changes (add/remove component, destroy) are **deferred** to a command buffer, applied at sync points.
5. Hierarchy/transform: `Parent`, `LocalTransform`, `WorldTransform` components; propagate in one system, parents before children.
6. Reflection: per component type a descriptor (name, fields, offsets, types) for serialization + editor property grid. Write it by hand or with macros; no RTTI.

## References between objects [GEA2 §17.5]
Raw pointers dangle; smart pointers have cost + cycles; **handles with generation check** are the default. [GEA2 §17.5.1–17.5.3]
Queries: by id, by type, spatial (via physics broadphase or grid). [GEA2 §17.5.4]

## Updating [GEA2 §17.6]
- Don't do one virtual `Update()` per object; batch by type/system. [GEA2 §17.6.1–17.6.2]
- Phased + bucketed updates to respect dependencies (anim → physics → post-physics). [GEA2 §17.6.3.1–17.6.3.2]
- Avoid inconsistent reads: state caching / prev-frame snapshot or timestamps. [GEA2 §17.6.3.3–17.6.3.5]

## Events / messages [GEA2 §17.8]
- Event = object (type StringId + args), not a hardcoded virtual `OnExplosion()`. [GEA2 §17.8.1–17.8.2]
- Args: small fixed key-value array or typed payload. [GEA2 §17.8.4.1]
- Registration of interest so you don't broadcast to everyone. [GEA2 §17.8.8]
- Queue by default (deterministic timing, can delay); immediate send only when needed — immediate can recurse deeply and cause order bugs. [GEA2 §17.8.9–17.8.10]

## Spawning & serialization [GEA2 §17.3, §17.4.4]
- World file = list of spawners (type + property overrides vs schema defaults). [GEA2 §17.3.3]
- Spawning uses pools per component type; avoid heap churn. [GEA2 §17.4.4]
- Save game = serialize dynamic state only. [GEA2 §17.4.5]

## Scripting (optional, later) [GEA2 §17.9]
- Data-definition (JSON) vs runtime scripting languages. [GEA2 §17.9.1]
- Options: Lua (3rd-party), write your own small language/VM (good craft project), or C++ hot-reloaded DLL. [GEA2 §17.9.3–17.9.4]
- Needs: native function binding, entity handles, event send/receive, state machines. [GEA2 §17.9.5]

## Game flow [GEA2 §17.10]
Top-level state machine: boot → menu → load → play → pause → unload.

