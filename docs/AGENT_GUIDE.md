# Guide for coding agents

## Start here

The public game API remains C. v5.16 begins moving ownership into private C++
internals; game code should continue to include `se/engine.h` and use the build
scripts. See [the OOP migration note](OOP_MIGRATION.md) for the current boundary.

Use `se/engine.h` for normal game code. It includes the smaller public
headers. Include individual headers when a module only needs a narrow API.
Keep game code in `examples/` or a separate project.

| Task | Public header | Example |
| --- | --- | --- |
| Create and transform objects | `se/world.h` | `examples/quickstart.c` |
| Bodies, joints and queries | `se/physics.h` | `examples/physics_showcase.c` |
| Character movement | `se/character.h` | `examples/fps_courtyard.c` |
| Save scenes and prefabs | `se/scene.h` | `tests/test.c` |
| Store custom data | `se/component.h` | `tests/test.c` |
| Lighting and drawing | `se/render.h` | `examples/render_gallery.c` |
| Load GLB assets | `se/asset.h` | `examples/model_viewer.c` |
| Use canonical humanoid joint names | `se/animation/human_skeleton.h` | `tests/human_skeleton_test.c` |

## Working conventions

- Initialize object specs with `ObjectDefaults()` and transforms with
  `TransformIdentity()`. Check returned entity IDs and pointers for failure.
- Own each world explicitly. Call `WorldStep` every frame and
  `WorldDestroy` when finished. IDs and component types belong to one world.
- Use the public modules such as `create.cube`, `transform.set` and
  `physics.impulse`. Avoid accessing `src/internal.h` from game code.
- Transform rotations use degrees. Angular velocity and hinge limits use
  radians. Time is in seconds.
- Create the renderer after opening a raylib window. Draw between
  `RenderBegin` and `RenderEnd`. Release renderer resources before closing
  the window.
- Queue world changes made by contact callbacks until `WorldStep` returns.
- Check `PhysicsSupportsExtended()` before using Box3D-only features.
  See `docs/PHYSICS.md` for backend differences.

## Build and verify

From this folder, run

```powershell
.\scripts\build_game.bat .\examples\quickstart.c .\build\quickstart.exe
.\scripts\test.bat --no-pause
```

Add tests in `tests/` for behavior changes. Run
`scripts/test_glb_tools.bat` after importer changes.
Keep public signatures and existing examples compatible. Prefer small
changes within the owning source file. Leave vendored libraries unchanged
unless the task explicitly requires an update.
