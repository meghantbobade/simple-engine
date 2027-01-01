# Rendering API: Reusable Materials, Shaders, and Lights

This page describes the R3D-backed renderer API in v5.20. Handles are owned by a `Renderer`, must not be reused after release, and must be released before `RenderDestroy`. See [Stylized Shaders and Rendering](STYLIZED_SHADERS_AND_RENDERING.md) for the v5.20 shader kit, SSR controls, texture behavior, and GLB override APIs.

## Reusable materials

```c
Renderer *renderer = RenderCreate(RenderDefaults());
MaterialSpec spec = MaterialMetal((Color){180, 120, 70, 255});
spec.roughness = 0.32f;
spec.texture = RenderLoadTexture(renderer, "assets/metal_albedo.png");

SEMaterial metal = RenderMaterialCreate(renderer, spec);
RenderBindMaterialInstance(renderer, world, objectA, metal);
RenderBindMaterialInstance(renderer, world, objectB, metal);

SEMaterial variant = RenderMaterialClone(renderer, metal);
MaterialSpec changed = spec;
changed.color = (Color){80, 120, 200, 255};
RenderMaterialSetSpec(renderer, variant, changed);
RenderBindMaterialInstance(renderer, world, objectC, variant);
```

The material handle stores a reusable `MaterialSpec` and up to 32 custom shader uniform values. Clones copy both. `RenderMaterialSave` and `RenderMaterialLoad` use a text `.semat` file (version 4); the loader accepts versions 2 and 3 as well. It serializes base color, roughness, metallic, emission, normal scale, renderer-loaded base/normal/occlusion/emission texture paths, source shader path, and custom float/int/vector/sampler values. It rejects embedded GLB texture handles because those require a GLB asset reference to resolve.

Use `RenderBindMaterial` when a short-lived `MaterialSpec` is enough. Use `RenderBindMaterialInstance` for shared named/loaded material state or independent shader uniforms. A binding is scoped to the world and entity handle.

## Custom R3D surface shaders

Surface shader files use R3D's source format, not raw vertex/fragment GLSL files. For example:

```glsl
#pragma usage opaque

uniform float u_gain = 1.0;

void fragment() {
    ALBEDO *= u_gain;
}
```

Load and assign it from C:

```c
RenderReport report;
SESurfaceShader shader = RenderLoadSurfaceShader(
    renderer, "shaders/pulse.glsl", &report);
if (!shader) {
    TraceLog(LOG_ERROR, "Shader error: %s", report.message);
}

SEMaterial material = RenderMaterialCreate(renderer, MaterialDefault(WHITE));
RenderMaterialSetShader(renderer, material, shader);
RenderMaterialSetFloat(renderer, material, "u_gain", 0.8f);
RenderBindMaterialInstance(renderer, world, object, material);
```

Supported setters are float, int, vec2, vec3, vec4, and texture sampler. R3D material aliases isolate uniform state for each material handle. Loading the same shader path returns the same source handle; release it only after all materials using it are released. The raylib fallback explicitly reports that R3D surface shaders are unsupported.

### Shader property metadata

Put an optional UTF-8 text file beside the shader, using the shader filename plus `.seprops`. Each non-comment line contains 16 whitespace-separated fields:

```text
# type name label default-x default-y default-z default-w min-x min-y min-z min-w max-x max-y max-z max-w range|norange
float u_gain Gain 1 0 0 0 0 0 0 0 10 0 0 0 range
vec3 u_tint Tint 1 1 1 0 0 0 0 0 1 1 1 0 range
```

Types are `float`, `int`, `bool`, `vec2`, `vec3`, `vec4`, `color`, and `texture`. Labels are single tokens; use underscores for spaces. Vector values use the first two, three, or four numeric fields as appropriate. Texture metadata has no numeric default; set its sampler from code. `RenderSurfaceShaderPropertyCount` and `RenderSurfaceShaderPropertyGet` enumerate the declarations in file order. Metadata is optional, limited to 32 properties, and validated when loading or reloading a shader. Material creation applies the declared numeric defaults, and typed material setters clamp values to declared ranges. Texture metadata remains code-assigned.

### Reloading during iteration

`RenderReloadSurfaceShader(renderer, shader, &report)` recompiles the source file in place. The shader handle and material handles stay valid. Compilation happens before any live aliases are replaced; on failure, the old compiled shader and all existing materials remain active. On success, cached material uniform values are reapplied to fresh aliases, and metadata is re-read. Call reload from the application’s main/render thread after saving the shader. File watching is not automatic in this version. `RenderReport.message` gives a wrapper-level reason; R3D’s log contains driver/compiler diagnostics.

The property metadata and reload APIs return no shader support on the raylib fallback; reload returns `false` with an unsupported-feature report.

