# 08 — File System, Resources, Asset Pipeline (`engine/fs`, `engine/resource`, `tools/cooker`)

Refs: GEA1 ch7, GEA1 §1.6, GEA2 §16.4.2, GEA2 §17.3–17.4, RTR ch16.

## Two halves [GEA1 §7.2]
- **Offline** (tools): source assets (FBX/glTF/PNG/WAV) → *cooked* runtime-ready binaries. [GEA1 §7.2.1]
- **Runtime**: load cooked binaries fast, manage lifetime + memory. [GEA1 §7.2.2]
Runtime never parses FBX/PNG/JSON for shipped content. assimp/stb live in the cooker only.

## File system layer [GEA1 §7.1]
- Engine paths: forward slashes, relative to mount points (`data:/meshes/rock.mesh`). [GEA1 §7.1.1]
- Search paths / mounts: loose files in dev, pack file in shipping. [GEA1 §7.1.1.3]
- Wrap file I/O (yes): control buffering, logging, async, packs. [GEA1 §7.1.2.1]
- Async I/O: request queue + I/O thread, priorities, callback/completion flag. Game never blocks on disk. [GEA1 §7.1.3]

## Asset conditioning pipeline (cooker) [GEA1 §1.6.2, §7.2.1.4]
Steps per asset: **export → compile/convert → link/package**.
- Meshes: import (assimp/cgltf) → triangulate, weld, compute tangents, optimize vertex cache, quantize, build LOD, AABB. [RTR §16.3–16.6, §19.9]
- Textures: decode → mips → compress (BC1–7 / ASTC — writing a BC encoder yourself is a good project) → write. [RTR §6.2, §23.8]
- Shaders: compile to target bytecode (SPIR-V/DXIL) offline; cache by hash.
- Dependency tracking: rebuild asset if source or cooker version changed. [GEA1 §7.2.1.4]
- Resource database: metadata per asset (JSON sidecar is fine) — GUID, import settings. [GEA1 §7.2.1.2]
- Assets under version control (book: Perforce-style VCS or custom asset tools; with Git use LFS). [GEA1 §7.2.1.1]

## Runtime resource manager [GEA1 §7.2.2]
Responsibilities [GEA1 §7.2.2.1]: one copy per resource in memory, lifetime, loading composite resources, memory budgets, post-load init, async streaming.
- **GUID**: 64-bit hash of path (StringId) or random UUID from metadata. [GEA1 §7.2.2.4]
- **Registry**: `HashMap<ResourceId, ResourceEntry>`; entry = state (unloaded/loading/loaded/failed), refcount, data ptr. [GEA1 §7.2.2.5]
- **Handles** to resources (`Handle<Texture>`), not raw pointers; supports hot reload & defrag (handles for relocation: [GEA1 §6.2.2.2]; GUID cross-refs: [GEA1 §7.2.2.9]).
- **Lifetime**: ref-counted or level/chunk-scoped (load with chunk, free with chunk). [GEA1 §7.2.2.6]
- **Memory**: per-resource-type allocators; level data in stack allocator → free in one shot. [GEA1 §7.2.2.7]
- **Cross-refs**: store GUIDs/offsets on disk, fix up to pointers after load (pointer fix-up table). [GEA1 §7.2.2.9]
- **Post-load init**: e.g. upload to GPU; two-phase `load()` then `init()` on main/render thread. [GEA1 §7.2.2.10]
- **Formats**: own binary, header with magic + version + endianness, blobs aligned, load-in-place where possible. [GEA1 §7.2.2.3]
- **Hot reload** (dev): file watcher → recook → reload by GUID → handles stay valid.

## World data [GEA2 §17.3–17.4]
- World chunk = file with serialized object descriptions (spawners) + refs to resources. [GEA2 §17.3.2–17.3.3]
- Type schemas + default values make data small and editor-friendly. [GEA2 §17.3.3.1–17.3.3.2]
- Loading styles: simple level load → air locks → full streaming. [GEA2 §17.4.1–17.4.3]
- Save games: checkpoint or save-anywhere; serialize only dynamic state. [GEA2 §17.4.5]

## Voxel world data (target game, doc 00)
- Terrain is **generated** from the seed, not authored → nothing to cook. Regenerate on load; disk holds only chunks the player changed.
- Chunk storage: per-chunk block palette + bit-packed indices (or RLE runs). Mostly-air / mostly-stone chunks shrink to almost nothing.
- Group chunks into **region files** (e.g. 32×32 chunks, header with offsets) → no millions of tiny files; compress each chunk (LZ4/zstd later).
- Save = seed + world-gen version + modified chunks + player/entity state. Version the generator: a changed noise function must not shift old worlds.
- Block registry (id, name, face textures, solid/transparent/emissive flags) is data: JSON source → cooked table. Block face textures → one cooked 2D texture array.
