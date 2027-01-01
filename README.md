# Simple Engine 5.20

This version adds an R3D-based rendering and shader workflow for small and medium C game projects. It includes reusable PBR materials, GLB material overrides, custom surface and screen shaders, metadata-driven shader parameters, local light handles, two-cascade sun shadows, SSAO, IBL/probes, SSR, bloom, and tone mapping. Physics and animation remain separate engine modules.

## Build and run

On Windows, run `scripts\build.bat` from this folder. The setup script downloads
MinGW and raylib into the ignored `.deps` directory; CMake builds the vendored
Box3D and R3D libraries. A working internet connection is needed for the first
setup. To build your own C game, run `scripts\build_game.bat source.c output.exe`.

```bat
scripts\build.bat
scripts\run_ibl_probe_showcase.bat
lighting_showcase\run_lighting_showcase.bat
```

The IBL showcase combines environment probes with tone mapping, bloom, and ordered screen passes. The lighting study shows two-cascade sun shadows, studio IBL, local lights, SSR, SSAO, and varied PBR materials. Details are in [the rendering API guide](docs/RENDERING_API.md) and [stylized shader guide](docs/STYLIZED_SHADERS_AND_RENDERING.md).

Use `scripts\build_game.bat source.c output.exe` to build a game. The public umbrella header is `include/se/engine.h`; rendering declarations are in `include/se/render.h`.

## Current rendering limits

- R3D selects at most eight local lights for one mesh; 64 scene light handles are available.
- Sun shadows support one or two cascades with a hard split and no transition blend. Local-light shadows are not exposed by the wrapper.
- SSR is screen-space and cannot reflect off-screen geometry.
- The raylib fallback reports R3D-only features as unsupported.
