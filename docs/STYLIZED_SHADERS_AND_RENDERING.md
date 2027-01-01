# Stylized shaders and rendering (v5.20)

## Stylized shader kit

Ready-to-load R3D surface shaders live in `assets/shaders/stylized/`. Each surface shader has a matching `.seprops` file describing agent-facing names, labels, defaults, and value ranges.

| Shader | Use | Main controls |
| --- | --- | --- |
| `toon_bands.glsl` | stepped diffuse lighting | `u_steps`, `u_ambient`, `u_shadow_floor` |
| `rim_fresnel.glsl` | rim lighting | `u_rim_strength`, `u_rim_power`, `u_rim_color`; update `u_view_position` from the camera |
| `dissolve_dither.glsl` | ordered dither dissolve | `u_cutoff`, `u_edge_width`, `u_edge_color` |
| `wind_wobble.glsl` | animated vertex wind | `u_amplitude`, `u_frequency`, `u_speed`, `u_time` |
| `palette_surface.glsl` | stylized saturation and contrast | `u_saturation`, `u_contrast`, `u_shadow_tint`, `u_highlight_tint` |

Load a shader with `RenderLoadSurfaceShader`, create a reusable material with `RenderMaterialCreate`, assign the shader with `RenderMaterialSetShader`, then set uniforms with the typed `RenderMaterialSet*` functions. `RenderSurfaceShaderPropertyCount` and `RenderSurfaceShaderPropertyGet` read the adjacent metadata. Shader reload keeps handles alive and preserves values for matching uniforms.

`examples/stylized_shader_showcase.c` demonstrates all five surface effects, a LUT pass, and a depth/normal outline pass. Run it with `scripts/run_stylized_shader_showcase.bat`. Left/Right selects a surface example; hold Up/Down to tune its featured value; R reloads that surface shader; G toggles LUT grading; O/P toggle outlines; B toggles SSR. Mouse movement and WASD explore the scene.

## Screen passes, SSR, and stage order

`lut_grade.glsl` accepts a horizontal 3D LUT strip through `u_lut`; the included `teal_warm_lut.png` is 16 slices wide, each 16 by 16 pixels, for a total image size of 256 by 16. `depth_normal_outline.glsl` samples scene depth and normals through `SampleDepth` and `SampleNormal`. These inputs are provided by R3D screen shaders. They are not available in the raylib fallback.

Screen passes are assigned a stage and order at load time. The current pipeline runs scene passes, built-in post effects (including SSAO, bloom and exposure/tone mapping according to R3D's order), output passes, then final passes. Keep color grading at `RENDER_SCREEN_STAGE_OUTPUT` when it should act on the tone-mapped image. R3D's screen shader source contract exposes `SampleColor`, `SampleDepth`, and `SampleNormal`.

SSR is opt-in through `RenderSettings.ssr`; defaults remain off. Its ray steps, binary refinement steps, step size, thickness, distance and edge fade are configured in `RenderSettings`. SSR is screen-space, so it can only reflect visible on-screen surfaces and may miss off-screen geometry. Check `RenderGetCapabilities` before enabling backend-specific effects.

## Reusable materials and imported GLB overrides

`MaterialSpec` supports base color/texture, roughness, metallic, emission strength/texture, normal texture and normal scale, plus occlusion and a custom surface shader. A material handle stores reusable state; clone it with `RenderMaterialClone` before making per-object variants. Saving/loading a `.semat` stores renderer-managed image file paths. GLB-embedded texture handles are asset-scoped and must be used while their owning GLB remains loaded.

GLB material and primitive overrides are draw-time only:

```c
RenderDrawGLBWithMaterialSlotOverride(renderer, asset, materialIndex, transform, variant);
RenderDrawGLBWithPrimitiveOverride(renderer, asset, primitiveIndex, transform, variant);
```

These calls draw the complete GLB, replacing the material only on the selected slot or primitive while leaving cached imported materials untouched. Material indices refer to the imported GLB material slots; primitive indices are the global traversal order reported by the importer. `RenderDrawGLBMaterialSlot` and `RenderDrawGLBPrimitiveMaterial` draw only the selected slot or primitive, for applications assembling their own draw list.

Color textures are sampled as display color. Normal, occlusion, and other data maps are sampled as linear data. `RenderTextureSetSampling` applies filter and wrap modes to a renderer-loaded texture handle. Missing GLB maps use R3D's material defaults; a missing base-color map is white, and missing normal/occlusion/emission maps contribute no extra map effect. GLB texture sampler settings are imported from the asset; explicit sampling changes apply to renderer-owned texture handles.

## Cascaded sun shadows

The R3D backend supports one or two directional shadow cascades. Two cascades are the default when shadows are enabled. `RenderSettings.shadowCascadeSplit` selects the near cascade boundary as a fraction of `shadowDistance` (0.05–0.95). `shadowResolution`, bias, softness, opacity, and distance still configure the shadow maps; each cascade receives one array layer at that resolution. Changing cascade settings reallocates the sun's shadow layers. `RenderGetCapabilities().directionalShadowCascades` reports support, and diagnostics count active cascade maps.

The cascades use camera-frustum slices and texel-snapped light-space centers. They currently switch at the split without a transition blend. Test camera movement and tune the split/resolution for the scene. The raylib fallback does not support cascades. Local light shadows remain opt-in at the R3D level and are not exposed by the engine's local-light wrapper.

## Backend differences

Query `RenderGetCapabilities` at startup. The R3D backend supports surface shaders, screen passes, SSR, PBR maps, shadows, SSAO, bloom, and IBL. The raylib fallback does not support custom surface/screen shaders, SSR, R3D shadows/SSAO/bloom/IBL, or selective GLB material/primitive overrides; unsupported settings and operations return `false` or a failed shader report.
