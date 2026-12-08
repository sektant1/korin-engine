# Phase 7 — Resources & asset pipeline (2–3 weeks)

**Goal:** runtime loads only cooked binaries; source assets go through a cooker.

**Build:**
- `tools/cooker`: glTF/FBX via assimp or cgltf → own mesh format (tangents, vertex cache order, AABB); PNG → mips → BCn (own encoder or simple first) → own texture format; shaders → SPIR-V/DXIL offline. [GEA1 §7.2.1.4, RTR §16.3–16.6, §6.2]
- Formats: header (magic, version), aligned blobs, load-in-place. [GEA1 §7.2.2.3]
- Resource manager: GUIDs, registry, handles, refcount, post-load GPU upload. [GEA1 §7.2.2]
- Async file I/O thread. [GEA1 §7.1.3]
- Hot reload of textures/shaders in Dev.

**Read:** GEA1 ch7, §1.6, RTR ch16. Doc 08.

**Done when:** sandbox loads a glTF scene (e.g. Sponza) from cooked files; editing a texture on disk updates it live.

---
[← phase-06-debug-tooling.md](phase-06-debug-tooling.md) · [Index](README.md) · [phase-08-world-ecs.md →](phase-08-world-ecs.md)
