# 10 — Shading, Lighting, Shadows, Post (`engine/render/*`)

Refs: GEA2 ch12, RTR ch5–12, ch14, ch20. This is the "artcraft" part — do it in steps, each verifiable.

## Color pipeline first [RTR §5.6, ch8; GEA2 §11.2.3, §12.7.1]
- Light math in **linear** space. Textures authored in sRGB → sRGB formats so GPU linearizes on sample.
- Render to HDR float target (RGBA16F). Tonemap (Reinhard → ACES-fit / AgX) → sRGB backbuffer.
- Exposure: manual first, auto (histogram) later.
Getting this wrong makes every later lighting step look wrong.

## Physically based shading [RTR ch9; GEA2 §12.1–12.4]
- Theory: radiometry, radiance, rendering equation, BRDF. [GEA2 §12.2–12.3, RTR §8.1, §9.3]
- Shading model: metal/roughness, Lambert diffuse + GGX microfacet specular, Smith G, Schlick Fresnel. [RTR §9.5–9.8, GEA2 §12.4.3–12.4.4]
- Energy conservation; roughness remap α = r². [RTR §9.8]
- Material params: baseColor, metallic, roughness, normal, AO, emissive (matches glTF).

## Lights [RTR §5.2, ch10; GEA2 §12.5.1]
Directional, point (inverse-square + windowed falloff), spot. Area lights later (LTC). [RTR §10.1]

## Normal mapping [RTR §6.7; GEA2 §11.6.2]
Tangent-space normals; MikkTSpace tangents computed in cooker.

## Shadows [RTR ch7; GEA2 §12.5.6]
1. Shadow map for one directional light. [RTR §7.4]
2. Bias + slope bias, PCF. [RTR §7.4, §7.5]
3. Cascaded shadow maps. [RTR §7.4.1]
4. Spot/point (cube) shadows; atlas.
5. Optional: PCSS / filtered (VSM/EVSM). [RTR §7.6–7.7]

## Environment / indirect [RTR ch10–11; GEA2 §12.5.2–12.5.4, §12.5.7]
- Skybox → IBL: prefiltered specular cubemap + split-sum BRDF LUT + irradiance (SH9). [RTR §10.3–10.6]
- Light probes for dynamic objects; reflection probes. [GEA2 §12.5.4–12.5.5]
- SSAO / GTAO. [RTR §11.3]
- Baked lightmaps: later, if static worlds. [GEA2 §12.5.3]
- Ray traced GI/reflections: much later; needs RT-capable API. [GEA2 §12.6, RTR §11.6–11.7]

## Many lights: forward vs deferred [RTR ch20; GEA2 §12.5.12]
| Path | Pros | Cons |
|---|---|---|
| Forward | MSAA, transparency, simple | many lights costly |
| Deferred (G-buffer) | many lights cheap | bandwidth, no MSAA, transparents need forward |
| Tiled / clustered (Forward+) | many lights + forward benefits | light-binning compute pass |
| Visibility buffer | low bandwidth, good with dense geo | complex |
Refs: [RTR §20.1–20.5, GEA2 §12.5.12.1–12.5.12.4]. Suggest: forward → clustered forward.

## Transparency [RTR §5.5; GEA2 §11.3.12]
Sorted back-to-front alpha blend; premultiplied alpha; OIT optional.

## Antialiasing [RTR §5.4; GEA2 §11.3.13]
MSAA (forward) or FXAA/SMAA → TAA (needs motion vectors + jitter; reprojection [RTR §12.2]).

## Post-processing [RTR ch12; GEA2 §12.7]
Order: TAA → DOF → motion blur → bloom → tonemap → color grade (LUT) → UI. [RTR §12.3–12.5]

## Voxel lighting (target game, doc 00)
- Classic blocky light: two 4-bit values per voxel — **sky light** (15 from open sky, no loss going straight down, −1 per step sideways) and **block light** (emitters like torches, −1 per step). Propagate with BFS flood fill; removal is a second BFS.
- Light computed on the CPU with the voxel data, interpolated per vertex by the mesher. Day/night = scale sky light in the shader, no re-mesh.
- Per-vertex **ambient occlusion** from the 3 neighbor voxels of each corner; flip the quad diagonal to hide AO anisotropy. Ref: Mikola Lysenko — "Ambient occlusion for Minecraft-like worlds" (0fps.net, 2013).
- Distance fog matched to view distance hides chunk pop-in.
- PBR, shadow maps and post above still apply. Cascaded shadows cover the large view distance of the sun.

## Other visual systems (later)
Particles [RTR §13.8, GEA2 §11.6.5], decals [RTR §20.2, GEA2 §11.6.6], sky/atmosphere + fog/volumetrics [RTR ch14, GEA2 §12.5.13], terrain [RTR §19.10.4, GEA2 §11.6.3], text rendering (SDF fonts) [RTR §15.5], sprites/billboards [RTR §13.5–13.6].

