# Physics quality and repeatable checks

## Run the suite

```powershell
.\scripts\test.bat --no-pause
```

The full test command runs the API, asset, integration and physics quality
executables. Select the raylib renderer with `$env:SE_BACKEND="raylib"`.
Select the legacy physics backend with `$env:SE_PHYSICS="legacy"`.

The headless quality executable runs two identical 32-body stack scenes and
compares a quantized final-state hash and ordered contact-event sequence. On
Box3D it also compares the result using one and two workers. It checks a
capsule character stepping onto a low step and being carried by a translating
kinematic platform. Finally, it runs a 128-body, 600-step stress scene and
checks finite positions, body counts and contact counts.

## Reading the results

The printed hash is a same-build regression signal. It is quantized to 1e-5
world units; it is not a promise of cross-platform or cross-version bitwise
determinism. A mismatch means investigate the scene, event order, compiler,
backend version and worker settings before changing the expected result.

The printed CPU time uses the C runtime clock around simulation steps only.
It excludes rendering and does not measure GPU time. Save results from a
known machine and build when establishing a local baseline. Compare repeated
runs on the same setup; the suite intentionally does not enforce a universal
millisecond threshold.

## Current coverage and remaining validation

The integration suite also covers triggers, query masks, shape casts, static
triangle meshes and heightfields, custom mass, impact data, saved collider
definitions, joint save/load and joint cleanup when an endpoint is destroyed.
It covers high-speed shape casts and dynamic/static contact. The character
quality scene checks a low step and translating platform carry.

The suite is not a substitute for a broad game test matrix. It does not yet
cover rotating-platform carry, detailed slope boundary behavior, very large
world precision, thousands of joint configurations, platform-specific
compiler determinism, long duration soak tests or performance thresholds on
multiple CPUs. Add a regression scene before changing behavior in any of
those areas.

## Simulation rules

- Advance physics through `WorldStep`; its internal simulation uses a fixed
  60 Hz step and drops frame time beyond its documented per-call cap.
- Treat callbacks as notifications. Queue entity creation/destruction and
  other structural changes until `WorldStep` returns.
- Do not call mutating world or physics APIs from worker threads. Box3D says
  its external API is not generally thread-safe; read-only queries are the
  supported concurrent case.
- Use SI-like scale: meters, kilograms, seconds, and radians for angular
  velocity and joint angular values. Render dimensions should match physics
  dimensions.
- Use CCD selectively for fast dynamic bodies. Keep shape casts for explicit
  gameplay hit checks where the hit result must be queried immediately.

## Backend status

Box3D is the full-featured backend used for compound/resource-backed
colliders, motors, diagnostics and the native capsule mover. The legacy
backend remains a compatibility path with reduced features. Run both test
variants when modifying shared APIs; passing the legacy suite does not prove
feature parity.
