# Phase 14 — Audio (2–4 weeks)

> **Folders:** `core/platform/audio`, `engine/audio`, cooker audio import · **Needs:** Phase 1, 2, 7, 8, 11 (SPSC queue) · **Unlocks:** sound for the game
> **Docs:** [12 physics/anim/audio](../12-physics-animation-audio.md), [06 concurrency](../06-concurrency.md)

## Goal
Hand-written mixer: 3D positioned sounds, streamed music, buses with volume control.

## Why now
Gameplay (Phase 15) needs feedback. Audio is mostly independent and teaches real-time constraints (the audio thread must never block).

## Concepts — be able to explain
- [ ] PCM, sample rate, bit depth, channels, interleaving; dB vs linear gain. [GEA2 §15.1]
- [ ] Real-time audio constraints: no locks, no allocs, no I/O on the audio thread.
- [ ] Buffer size vs latency trade-off. [GEA2 §15.3.2]
- [ ] Resampling (linear first), pitch shifting.
- [ ] Voices → buses → master; per-voice DSP. [GEA2 §15.5]
- [ ] 3D: distance attenuation models, equal-power panning, Doppler, occlusion. [GEA2 §15.4]
- [ ] Virtual voices, priority, voice stealing.
- [ ] Streaming vs preloaded; compressed formats. [GEA2 §15.5.7]
- [ ] Basic filters (one-pole low-pass), convolution idea. [GEA2 §15.2–15.3]

## Tasks
**M1 — output**
- [ ] Platform backend: WASAPI (Win) / PipeWire or ALSA (Linux) in platform layer.
- [ ] Audio thread pulls from mixer; game → audio commands via SPSC queue (lock-free). [doc 06]
- [ ] Sine test tone at 48 kHz without glitches.

**M2 — playback**
- [ ] WAV decode (own parser) in cooker → engine sound format (PCM, optional ADPCM).
- [ ] Voices: play/stop/loop, volume, pitch; voice pool with handles.
- [ ] Mixer: float mix, clipping protection (soft limiter), buses (Master, SFX, Music, UI, Dialog). [GEA2 §15.5.8]

**M3 — 3D**
- [ ] Listener from camera; emitters from ECS `AudioSource` + `WorldTransform`.
- [ ] Distance attenuation (inverse / linear / custom curve), stereo equal-power pan. [GEA2 §15.4]
- [ ] Doppler (optional), low-pass by distance / occlusion raycast (with Phase 12).

**M4 — streaming & control**
- [ ] Streaming music from disk in chunks (async I/O, double buffer). [GEA2 §15.5.7]
- [ ] Compressed format: own ADPCM or stb_vorbis (allowed exception, doc 12).
- [ ] Ducking (music down when dialog plays); snapshots / mix states. [GEA2 §15.6]
- [ ] ImGui panel: bus volumes, active voices, CPU cost of mixer.

## Learn
**Read first (books):** GEA2 ch15. Doc 12.

**Online**
- Ross Bencina — "Real-time audio programming 101: time waits for nothing" (rossbencina.com). Must read.
- Guy Somberg (ed.) — *Game Audio Programming: Principles and Practices* Vol 1–4 (books; mixer, voices, 3D).
- Steven W. Smith — *The Scientist and Engineer's Guide to Digital Signal Processing* (free, dspguide.com).
- *Handmade Hero* — DirectSound/WASAPI + mixer episodes.
- Microsoft Learn — "About WASAPI"; PipeWire docs ("Tutorial"); ALSA `pcm` API docs.
- Will Pirkle — *Designing Audio Effect Plugins in C++* (filters, reverb; for stretch).

**Code to read**
- *miniaudio* (David Reid) — backend code per OS, resampler, mixing.
- *SoLoud* — voices, buses, 3D attenuation, small and readable.
- *stb_vorbis.c* — if you use it.

## Definition of Done
- [ ] Footsteps (from Phase 13 anim events) positioned in 3D; panning follows camera.
- [ ] Music streams from disk for 10+ min without glitches or memory growth.
- [ ] Volume per bus controllable in ImGui; ducking works.
- [ ] 64 simultaneous voices + voice stealing beyond limit, no clicks.
- [ ] Audio thread does no locks/allocs (verify by code review + allocator tag stats).
- [ ] Underruns counted and shown in overlay; zero in normal play.

## Verify
- Record output (write mix to WAV in debug) and inspect in Audacity for clicks/clipping.
- Stress: spawn 200 sounds in one frame → no crash, stealing works.

## Pitfalls
- Locks or `malloc` on the audio thread → glitches under load.
- Starting/stopping voices with abrupt volume → clicks; ramp gain over a few ms.
- Mixing in int16 → overflow; mix in float, convert at end.
- Sample-rate mismatch between assets and device without resampling → wrong pitch.

## Stretch
- Reverb (Schroeder/Freeverb), simple HRTF.
- Sound banks + event-based sound design data (randomized containers).
- Occlusion/obstruction via physics raycasts.

## Notes / decisions log
- _Linux backend: PipeWire or ALSA? —_

---
[← phase-13-animation.md](phase-13-animation.md) · [Index](README.md) · [phase-15-gameplay-polish.md →](phase-15-gameplay-polish.md)