`RenderModelDrawMaterial` draws a standalone model with a material handle. `RenderDrawGLBMaterial` applies a material to every primitive for one draw. v5.20 adds `RenderDrawGLBWithMaterialSlotOverride` and `RenderDrawGLBWithPrimitiveOverride` for drawing the full imported asset while changing one material slot or primitive for that draw only.

## Lights and limits

```c
LocalLightSpec lamp = {
    .position = {2, 3, 1}, .direction = {0, -1, 0},
    .color = (Color){255, 220, 170, 255},
    .intensity = 2.0f, .range = 12.0f,
    .innerAngle = 20.0f, .outerAngle = 35.0f
};
SELight light = RenderLightCreate(renderer, false, lamp, 10);
RenderLightUpdate(renderer, light, lamp, 5);
RenderLightSetEnabled(renderer, light, false);
RenderLightRelease(renderer, light);
```

The R3D wrapper supports up to 64 live scene light handles. Lower integer priorities are submitted first. Updating priority rebuilds native R3D light ordering, so do that outside a render pass. R3D tests light bounds against each mesh, then includes at most eight local lights per mesh in its default shader. This is a scene-wide pool with per-mesh culling and ordering; it is not a Forward+ grid, and one mesh cannot yet receive dozens of overlapping lights. `RenderGetDiagnostics` reports active lights, handle-table allocation failures, and per-frame world-object light candidate pairs culled or beyond the per-mesh limit. The per-frame counts cover engine world primitives; standalone models and GLB submissions are not included in those two counters.

The raylib fallback supports four dynamic local lights and no R3D surface shaders, IBL, bloom, tone mapping, auto exposure, or screen passes. Query `RenderGetCapabilities` before using backend-specific features. Unsupported R3D settings return false; unsupported screen shader loads return a report explaining the limitation.

## Screenshot capture

`SEAgentCaptureScreenshot(path)` reads the drawable framebuffer dimensions, which avoids the DPI-virtualized logical-size mismatch. `SEAgentCaptureViewportScreenshot(path, rect)` takes a window-space rectangle and maps it to drawable pixels before cropping. Test on Windows at multiple display scale settings when validating a desktop tool.

## Sun shadows and SSAO

v5.20 exposes R3D directional shadow maps and SSAO through `RenderSettings`. Both are off by default. The default directional shadow map resolution is 1024 square; choose a power-of-two resolution from 256 to 8192. One or two cascades are supported. The default split is 0.25 of the shadow distance. Local point and spot lights remain unshadowed by default.

```c
RenderSettings settings = RenderSettingsDefaults();
settings.shadows = true;
settings.shadowResolution = 1024;
settings.shadowCascadeCount = 2;
settings.shadowCascadeSplit = 0.25f;
settings.shadowDistance = 80.0f;
settings.shadowDepthBias = 0.0008f;
settings.shadowSlopeBias = 0.002f;
settings.shadowSoftness = 2.0f;
settings.shadowOpacity = 1.0f;
settings.ssao = true;
settings.ssaoSampleCount = 8;
settings.ssaoRadius = 0.8f;
settings.ssaoBias = 0.03f;
settings.ssaoIntensity = 1.0f;
settings.ssaoPower = 1.0f;
if (!RenderSetSettings(renderer, settings)) { /* invalid or unsupported */ }
```

R3D processes SSAO at half resolution. The wrapper exposes sample count, world-space radius, bias, intensity, and power, but no full-resolution mode. Cascaded directional shadows are not implemented in this version: R3D 0.10's directional light data and shadow pass each support one map per light. Alpha-masked GLB materials and custom surface shaders still need visual validation in a shadow-enabled scene.

## Image based lighting and probes (v5.13)

`RenderLoadEnvironment` takes a source panorama/cubemap and an optional `.seibl` cache path. On a cache miss it loads the sky cubemap and asks R3D to generate diffuse irradiance and specular prefiltered maps. Save the generated maps during development or asset cooking with `RenderSaveEnvironmentCache`; normal startup can then load that cache. Cache files are specific to this vendored R3D map sizes and cache version, so regenerate them after changing those constants. Keep the original panorama/cubemap available because it also supplies the visible sky.

```c
RenderReport report;
SEEnvironment env = RenderLoadEnvironment(renderer,
    "assets/studio_panorama.hdr", "assets/studio_panorama.seibl", &report);
if (!env) TraceLog(LOG_ERROR, "%s", report.message);
RenderSetEnvironment(renderer, env, 0.8f, 0.0f); // energy, rotation in radians

SEProbe room = RenderProbeCreate(renderer, (Vector3){0, 1, 0}, 8.0f,
    true, true); // local diffuse and specular capture
RenderProbeSetFalloff(renderer, room, 2.0f);
RenderProbeRefresh(renderer, room); // one capture at the next RenderEnd
// Dynamic updates are opt in:
RenderProbeSetDynamic(renderer, room, true);
```

