# Phase 8 — World / ECS (2–3 weeks)

**Goal:** scene is data: entities, components, systems.

**Build:** entity handles (index + generation) [GEA2 §17.5.3]; component storage (sparse set or archetype); queries; deferred structural changes; Transform hierarchy system; component reflection (fields/offsets/types); world serialization to JSON (dev) and binary (cooked) [GEA2 §17.3]; queued event system [GEA2 §17.8.9].
- Renderer reads `MeshRenderer + WorldTransform` components → render list.

**Read:** GEA2 ch16, ch17 (§17.2, §17.5, §17.6, §17.8). Doc 11.

**Done when:** scene file with 10k entities loads, renders, saves back identical; a system moves objects; events fire between systems.

---
[← phase-07-resources-asset-pipeline.md](phase-07-resources-asset-pipeline.md) · [Index](README.md) · [phase-09-editor-shell.md →](phase-09-editor-shell.md)
