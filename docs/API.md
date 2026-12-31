# C API guide

V3.9 uses Box3D by default. See the [physics guide](PHYSICS.md) for backend
selection, units and limits. `PhysicsSupportsExtended()` reports support for
hinge, slider and fixed joints and sphere overlap and cast queries.
The legacy backend returns no results for those operations.

Include `se/engine.h` for world, physics, object and human animation APIs. It includes `se/animation/object.h`. Use `se/render.h` for rendering and `se/asset.h` for GLB imports. The Windows build helper links `libse3.a`, Box3D, the selected renderer and raylib. See the [README](../README.md).

## World and creation

```c
World *w=WorldCreate();
ObjectSpec s=ObjectDefaults();
s.name="Ball";
s.transform.position=(Vector3){0,5,0};
s.color=ORANGE;
s.body=DynamicBody(SE_SPHERE,2);
Entity ball=create.sphere(w,s);
physics.impulse(w,ball,(Vector3){2,4,0});
```

`create.cube`, `sphere`, `cylinder` and `capsule` take a world and object specification. Scale gives full dimensions, rotation is in degrees. Creation returns 0 on failure. `StaticBody`, `DynamicBody` and `KinematicBody` select the physics body. Set the body shape, layer, mask, friction, restitution and trigger flag in the specification as needed.

`entity.alive`, `find`, `duplicate`, `parent` and `destroy` manage world-local handles. Parenting preserves local transforms and rejects cycles. Bodies must remain roots. Destroying an entity destroys its descendants. `transform.set`, `local` and `position` set local transforms or read local transforms and world positions. `EntitySetVisible` controls world rendering.

Call `WorldStep(w,dt)` each frame and `WorldDestroy(w)` when done. `WorldGravity` changes gravity. `WorldEvents` installs contact and trigger callbacks. Queue world changes until the step has finished.

## Physics and characters

- `physics.force`, `impulse`, `torque`, `velocity` and `getVelocity` control bodies. Forces and torques are consumed on the next fixed step.
- `physics.raycast` tests a ray against a layer mask and fills a `RayHit`.
- `PhysicsDefaults`, `PhysicsConfigure`, `PhysicsGetStats` and `PhysicsGetMetrics` configure and inspect the simulation.
- `PhysicsSetCCD`, `PhysicsWake`, `PhysicsIsSleeping`, `PhysicsAngularVelocity` and `PhysicsGetAngularVelocity` control motion and sleep state.
- `PhysicsDistanceJoint` creates a rigid distance constraint or spring using world-space anchors. `PhysicsRemoveJoint` removes it.
- `PhysicsGetContacts` copies contact data. `PhysicsDebugDraw` draws it inside a 3D frame.
- `character.create`, `move` and `grounded` provide a basic kinematic character controller. `create` places the capsule center at the given position. `create_at_feet` takes a bottom-center position, matching the usual human model origin; `feet_position` returns that world-space point. Call move each frame with a movement direction, jump flag and delta time.

See [physics notes](PHYSICS.md) for collision approximations and units.

## Components, scenes and prefabs

Register a fixed-size, byte-copyable type with `component.registerType(w,"Health",sizeof(Health))`. Use `component.add`, `get`, `remove` and `next` to access or iterate values. Start iteration with entity 0. Component storage belongs to the world.

`scene.save` writes a world and `scene.load` returns a new world or NULL. Use `scene.load_with_error(path, error, capacity)` to receive a short failure message in a caller-owned buffer. Mass is only required for dynamic bodies; saved mass values on static, kinematic and bodyless objects are ignored. `prefab.save` writes an entity tree and `prefab.spawn` creates a copy at a supplied transform. Runtime joints, callbacks and controller state need to be recreated after loading. Component layouts depend on the build.

## Rendering

Create a renderer after `InitWindow` using `RenderCreate(RenderDefaults())`. Destroy it before `CloseWindow`. Inside `BeginDrawing` and `EndDrawing`, call `RenderBegin(r,camera)`, then `RenderWorld`, `RenderDrawGLB` or `RenderModelDraw`, then `RenderEnd(r)`. Use `RenderBeginViewport(r,camera,rect)` to draw a clipped 3D view inside a window-space rectangle, as the editor does for its Scene and Game panes. The R3D backend owns the 3D pass. `RenderPrepare` remains available for older code and is unnecessary with `RenderBegin`.

