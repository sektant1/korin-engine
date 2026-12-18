# 12 — Collision/Physics, Animation, Audio (`engine/physics`, `engine/anim`, `engine/audio`)

All three are hand-writable. Build after renderer + world exist. Refs: GEA2 ch13–15.

---
## Collision & rigid bodies [GEA2 ch14]
First ask: does the game need physics, or just collision queries? [GEA2 §14.1]

### Collision detection [GEA2 §14.3]
- Collidable = shape + transform; lives in a separate collision world, linked to entity by handle. [GEA2 §14.3.1–14.3.2, §14.5.1]
- Primitives: sphere, capsule, AABB, OBB, convex hull, triangle mesh (static only). [GEA2 §14.3.4]
- Narrow phase: analytic tests per pair (sphere/sphere, AABB/AABB), SAT for boxes/convex polys, GJK for general convex. [GEA2 §14.3.5.1–14.3.5.5] EPA (penetration depth after GJK) is not covered in depth; look it up separately. Moving bodies / tunneling: [GEA2 §14.3.5.7].
- Broad phase → midphase → narrow phase; sweep-and-prune or spatial trees (octree, BSP, kd-tree); exploit frame-to-frame coherency. [GEA2 §14.3.6.1–14.3.6.3]
- Queries: raycast, shape cast, overlap — used by gameplay a lot. [GEA2 §14.3.7]
- Filtering: layers + masks. [GEA2 §14.3.8]
- Reuse math intersection functions (doc 04, RTR ch22).

### Voxel world collision (target game, doc 00)
- Voxel terrain is not a triangle mesh: query the grid directly. Collect solid voxels overlapped by an entity's swept AABB, resolve **per axis** (move Y, then X, then Z, clamp each) → stable walking, step-up, no tunneling at normal speeds.
- Voxel raycast with 3D DDA (Amanatides & Woo, "A Fast Voxel Traversal Algorithm for Ray Tracing", 1987): block pick/place, line of sight. Return hit block + face normal.
- For this game the character controller vs voxels matters most; full rigid-body dynamics is secondary (falling blocks, items, mobs can use the same AABB-vs-grid code).

### Rigid body dynamics [GEA2 §14.4]
- Linear: F = ma, integrate. Angular: inertia tensor, quaternion orientation. [GEA2 §14.4.2, §14.4.5–14.4.6]
- Integrator: book walks explicit Euler (simple, can go unstable) → Verlet → velocity Verlet, and mentions RK4. Use velocity Verlet or semi-implicit Euler with a **fixed timestep**. [GEA2 §14.4.4.1–14.4.4.5]
- Collision response: impulses (restitution), penalty forces, or constraints; friction; welding. [GEA2 §14.4.7.1–14.4.7.6] Constraints: point-to-point, hinge, prismatic, chains, rag dolls, powered. [GEA2 §14.4.8.1–14.4.8.8] Solver choice (e.g. sequential impulses) is outside the book's depth.
- Coming to rest, islands, sleeping for perf. [GEA2 §14.4.7.7]
- Step order: forces → integrate → detect → solve → write back. [GEA2 §14.4.10]
- Game integration: kinematic vs dynamic bodies, physics-driven vs game-driven objects, update placement in loop. [GEA2 §14.5.1–14.5.2]

---
## Animation [GEA2 ch13]
- Skeleton = array of joints, parent index, sorted parents-first. [GEA2 §13.2.1]
- Pose: local (SRT per joint) → global via hierarchy walk; bind pose + inverse bind matrices. [GEA2 §13.3]
- Clip: sampled keys per joint channel; local timeline, playback rate, looping; metachannels for events (footsteps). [GEA2 §13.4]
- Skinning: per-vertex up to 4 joint indices + weights; matrix palette = global × inverseBind; done in vertex/compute shader. [GEA2 §13.5, GEA2 §11.6.1, RTR §4.4]
- Blending: lerp (quat slerp/nlerp), cross-fades, blend trees, partial-skeleton, additive. [GEA2 §13.6]
- Compression: drop constant channels, quantize, key reduction / curves. [GEA2 §13.8]
- Action state machine with transitions + control params. [GEA2 §13.10]
- IK (two-bone first), attachments, root motion. [GEA2 §13.7.2, §13.11]
- Motion matching = advanced, later. [GEA2 §13.12]
- Pipeline: assimp/glTF in cooker → engine skeleton/clip format. [GEA2 §13.9]

---
## Audio [GEA2 ch15]
- Basics: sample rate, bit depth, decibels, PCM; signals + LTI/convolution for effects. [GEA2 §15.1–15.3]
- Platform output: WASAPI (Win), ALSA/PulseAudio/PipeWire (Linux) in platform layer. Audio thread with ring buffer fed by mixer. [GEA2 §15.3.2]
- Pipeline: voices → voice bus (per-voice DSP: pitch, filter, pan) → submix buses → master mixer → output. [GEA2 §15.5.1–15.5.6]
- 3D: distance attenuation, panning, Doppler, occlusion/reverb. [GEA2 §15.4]
- Voice management: priority, max voices, virtual voices.
- Assets: decode WAV yourself; compressed format (own ADPCM, or stb_vorbis as a 3rd-party exception). Stream music, preload SFX. [GEA2 §15.5.7]
- Mixing: groups/buses for SFX, music, dialog; ducking. [GEA2 §15.5.8, §15.6]
