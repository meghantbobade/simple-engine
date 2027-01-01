# Rendering and shader roadmap

v5.20 uses R3D for the main renderer and keeps the public game API in C. The wrapper targets small and medium games; it is not a scene editor or a node-based shader authoring tool.

## Implemented

- Stable engine handles, capability and resource diagnostics, viewport rendering, and DPI-aware screenshot capture APIs.
- Custom R3D surface shaders, custom screen shaders, typed uniforms, per-material aliases, safe reload, `.seprops` metadata defaults and ranges.
- Reusable `.semat` materials with base color, roughness, metallic, emission, normal and occlusion maps. Draw-time GLB material-slot and primitive overrides preserve cached import materials.
- Up to 64 scene light handles, with R3D selecting at most eight local lights per mesh.
- Configurable one- or two-cascade directional sun shadows, including split distance, map resolution, bias, softness, opacity, and range.
- SSAO, global IBL, static or manually refreshed probes, SSR, tone mapping, exposure, bloom, and ordered screen shader stages.
- Stylized shader examples, a live showcase, LUT grading, and a depth/normal outline pass.

## Remaining constraints

- The two sun cascades switch at the split without a transition blend. Camera-motion stability and a wider scene test matrix still need validation.
- Local-light shadows are not exposed through the engine wrapper.
- The default R3D material shader supports up to eight local lights per mesh. The 64-light pool is not a Forward+ or clustered per-pixel solution.
- SSR only reflects visible screen pixels. It misses off-screen geometry and may need scene-specific tuning.
- Shader authoring is code-first. There is no node editor, material inspector, automatic include/preprocessor system, or visual compiler diagnostics panel.
- Quality settings exist, but formal performance profiles and benchmark records across hardware/resolutions remain future work.
- The raylib fallback reports R3D-only shader, post, IBL, SSAO, SSR, and shadow features as unsupported.

## Recommended next work

1. Add cascade transition blending and validate camera movement, alpha-masked GLB surfaces, custom shaders, acne, and detachment.
2. Add a GLB material inspector/example that reports imported slots and previews a selected override.
3. Improve shader diagnostics with source locations and capability checks for shadow/probe variants.
4. Record repeatable frame-time and resource benchmarks at 1280x720 and 1920x1080 with varied light and post settings.
5. Consider local-light shadows only after the shadow-map memory and per-mesh cost are measured.

See [the rendering API guide](RENDERING_API.md) and [stylized shader guide](STYLIZED_SHADERS_AND_RENDERING.md) for current behavior and examples.
