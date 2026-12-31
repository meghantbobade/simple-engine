# GLB assets

The C runtime loads static glTF 2.0 binary models with embedded PNG or JPEG images. Use `RenderLoadGLB`, `RenderDrawGLB` and `RenderReleaseGLB` as shown in `examples/quickstart.c`. Call drawing between `RenderBegin` and `RenderEnd`.

For a downloaded model, use `scripts/model_viewer.bat`. It prepares the model automatically. For a game, prepare a file ahead of time using `scripts/prepare_model.bat input.glb output.glb`, then load the output with the C API.

The runtime supports PBR base color, normal, metallic/roughness, occlusion and emissive textures. It also supports vertex colors, double-sided materials, alpha mask and blend, unlit and emissive strength. The raylib fallback blends in submission order, so overlapping transparent objects can appear incorrectly.

The runtime requires static triangle primitives with positions, normals and UV0, up to 65,535 vertices per primitive. The preparation tool generates missing normals and UVs, converts strips and fans, splits large primitives and bakes the default skin and morph pose. Missing UVs become zero coordinates. See [GLB_WEB.md](GLB_WEB.md) for details.

Models do not automatically create physics colliders. Use the physics API to add primitive bodies.
