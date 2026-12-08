# Phase 10 — Renderer: make it look good (ongoing, 1–3 months)

**Goal:** the "artcraft" phase. Each step: reference image, then implement, then compare.

**Build (order):**
1. Linear color + sRGB textures + HDR target + tonemap. [RTR §5.6, GEA2 §12.7.1]
2. Frustum culling + sort keys + instancing. [RTR §19.4, §18.4.5]
3. PBR: GGX + Smith + Schlick, metal/roughness (α = r²). [RTR ch9, GEA2 §12.4]
4. Directional shadow map → PCF → cascades. [RTR §7.4–7.5]
5. IBL: prefiltered cubemap + BRDF LUT + SH irradiance. [RTR §10.3–10.6]
6. Normal mapping (MikkTSpace in cooker). [RTR §6.7]
7. Many lights: clustered forward. [RTR §20.3–20.4]
8. SSAO, bloom, TAA, color grading. [RTR §11.3, §12.2–12.3]
9. Particles, decals, sky/fog. [RTR §13.8, §20.2, ch14]
10. Render graph refactor once pass count hurts.

**Read:** RTR ch5–12, ch18–20; GEA2 ch11–12. Doc 09, 10.

**Done when (per step):** side-by-side with reference (e.g. glTF sample viewer for PBR) looks right; GPU time per pass known.

---
[← phase-09-editor-shell.md](phase-09-editor-shell.md) · [Index](README.md) · [phase-11-job-system.md →](phase-11-job-system.md)
