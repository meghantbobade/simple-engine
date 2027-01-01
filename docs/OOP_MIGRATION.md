# Private C++ ownership boundary

v5.16 starts an incremental move toward object-oriented engine internals while
keeping the supported game API in C. `include/se/*.h` remains the boundary used
by C games and AI-written game code. C++ types are private to `src/`.

## First owner: EngineWorld

`src/engine_world.cpp` defines a private `EngineWorld` owner. It contains the
existing C-compatible `World` storage and controls its initialization and
shutdown. The C entry points `WorldCreate`, `WorldCreateWithPhysicsWorkers`,
and `WorldDestroy` construct and destroy that owner. Other C modules continue
to receive the same `World *` and use the same functions.

This is an ownership boundary, not yet a conversion of entity storage,
components, or physics into C++ classes. Those systems remain C and keep their
existing behavior. The storage is the first member of the owner; a compile-time
assertion protects the pointer layout needed by the C API.

## Build

The Windows build compiles `engine_world.cpp` with MinGW g++ and archives it
with the C objects. C games still compile with gcc and link the C++ runtime
through the build helper. Direct game builds should use
`scripts/build_game.bat`, which supplies the required libraries.

## Phase 2: physics and rendering backend boundaries

The private `SEPhysicsBackend` interface dispatches world initialization,
shutdown, and fixed-step simulation. Box3D and legacy physics each provide an
implementation. Renderer selection remains a build-time choice: R3D and raylib
provide separate implementations of the shared public render API. They do not
yet use a private renderer vtable, so the renderer part of Phase 2 remains open.

## Next boundaries

Future work can move component storage and serialization behind a private
registry, then add a renderer backend descriptor if runtime backend selection
or shared renderer lifecycle dispatch becomes necessary.

## Phases 3 and 4: component data and safe saves

Components can opt into versioned serialization with
`component.registerSerializableType`. The serializer callback first reports
the payload size when called with a null output buffer, then writes that many
bytes to the supplied buffer. The loader callback receives those bytes and the
schema version. Existing `registerType` components remain supported and are
stored as raw bytes for backward compatibility; those raw types are not
portable across changed C layouts. Scene files write component section v2 and
continue reading the older unversioned component section. Serializer schema
migrations are not yet provided: incompatible versions fail to load clearly.

Scene and prefab saves write a sibling `.tmp` file and replace the destination
only after all writes and close succeed. Windows uses `MoveFileEx` with replace
and write-through flags; other platforms use `rename`.
Each step should preserve the public C signatures and scene compatibility.
