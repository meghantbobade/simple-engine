# Simple Engine 5.15

This version keeps the rendering Phase 5 controls and fixes R3D bloom feedback on drivers such as Intel UHD 620. Bloom downsample and upsample passes now ping-pong between separate mipmapped textures, avoiding reads from a texture object attached for rendering. Rendering effects remain opt-in; the default is linear tone mapping, exposure 1, auto exposure off, and bloom off.

## Build and run

On Windows, run `scripts\build.bat` from this folder. The setup script downloads
MinGW and raylib into the ignored `.deps` directory; CMake builds the vendored
Box3D and R3D libraries. A working internet connection is needed for the first
setup. To build your own C game, run `scripts\build_game.bat source.c output.exe`.

```bat
scripts\build.bat
scripts\run_ibl_probe_showcase.bat
```

The showcase combines IBL and environment probes with tone mapping, bloom, and two ordered screen passes. Controls are listed in [the rendering API guide](docs/RENDERING_API.md).

Use `scripts\build_game.bat source.c output.exe` to build a game. The public umbrella header is `include/se/engine.h`; rendering declarations are in `include/se/render.h`.

## Rendering additions

- R3D tone-map modes: linear, Reinhard, filmic, ACES, and AgX.
- Manual and temporal auto exposure controls.
- Optional bloom mode, threshold, softness, intensity, spread, and filter radius.
- Custom screen shader chains for scene, post, output, and final stages, with runtime enablement and ordering.
- Capability and diagnostics queries for screen shader support and chain capacity.

The raylib fallback reports these R3D-only features as unsupported.
