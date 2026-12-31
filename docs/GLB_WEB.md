# Web GLB preparation

## Viewer

Run `scripts/model_viewer.bat` with a local path or direct HTTPS GLB URL. The launcher downloads URL inputs, prepares a cached GLB, and starts the selected renderer. Web URLs must contain a self-contained GLB. A link to a web page is not a model file.

The cache lives in `build/glb-cache`. Downloaded originals live in `build/web-models`. A local GLB can reference local sidecar resources. Their contents are included in the cache key. Remote sidecar URLs are unsupported.

## Preparing for C

Run `scripts/prepare_model.bat input.glb output.glb [max-texture-size]`. The default texture limit is 2048, and the output must be a new file. Use the output path with `RenderLoadGLB`. The game needs no Node.js runtime for prepared files.

The tool uses glTF Transform, Draco, meshoptimizer, Sharp and the Basis Universal transcoder distributed with Three.js. Dependencies are pinned in `tools/glb/package-lock.json`. Installation occurs on first use.

## Conversion behavior

- PNG, JPEG, WebP, AVIF and 2D Basis KTX2 images are decoded and converted to PNG. Large images are resized.
- Draco and meshopt geometry is decoded. GPU instances are expanded into nodes. Quantized attributes are converted to floating point.
- Missing normals are generated from triangle faces. Missing UVs become zero coordinates. Large primitives are split into 60,000-vertex chunks.
- Texture transforms and the selected UV set are baked into UV0. If maps use different UV layouts, the first layout is used for all maps and a warning is printed.
- Skins and morph targets are baked using the default pose and weights. Animation clips are removed. Only the default material variant is used.
- Advanced material extensions such as transmission, clearcoat and sheen are approximated by core metallic-roughness PBR. These effects can look different. Unsupported required extensions are reported.

The runtime accepts up to 256 MiB per GLB, 1,024 nodes, 256 meshes and materials, 64 images, 1,024 primitives and 2,048 primitive instances. Very large or unusual assets may need further simplification. The native image limit is 4096 per side and 32 MiB per image. The preparation default is smaller for integrated graphics.

## Tests

Run `scripts/test_glb_tools.bat` for generated Draco, meshopt, WebP, UV transform, alpha, skin and morph tests. Pass a local Basis KTX2 image as the first argument to include the KTX2 test. Run `scripts/test.bat --no-pause` for C engine tests.
