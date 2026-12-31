# R3D integration

## Build and run

From this folder run

```powershell
.\scripts\build.bat
.\scripts\build.bat --raylib
.\build\bin\r3d\render_gallery.exe
.\build\bin\r3d\model_viewer.exe assets\water_bottle.glb
```

The default is R3D. Set `SE_BACKEND=raylib` in the environment to select the fallback in launchers and `build_game.bat`. The explicit `--raylib` build flag selects the fallback for that build. Each backend has its own `libse3.a` and binaries. R3D is linked statically after `libse3.a`, followed by raylib and the Windows graphics libraries.

The R3D build requires CMake, Python 3, MinGW and raylib 5.5. The scripts generate the R3D shaders and build a static library. If a workspace is moved, CMake may retain old absolute paths. Remove the generated `build/r3d` directory and rebuild if that happens.

R3D 0.10.0 is a pinned pre-release from https://github.com/Bigfoot71/r3d. Its zlib license is in `vendor/r3d-0.10.0/LICENSE`. A marked one-line include fix in `vendor/r3d-0.10.0/src/r3d_model.c` adds string.h for the local GCC. Assimp and upstream examples are disabled. The engine uses its existing cgltf importer.

## Frame lifecycle

```c
InitWindow(1280, 720, "Scene");
Renderer *r = RenderCreate(RenderDefaults());
World *w = WorldCreate();
/* Check both pointers before entering the loop. Create entities here. */
while (r && w && !WindowShouldClose()) {
    WorldStep(w, GetFrameTime());
    RenderBackground(r, (Color){31, 46, 63, 255});
    BeginDrawing();
    ClearBackground((Color){31, 46, 63, 255});
    RenderBegin(r, camera);
    RenderWorld(r, w, camera);
    /* RenderDrawGLB(r, model, pose) can be called here. */
    RenderEnd(r);
    DrawText("Scene", 12, 12, 20, WHITE);
    EndDrawing();
}
WorldDestroy(w);
RenderDestroy(r);
CloseWindow();
```

Define a valid `Camera3D camera` before the loop. See `examples/quickstart.c` for a complete program. R3D owns the 3D pass and composites its result at `RenderEnd`. Do not wrap it in raylib's `BeginMode3D`. Raylib debug drawing can be issued in a separate `BeginMode3D` block afterward, without the R3D depth buffer.

R3D uses global state, so only one R3D renderer can exist at a time. Create it after the window and destroy it before closing the window. If the OpenGL capability check fails, build the raylib backend. There is no automatic in-process switch between the two linked backends.

## Scope

R3D handles PBR materials, directional light, four local light slots, ambient light, fog and rendering of supported static GLBs. `RenderSetInstancing` toggles batching of compatible root primitives. `RenderSupportsInstancing` reports support for the selected backend. Grouped draws preserve nonuniform scale and rotation. Parent transforms, capsules and nonpositive scales use individual submissions.

`RenderGetStats` reports visible world entities, engine-culled entities and submitted render requests. GLB and standalone model requests contribute to the request count. These are API submissions, which can differ from actual GPU draw calls. R3D performs its own additional internal culling.

Shadows, SSAO, bloom, reflections, animation and advanced post-processing are not enabled or exposed here. The raylib fallback uses the previous forward shader and has no instancing. The two pipelines can produce different lighting and material appearance. No GPU mesh collision is provided.

## Benchmark

Run the same scene with both builds

```powershell
.\build\bin\r3d\render_benchmark.exe --warmup 30 --frames 120
.\build\bin\r3d\render_benchmark.exe --warmup 30 --frames 120 --no-instances
.\build\bin\raylib\render_benchmark.exe --warmup 30 --frames 120
```

Optional `--width` and `--height` select the window size. The benchmark uses 400 cubes, a floor and eight copies of the sample GLB. It reports wall-clock frame time including drawing and buffer swap, plus p50 and p95. It does not measure GPU time or VRAM. Run several times on an idle machine for a reliable comparison.

One local Intel HD Graphics 620 run at 1280 × 720 produced the following results. They are indicative and depend on driver, windowing and system load.

| Backend | Average ms | FPS | p95 ms | Render requests |
|---|---:|---:|---:|---:|
| R3D, instanced | 10.279 | 97.29 | 11.304 | 34 |
| R3D, individual | 10.776 | 92.80 | 12.594 | 433 |
| raylib forward | 6.407 | 156.08 | 8.445 | 433 |

For this scene the raylib fallback was faster. R3D provides a different rendering pipeline and lower submission count with instancing. Evaluate both using your own scene and resolution before choosing.

## Checks

Run `scripts/test.bat --no-pause` for the headless physics and GLB validation tests. Run `scripts/render_check.bat` for a windowed comparison of rotated, scaled primitives with instancing enabled and disabled. The check requires scene pixels and allows up to 3% significantly different pixels. Set `SE_BACKEND=raylib` to check the fallback.

The model viewer accepts a GLB path through `scripts/model_viewer.bat "path/to/model.glb"`. Drag with the right mouse button or use the arrows to orbit, use the wheel to zoom, and use WASD to pan. Hold plus or minus to scale the model. O toggles orbit, L toggles direct light, and R resets the view.
