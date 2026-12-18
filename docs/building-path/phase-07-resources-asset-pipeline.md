# Phase 7 — Resources & asset pipeline (2–3 weeks)

> **Folders:** `tools/cooker`, `engine/fs`, `engine/resource` · **Needs:** Phase 5, 6 · **Unlocks:** Phase 8 (scenes reference assets), 9 (asset browser), 10, 13, 14
> **Docs:** [08 resources/assets](../08-resource-assets.md), [09 renderer](../09-renderer.md)

## Goal
Runtime loads only cooked binaries. Source assets (glTF, PNG, shaders) go through an offline cooker.

## Why now
Phase 8+ needs real content (Sponza, characters). Parsing glTF/PNG at runtime is slow, bloats the runtime with 3rd-party code, and blocks streaming. Load-in-place binaries are fast and simple.

## Concepts — be able to explain
- [ ] Offline vs runtime halves; export → compile → link/package. [GEA1 §1.6.2, §7.2.1]
- [ ] Load-in-place: aligned blobs + offset → pointer fix-up. [GEA1 §7.2.2.3, §7.2.2.9]
- [ ] GUIDs vs paths; resource registry; refcount vs chunk-scoped lifetime. [GEA1 §7.2.2.4–7.2.2.6]
- [ ] Two-phase load: I/O + parse on worker, GPU upload on render thread. [GEA1 §7.2.2.10]
- [ ] Async I/O: request queue, priorities, completion. [GEA1 §7.1.3]
- [ ] Vertex cache optimization, index compression, attribute quantization. [RTR §16.4–16.6]
- [ ] Block compression BC1–BC7: which for albedo/normal/HDR. [RTR §6.2.6]
- [ ] Mip generation in linear space; sRGB-aware downsample.
- [ ] Incremental builds: dependency hash (source + settings + cooker version). [GEA1 §7.2.1.4]

## Tasks
**M1 — formats**
- [ ] Common header: magic, version, endianness, payload size, alignment. `KR_STATIC_ASSERT` layout.
- [ ] Mesh: vertex streams, index buffer, submeshes, AABB, material refs.
- [ ] Texture: format, dims, mip count, array/cube, per-mip offsets.
- [ ] Shader: bytecode per stage + reflection (bindings, push constants).
- [ ] Material: shader ref + params + texture GUIDs.

**M2 — cooker** (`tools/cooker`)
- [ ] CLI: `cooker <src_dir> <out_dir> [--force]`; deterministic output.
- [ ] glTF (cgltf) → mesh + material; tangents (MikkTSpace), vertex cache order, AABB. [RTR §16.3–16.6]
- [ ] PNG/JPG (stb_image) → mips → BCn (start: uncompressed RGBA8, then BC1/BC5/BC7).
- [ ] Shaders → SPIR-V / DXIL; cache by hash.
- [ ] Asset DB: JSON sidecar `.meta` per source (GUID, import settings). [GEA1 §7.2.1.2]
- [ ] Dependency tracking: skip unchanged assets.
- [ ] Block registry (target game): block defs JSON → cooked table; block face PNGs → one 2D texture array. [doc 08 voxel world data]

**M3 — runtime**
- [ ] VFS: mount points (`data:/`), loose files in Dev; pack file later. [GEA1 §7.1.1.3]
- [ ] Async I/O thread with request queue + priorities. [GEA1 §7.1.3]
- [ ] Resource manager: registry (`HashMap<Guid, Entry>`), states, refcount, `Handle<T>`. [GEA1 §7.2.2]
- [ ] Per-type loaders with `load()` / `init()` (GPU upload) split.
- [ ] Fallback assets (pink checker texture, unit cube) on failure. [doc 01 errors]

**M4 — hot reload (Dev)**
- [ ] File watcher (inotify / ReadDirectoryChangesW) → recook → reload by GUID → handles stay valid.
- [ ] Shader hot reload → PSO rebuild.

## Learn
**Read first (books):** GEA1 ch7, §1.6; RTR ch16, §6.2. Doc 08.

**Online**
- Khronos *glTF 2.0 Specification* + *glTF-Tutorials* (GitHub KhronosGroup) — data model, accessors, PBR material.
- Khronos *glTF-Sample-Assets* — test models (Sponza, DamagedHelmet, etc.).
- Tom Forsyth — "Linear-Speed Vertex Cache Optimisation" (2006).
- Arseny Kapoulkine — *meshoptimizer* README + blog (zeux.io) — what each optimization pass does.
- Nathan Reed — "Understanding BCn Texture Compression Formats" (reedbeta.com).
- Rich Geldreich — *bc7enc_rdo* README (encoder trade-offs).
- *mikktspace.com* — tangent space standard.
- Niklas Frykholm (Bitsquid/Our Machinery blog) — data-oriented resource/package posts.

**Code to read**
- *cgltf.h* (parser you'll use), *meshoptimizer* (reference algorithms), *bc7enc* / *stb_dxt.h* (simple BC1/3 encoder), *Wicked Engine* resource manager.

## Definition of Done
- [ ] Sandbox loads a glTF scene (Sponza) only from cooked files; runtime binary contains no cgltf/stb code.
- [ ] Editing a texture/shader on disk updates live in Dev (< 2 s).
- [ ] Second cooker run with no changes does ~0 work.
- [ ] Missing/corrupt asset → logged error + fallback asset, no crash.
- [ ] Load is async: main thread never blocks on disk (profiler shows it).
- [ ] Format version mismatch detected and rejected cleanly.
- [ ] Tests: round-trip each format (write → load → compare).

## Verify
- Cook Sponza, time cold load vs warm load; check memory per tag after load.
- Delete a cooked file while running → fallback appears, recook → real asset returns.

## Pitfalls
- Raw pointers in file formats → use offsets + fix-up.
- Gamma: generating mips in sRGB space → dark mips.
- Normal maps compressed as sRGB or BC1 → wrong; use BC5 + linear.
- Cooker non-deterministic (timestamps, hash map order) → spurious rebuilds.
- Handles invalidated by hot reload → reload in place by GUID.

## Stretch
- Pack file (one big archive, TOC, compression with LZ4/zstd) for Shipping. [GEA1 §7.1.1.3]
- Mesh LODs + meshlets; texture streaming by mip.
- Own BC7 encoder (good craft project). [doc 08]

## Notes / decisions log
- _GUID source: path hash or random UUID? —_

---
[← phase-06-debug-tooling.md](phase-06-debug-tooling.md) · [Index](README.md) · [phase-08-world-ecs.md →](phase-08-world-ecs.md)