`RenderBackground` sets the R3D background. Also call raylib's `ClearBackground` each frame for the fallback. `RenderSun`, `RenderAmbient`, `RenderPoint`, `RenderSpot`, `RenderLightOff`, `RenderFog` and `RenderFogOff` configure lighting and fog. Point and spot lights share four slots. Spot angles are in degrees. `RenderConfigure` changes distance, culling and lighting settings.

`MaterialDefault`, `MaterialMetal` and `MaterialMatte` create editable material specifications. Set roughness and metallic from 0 to 1. `RenderBindMaterial` assigns a material to a world entity. Unbind before replacing a world if the renderer continues to be used. `RenderLoadTexture` and `RenderLoadModel` return renderer-owned cached handles. `RenderModelDraw` uses one supplied material for every mesh of a legacy model. The GLB API preserves imported materials and is described in [ASSETS.md](ASSETS.md).

Create a reusable renderer-owned material with `RenderMaterialCreate`, bind it to multiple objects with `RenderBindMaterialInstance`, clone it for independent values, and release it before destroying the renderer. `RenderMaterialSave` and `RenderMaterialLoad` use portable `.semat` files containing PBR values plus paths for engine-loaded textures and surface shaders. Embedded GLB texture handles cannot be written as standalone material paths. Material and shader handles are generation-checked; a released handle becomes invalid.

Custom R3D surface shaders load with `RenderLoadSurfaceShader`. Assign one to a material with `RenderMaterialSetShader`, then set typed shader uniforms on that material. Each material gets an R3D shader alias, so different instances can share compiled code and keep separate uniform values. `RenderDrawGLBMaterial` applies a material override to every primitive in the GLB draw; per-imported-material selective overrides are not exposed yet. Surface shaders are unsupported by the raylib fallback, which reports this through `RenderGetCapabilities` and the shader report. See [RENDERING_API.md](RENDERING_API.md) for examples and current limits.

`RenderLightCreate` creates generation-checked point or spot light handles with an integer priority. The R3D backend supports 64 live engine light handles. Lower priority values are submitted first; R3D's default shader still evaluates at most 8 local lights per mesh. R3D then tests light bounds against the mesh and selects intersecting lights in that order. Changing a light priority rebuilds native light ordering, so update priorities between frames. The raylib fallback supports four dynamic light handles. `RenderGetCapabilities`, `RenderGetDiagnostics`, and `RenderSettingsDefaults` expose backend limits and runtime counts. Diagnostics count world primitive light pairs outside range and candidates beyond the eight-light per-mesh limit. Settings can change quality and internal resolution scale; unsupported shadows, SSAO, bloom, and IBL requests return false until those features are wrapped.

`SEAgentCaptureScreenshot` reads the drawable framebuffer dimensions rather than the DPI-virtualized window dimensions. `SEAgentCaptureViewportScreenshot` captures and crops a window-space rectangle with the drawable/window scale applied.

`RenderSetInstancing` toggles R3D batching for compatible root primitives. `RenderSupportsInstancing` identifies backend support. `RenderGetStats` reports world submissions, engine culls and render requests, including standalone models. The request count is not a GPU draw count. See [R3D.md](R3D.md) for limits and backend differences.
# Agent inspection

`include/se/inspect.h` is included by `se/engine.h`. Use `SEInspectObject` to
copy a coherent snapshot of an entity, `SEInspectScene` to enumerate live
entities and get summary diagnostics, or the JSON functions for text-based
agent/tool integration. JSON functions return required characters excluding
the NUL terminator; call with `(NULL, 0)` to size a buffer.

See [EDITOR.md](EDITOR.md) for the complete field list and example.
See [AGENT_BRIDGE.md](AGENT_BRIDGE.md) for name-based live-world read/write calls.


v5.11 adds opt-in R3D sun shadows and SSAO through `RenderSettings`. The default sun shadow map is 1024x1024; resolution is configurable before first shadow allocation. SSAO uses R3D's half-resolution path. Cascaded directional shadows remain unsupported; see [RENDERING_API.md](RENDERING_API.md) for settings and limits.
