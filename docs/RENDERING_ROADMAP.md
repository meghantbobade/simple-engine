# Rendering and Shader Roadmap

This roadmap grows the current R3D renderer into a shader-friendly rendering layer for small and medium prototype games. It keeps R3D as the rendering backend and treats the Intel UHD 620 / OpenGL 3.3 machine as the baseline for performance and feature checks.

## v5.10 implementation status

- Phase 0: renderer capability and diagnostics queries, quality/resolution-scale settings, stable shader/material/light handles, and DPI-aware full-window/viewport screenshot capture are implemented. DPI behavior still needs manual verification at multiple Windows scaling levels and multi-monitor changes.
- Phase 1: R3D surface shader loading, reports, per-material aliases, typed uniform/sampler setters, entity/model/whole-GLB material binding, and reusable `.semat` assets are implemented. Selective override of one imported GLB material is not exposed. Screen shader handles remain future work.
- Phase 2: 64 stable scene light handles with point/spot updates, priority ordering, enable/release, diagnostics, and a default per-mesh cap of 8 are implemented. R3D performs its own per-mesh bound culling. This is not a Forward+ grid; dozens of overlapping lights on a single mesh remain outside current capability. Layer masks and per-object light masks are not exposed.
- Phases 3–5 remain planned: sun shadows/CSM, SSAO, IBL/probes, bloom, tone mapping, and screen shader chains are not exposed by the engine API yet.

## Current state and R3D limits

The engine currently exposes PBR material values, GLB material and texture loading, ambient and directional light, four local-light slots, and fog. It does not expose custom shaders, environment probes, SSAO, bloom, tone mapping, or shadows through its public wrapper. The renderer currently disables shadows.

The pinned R3D version already provides surface shaders, screen shaders, PBR materials, environment maps, probes, SSAO, bloom, tone mapping, and directional shadows. Its surface shader source uses R3D's `vertex()` / `fragment()` contract and material inputs such as albedo, roughness, metalness, and emission.

Important constraints:

- The engine wrapper has a hard-coded four local-light slots.
- R3D defaults to at most eight local lights submitted per mesh. The limit is a compile-time setting. R3D checks light bounds against each mesh, then stops when this per-mesh limit is reached.
- R3D's `BeginCluster` / `EndCluster` API culls groups of draw calls. It is not a Forward+ light grid.
- R3D's roadmap lists cascaded directional shadow maps as unimplemented. Its current directional shadow map is fixed at 4096 by 4096, which is too costly as a low-end default.
- `SEAgentCaptureScreenshot` currently captures with `LoadImageFromScreen` and does not explicitly reconcile Windows drawable pixels with logical window coordinates. This causes the black DPI margin seen at 125% scaling.

The engine should not promise 32–64 lights affecting every mesh until the per-mesh shader limit and R3D implementation have been extended and benchmarked. A practical first target is 32–64 lights available in a scene, with a smaller set selected for each mesh.

## Phase 0: Rendering contract, diagnostics, and DPI capture

Define stable engine-owned handles and settings before adding effects:

- Generation-checked handles for lights, surface shaders, screen shaders, and probes.
- Public engine headers that do not expose raw R3D pointers.
- `RenderCapabilities` reporting the selected backend and its supported features and limits.
- `RenderSettings` for resolution, shadows, SSAO, bloom, IBL, and quality profiles.
- Render diagnostics for active, culled, and capped lights; active shadow maps; shader failures; and GPU resource counts.

Fix screenshots early so later render tests can compare reliable images:

- Capture the drawable framebuffer at its actual pixel dimensions.
- Support full-window and explicit viewport capture.
- Crop or map from physical drawable pixels to the requested client or viewport rectangle. Do not blindly scale the image based only on the Windows DPI percentage.
- Test 100%, 125%, 150%, and 200% scaling, window resizing, and moving between monitors with different scaling.

## Phase 1: Plug-and-play surface shaders

Expose R3D surface shaders through a small engine API. A user writes an R3D surface shader source file, loads it from C, assigns it to a material, and sets parameters from game code.

Planned operations:

- Load from file, release, reload safely, and return compile diagnostics.
- Set typed float, integer, boolean, vector, color, and texture-sampler values.
- Assign a shader to an engine material, standalone model, entity, or selected GLB material.
- Keep shader uniforms independent per material instance. R3D aliases share compiled shader code while storing separate uniform state.
- Preserve cached GLB materials by applying overrides to a material instance or draw override rather than mutating the shared asset.
- Return an explicit unsupported-feature error on the raylib fallback instead of silently ignoring the shader.

Example API shape (names are illustrative):

```c
SESurfaceShader shader =
    RenderLoadSurfaceShader(renderer, "shaders/pulse.glsl", &report);

SEMaterial material = RenderMaterialCreate(renderer, MaterialDefault(WHITE));
RenderMaterialSetShader(renderer, material, shader);
RenderMaterialSetFloat(renderer, material, "u_speed", 2.0f);
RenderBindMaterialInstance(renderer, world, object, material);
```

Starter examples should include a pulsing surface, a small vertex deformation, and a stylized lighting shader. Keep them inside the OpenGL 3.3 hardware baseline. A shader must report which R3D rendering variants it supports, including shadow and probe passes when enabled.