Probes default to a static capture and have shadow capture disabled. Manual refresh is scheduled for the next `RenderEnd`; dynamic mode captures each frame and can be expensive. Up to eight probes and eight loaded environment handles are supported by the wrapper. Probe resource allocation and cache map sizes are managed by R3D. Release probe/environment handles before `RenderDestroy`. Raylib fallback returns a failed report/false for IBL and probe operations. `RenderGetDiagnostics` reports live environments and active probes.

Run `scripts\\run_ibl_probe_showcase.bat` for an interactive scene. It creates a small panorama locally, writes an IBL cache the first run, and demonstrates static/manual/dynamic probe controls. Use `WASD` plus mouse to move, `+/-` for environment energy, arrow keys to rotate, `F` to refresh the static probe, and `D` to toggle per-frame capture.

## Tone mapping, bloom, and screen shader stages (v5.15)

R3D owns the post pipeline. `RenderSettings` now configures its existing tone mapper, manual or automatic exposure, and bloom. The defaults preserve the clean baseline: linear tone mapping at exposure 1, auto exposure off, and bloom off. To enable an effect, change settings and call `RenderSetSettings`:

```c
RenderSettings settings = RenderSettingsDefaults();
settings.tonemap = RENDER_TONEMAP_ACES; // LINEAR, REINHARD, FILMIC, ACES, AGX
settings.exposure = 1.15f;
settings.tonemapWhite = 1.0f;
settings.bloom = true;
settings.bloomMode = RENDER_BLOOM_SCREEN; // MIX, ADDITIVE, SCREEN
settings.bloomThreshold = 1.0f;
settings.bloomSoftThreshold = 0.5f;
settings.bloomIntensity = 0.12f;
settings.bloomLevels = 0.5f;       // spread / mip pyramid usage in [0, 1]
settings.bloomFilterRadius = 1.0f;
settings.autoExposure = false;     // opt in; temporal adaptation settings are exposed too
if (!RenderSetSettings(renderer, settings)) { /* invalid values or unsupported backend */ }
```

R3D applies these built-in stages in this order: SSAO is resolved during scene rendering; `SCENE` custom passes run on HDR scene color; built-in depth of field, bloom, then auto exposure run when enabled; `POST` custom passes run on HDR color; tone mapping/output conversion runs; `OUTPUT` custom passes run on display-referred color; anti-aliasing runs; then `FINAL` custom passes run before blit. Prefer `OUTPUT` for ordinary art effects. `SCENE` changes can affect bloom and exposure measurements. `POST` happens after those HDR effects but before tone mapping.

The R3D bloom pyramid uses two mipmapped render targets in a ping-pong pattern. Every downsample and upsample pass reads one texture object and writes the other, so no mip level is sampled from the texture object attached to the active framebuffer. This avoids undefined feedback behavior seen on some OpenGL drivers. `bloom_test\run_bloom_test.bat --smoke-bloom` runs a brief bloom-enabled render and writes `bloom_smoke_capture.png` in the test folder; run the interactive test without arguments to inspect settings manually.

Screen shader files follow R3D's fragment-only shader format (`void fragment()`, `SampleColor(TEXCOORD)`, `COLOR = ...`). Load a shader into a stage with an explicit order. Lower order runs first. `RenderGetCapabilities().maxScreenShadersPerStage` reports the limit of eight enabled passes per stage in this build; tied orders use handle slot order. `RenderGetDiagnostics` reports live and active custom screen shaders. Enable, disable, reorder, or move passes at runtime without changing renderer code. Each handle owns its compiled shader and uniform state.

```c
RenderReport report;
SEScreenShader grade = RenderLoadScreenShader(renderer,
    "assets/shaders/screen_warm_grade.glsl", RENDER_SCREEN_STAGE_OUTPUT, 10, &report);
if (grade) {
    RenderScreenShaderSetFloat(renderer, grade, "u_strength", 0.7f);
    RenderScreenShaderSetEnabled(renderer, grade, true);
    RenderScreenShaderSetOrder(renderer, grade, 5); // run earlier in OUTPUT
}
```

Uniform setters support float, int, vec2, vec3, vec4, and textures. R3D logs a warning when a uniform name or type does not match the shader. Release each handle with `RenderScreenShaderRelease`, or let `RenderDestroy` release all remaining shaders. `RenderGetCapabilities().screenShaders` and `.bloom` report support. The raylib fallback reports both unsupported.

Run `scripts\\run_ibl_probe_showcase.bat` to see tone mapping, bloom, environment lighting, probes, and two custom OUTPUT passes. Controls: `+/-` exposure, `T` tone map, `B` bloom, `V` custom passes, `L` auto exposure, `[`/`]` IBL energy, arrows rotate the environment, `F` refreshes the static probe, and `D` enables continuous probe capture.
