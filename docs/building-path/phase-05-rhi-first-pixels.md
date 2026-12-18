# Phase 5 — RHI: first pixels (2–4 weeks)

> **Folders:** `engine/rhi`, `engine/rhi/<api>`, `engine/render` (minimal) · **Needs:** Phase 1–4 · **Unlocks:** Phase 6 (ImGui backend), 7, 10
> **Docs:** [09 renderer](../09-renderer.md), [04 math](../04-math.md)

## Goal
GPU draws through your own RHI — no raw API calls in game code.

## Why now
You have a window, a loop, math and input. Pixels make every later system visible and debuggable. The RHI is the second big seam (after platform) — shape it from working code.

## Concepts — be able to explain
- [ ] GPU pipeline stages: app → geometry → raster → pixel. [RTR ch2, GEA2 §11.4.3]
- [ ] How GPUs hide latency (warps/waves, occupancy). [RTR ch3]
- [ ] Explicit API model: device, queues, command lists, PSOs, descriptors, fences. [GEA2 §11.4.7–11.4.9]
- [ ] Swapchain, present modes, frames in flight, why fences/semaphores. [doc 09 rules]
- [ ] Resource barriers / layout transitions (Vulkan/D3D12) or why GL hides them.
- [ ] Vertex/index buffers, uniform/constant buffers, push constants.
- [ ] Texture formats, sRGB vs UNORM, mips, samplers.
- [ ] Reversed-Z depth setup (clear 0, compare GREATER). [RTR §4.7.2]

## Tasks (milestones)
- [ ] **M1** Device + swapchain → clear color; resize handled (recreate swapchain).
- [ ] **M2** Hard-coded triangle — **raw API, no abstraction yet**.
- [ ] **M3** Extract RHI from working code: `Device`, `CommandList`, `Buffer`, `Texture`, `Shader`, `Pipeline`, `Fence`; generational handles. [doc 09 §A]
- [ ] **M4** Vertex + index buffers; depth buffer (reversed-Z).
- [ ] **M5** Uniform buffer + camera (free-fly using Phase 4 actions).
- [ ] **M6** Texture + sampler (stb_image *temporarily*; moves to cooker in Phase 7); mips via blit or CPU.
- [ ] **M7** PSO cache (hash of desc → pipeline).
- [ ] **M8** Frames in flight (2–3), per-frame upload ring buffer, fences before reuse.
- [ ] **M9** Shader compile step (offline via glslc/dxc/slang in CMake, temp until cooker).
- [ ] GPU debug: validation / debug layer on in Debug; debug names on objects; RenderDoc capture works. [RTR §18.1, GEA2 §12.9.4]

## Sketch
```cpp
namespace kr::rhi {
  BufferHandle   createBuffer(const BufferDesc&);
  PipelineHandle createPipeline(const PipelineDesc&); // cached by hash
  CommandList&   beginFrame();
  void cmdBeginPass(CommandList&, const PassDesc&);
  void cmdBindPipeline(CommandList&, PipelineHandle);
  void cmdDrawIndexed(CommandList&, u32 indexCount, u32 first, i32 vtxOffset);
  void endFrameAndPresent();
}
```

## Learn
**Read first (books):** RTR ch2–3, §4.7; GEA2 §11.1–11.4. Doc 09.

**Online (pick by API)**
- Fabian Giesen — "A trip through the Graphics Pipeline 2011" (fgiesen blog series). Read regardless of API.
- **Vulkan:** *vkguide.dev* (modern: dynamic rendering, sync2, bindless); *vulkan-tutorial.com*; Khronos *Vulkan-Guide* (GitHub); Hans-Kristian Arntzen — "Yet another blog explaining Vulkan synchronization" (themaister.net); Arseny Kapoulkine — "Writing an efficient Vulkan renderer" (zeux.io).
- **D3D12:** Microsoft *DirectX-Graphics-Samples* (GitHub); Jeremiah van Oosten — "Learning DirectX 12" (3dgep.com).
- **OpenGL:** *learnopengl.com* (Getting Started section); "OpenGL 4.5+ DSA" guides.
- RenderDoc docs — "Getting started" + "How do I…".
- Sascha Willems — Vulkan examples (GitHub).

**Code to read (RHI designs)**
- *sokol_gfx.h* (floooh) — tiny, multi-backend, great API shape.
- *NVRHI* (NVIDIA), *bgfx*, *The Forge*, *Diligent Engine* — bigger, compare their handle + command list APIs.

## Definition of Done
- [ ] Spinning textured cube + free-fly camera, stable frame time.
- [ ] Zero validation / debug-layer errors or warnings over a 5-min run incl. resizes and minimize.
- [ ] No backend API types or headers above `engine/rhi` (grep check).
- [ ] RenderDoc capture shows named resources and passes.
- [ ] Window resize/minimize/restore never crashes; frames-in-flight count configurable.
- [ ] Shaders built by build step, not at runtime from source.

## Verify
- Run with validation + GPU-assisted validation (Vulkan) / GBV (D3D12) once a week.
- Capture a frame in RenderDoc; inspect depth buffer → reversed (near bright).

## Pitfalls
- Designing the "perfect" RHI before the triangle. Write it raw, then extract.
- Over-wrapping: RHI mirrors one API's quirks 1:1 → second backend becomes impossible.
- Forgetting to wait on fences before reusing per-frame buffers → flicker/corruption.
- sRGB swapchain + manual gamma in shader → double gamma.
- Creating PSOs mid-frame without cache → hitches.

## Stretch
- Bindless textures (descriptor indexing). [GEA2 §11.4.9.3]
- Second backend (e.g. GL → Vulkan) to prove the seam.
- Pipeline cache saved to disk; async PSO compile.
- One 16³ chunk from a hard-coded voxel array, naive per-face mesh — first look at the target game (doc 09 voxel terrain).

## Notes / decisions log
- _API chosen: — reason:_

---
[← phase-04-game-loop-clocks-input.md](phase-04-game-loop-clocks-input.md) · [Index](README.md) · [phase-06-debug-tooling.md →](phase-06-debug-tooling.md)