## Phase 2: Scalable local lights

Replace the fixed `RenderPoint` / `RenderSpot` slot interface with stable light handles:

- Create, update, enable, disable, and destroy point and spot lights.
- Store range, priority, and optional object or layer masks.
- Keep 32–64 lights available scene-wide, cull lights that cannot affect visible objects, and report overflow in render diagnostics.
- Select relevant lights per mesh deterministically so nearer or explicitly higher-priority lights win.
- Keep shadow casting off for local lights by default.

Start with R3D's existing per-mesh light path and profile it. Consider a modest increase from eight to sixteen lights per mesh only after UHD 620 measurements. If a mesh must receive dozens of overlapping local lights at once, extend or replace R3D's light selection / shader path with actual Forward+ or clustered light lists. The existing R3D draw-cluster API does not provide this by itself.

## Phase 3: Sun shadows and SSAO

Implement shadow support in two steps:

1. Expose directional-light shadow enablement and quality settings. Make the shadow map resolution configurable in the R3D integration; the current fixed 4096 map should not be the default on the target GPU. Add controls for bias, softness, opacity, and shadow distance where R3D supports them.
2. Add two-cascade directional shadows in the R3D layer. This needs an R3D extension or an upstream version that supports cascades; it is not just a wrapper call. Begin with modest cascade resolutions and stable split distances. Keep local-light shadows optional and disabled by default.

Expose SSAO with an inexpensive preset: low sample count, controlled radius, and optional reduced-resolution processing. Keep it adjustable per renderer and off by default until an application opts in.

Test acne, peter-panning, cascade transitions, alpha-masked GLB materials, and custom surface shaders in the shadow pass.

## Phase 4: Image-based lighting and environment probes

Start with one global environment source:

- Load an environment cubemap or supported HDR / sky source.
- Generate or load diffuse irradiance and specular prefiltered maps through R3D.
- Expose environment intensity and rotation.
- Prefer precomputed maps for normal gameplay startup to avoid expensive runtime generation.

Then expose a small number of local reflection / lighting probes using R3D's probe API. Keep probe capture static or manually refreshed by default. Dynamic captures should be opt-in because they can add substantial GPU work.

## Phase 5: Tone mapping, bloom, and custom screen shaders

Expose R3D's existing environment and screen-shader pipeline instead of implementing parallel copies:

- Add predictable tone-mapping and exposure controls first.
- Add optional bloom controls for threshold, strength, and quality.
- Add custom full-screen shaders at the documented scene, post, and output stages.
- Document and enforce the stage order for SSAO, bloom, tone mapping, and custom screen passes.
- Provide toggles and ordering for custom post passes without renderer code changes.

Do not enable every effect by default. Keep a clean baseline image and let projects opt into effects.

## Phase 6: Performance profiles and validation

Provide Low, Balanced, and High quality profiles, tuned on the Intel UHD 620. Benchmark a fixed scene at 1280x720 and 1920x1080 with imported GLB materials, multiple local lights, shadows, and post effects. Record frame time and resource use; draw-call counts alone are not enough.

Automated checks should cover:

- Surface shader success and compile failure messages.
- Independent uniform values for materials sharing a shader.
- Shader assignment and release across entities, standalone models, and GLB material overrides.
- Light ordering, per-mesh limits, overflow reporting, and scene-wide light counts.
- Shadow stability and shadow shader variants.
- Environment and probe load / release behavior.
- Post-process stage order and enabled/disabled profiles.
- Screenshot dimensions and crop correctness at multiple Windows DPI scales.

## Recommended order

1. Define handles, capabilities, diagnostics, and fix DPI-aware screenshot capture.
2. Add surface shader loading, material assignment, uniforms, and a complete example.
3. Replace four light slots with handles and implement per-mesh light selection.
4. Expose low-cost sun shadows and SSAO; then add cascades in the R3D layer.
5. Add global IBL, followed by limited local probes.
6. Add tone mapping, bloom, and custom screen-shader chains.
7. Benchmark, tune profiles, and validate shader / lighting combinations on UHD 620.

## v5.11 Phase 3 implementation status

- Implemented opt-in single directional sun shadows and configurable resolution (default 1024), depth/slope bias, softness, opacity, and shadow distance.
- Implemented opt-in R3D SSAO settings: sample count, radius, bias, intensity, and power. R3D's existing pass runs at half resolution.
- Local-light shadows remain disabled by default.
- Two-cascade directional shadows are not implemented. R3D 0.10 stores one directional shadow matrix/layer per light; completing cascades requires expanding its light data, shadow rendering, and forward/deferred shader sampling. Cascade split stability and transition tests remain outstanding.
- Visual tests for acne, peter-panning, GLB alpha masks, and custom shadow shaders remain outstanding; current automated tests verify settings acceptance, map allocation, resolution lock after allocation, and existing rendering/animation suites.
## v5.12 visible validation scene

Added `examples/render_explorer.c` and `scripts/run_render_explorer.bat` for a maximized, interactive scene. It exercises first-person capsule movement, collisions, pushable crates, imported GLB props, configurable directional sun shadows, SSAO, and screenshot capture. The scene currently validates the single-map directional shadow path; cascades remain a separate R3D extension.

