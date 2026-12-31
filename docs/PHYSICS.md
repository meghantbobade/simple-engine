# V4.4 physics guide

V4.4 adds the repeatable quality suite described in
[PHYSICS_QUALITY.md](PHYSICS_QUALITY.md). See it for the coverage, invocation
and remaining validation gaps.

## Backend and lifecycle

`WorldCreate()` creates a world using the selected backend. The default is
Box3D 0.1.0 with one worker. `WorldCreateWithPhysicsWorkers(2)` requests two
workers when using Box3D. Values from 1 through 8 are accepted. Legacy
supports one worker. Check the returned pointer before use.

`PhysicsBackendName()`, `PhysicsSupportsExtended()` and
`PhysicsGetWorkerCount(world)` report the active configuration. Scene loading
creates a world with the default worker count. Each world owns its native
simulation and is released by `WorldDestroy`.

The entity API retains the V3.8 names. Bodies are created lazily when the
physics backend first needs them. Changes made through `transform.set` are
synchronized before the next physics step or query.

## Bodies and motion

```c
World *w = WorldCreate();
ObjectSpec s = ObjectDefaults();
s.body = DynamicBody(SE_SPHERE, 2.0f);
s.transform.position = (Vector3){0, 5, 0};
Entity ball = create.sphere(w, s);
physics.impulse(w, ball, (Vector3){2, 0, 0});
WorldStep(w, 1.0f/60);
WorldDestroy(w);
```

Use `StaticBody`, `DynamicBody` and `KinematicBody` to select body type.
Body shape can differ from the visible primitive. Set friction, restitution,
layer, mask and trigger on `BodySpec` before creating the entity. Mass is
specified in kilograms for dynamic bodies. Positions and dimensions use world
units, normally meters. Transform angles use degrees. Angular velocity and
torque use radians.

`physics.force` and `physics.torque` accumulate until the next fixed step.
`physics.impulse` changes velocity immediately. Use `physics.velocity`,
`physics.getVelocity`, `PhysicsAngularVelocity` and
`PhysicsGetAngularVelocity` for motion control.

## Time stepping

`WorldStep` accumulates frame time and advances at 60 Hz, with at most
0.25 seconds accepted per call. Box3D uses four solver substeps by default.
`PhysicsSetSubsteps(world, 1..16)` changes that count. More substeps cost
CPU time. The compatibility setting `PhysicsConfig.iterations` maps to
approximately one Box3D substep per three iterations. The legacy solver
uses the iteration count directly. Box3D manages sleeping internally, so
`sleepSeconds` applies only to the legacy solver.

Use `PhysicsConfigure` to enable or disable sleeping. `PhysicsWake` and
`PhysicsIsSleeping` control and inspect individual dynamic bodies.

## Collisions and queries

Box3D supports boxes, spheres, capsules, convex hulls, static triangle meshes
and static heightfields. Cylinders use a 16-sided convex approximation.
Spheres use the smallest half-dimension as radius. Capsules follow local Y.
Every object starts with one collider; the compound collider API below adds
up to eight more.
The legacy backend uses box approximations for cylinders and capsule raycasts.

`physics.raycast` returns the closest hit within a distance and layer mask.
Box3D raycasts ignore shapes containing the starting point. With Box3D,
`PhysicsOverlapSphere` fills an entity array up to its capacity and
`PhysicsCastSphere` sweeps a sphere along a translation vector. Initial
overlap is best checked separately. Query order for overlaps is unspecified.
The legacy backend reports no results for the extended queries. Check
`PhysicsSupportsExtended()` before using them.

Box3D enables continuous collision for dynamic versus static bodies by
default. `PhysicsSetCCD` marks a body as a bullet for additional continuous
checks against certain moving bodies. Fast moving pairs can still miss.
Use a cast when precise hit timing is required.

`WorldEvents` receives contact and trigger begin/end events after each
Box3D step. Queue world changes until `WorldStep` returns. End events
referencing already destroyed shapes may be skipped. `PhysicsGetContacts`
copies contact points, and `PhysicsGetImpacts` reports contact entities,
normal impulse and pre-solve normal velocity. `PhysicsDebugDraw` draws
contacts in a raylib 3D pass.

## Joints

`PhysicsDistanceJoint` creates a fixed-length constraint when stiffness is
zero, or a spring when stiffness is positive. The Box3D adapter converts
stiffness and damping to frequency and damping ratio using effective mass.
Anchors are in world space. Remove any joint with `PhysicsRemoveJoint`.
Destroying an endpoint also removes the joint.

Box3D additionally provides `PhysicsHingeJoint`, `PhysicsSliderJoint` and
`PhysicsFixedJoint`. Hinge limits and speed use radians. Slider limits and
speed use world units and units per second. `JointDrive` enables limits
and motors and sets maximum motor torque or force. Axes are world-space
directions. A zero return indicates failure or an unsupported backend.

## Diagnostics and limits

`PhysicsGetDiagnostics` reports the last completed Box3D step. It includes
whole-step time, Box3D collision and solver timing, transform timing, native
body/shape/contact-pair/joint/island counts, sleeping bodies, substeps and
worker count. Box3D's internal phase timings are millisecond measurements
from its profiler. Small scenes can show timer noise. Legacy returns zero
timings and counts with its configured single substep and worker.

Inside a raylib `BeginMode3D` block, use `PhysicsDebugDrawColliders` to draw
native collider outlines, `PhysicsDebugDrawJoints` for native joint anchors
and axes, and `PhysicsDebugDrawBounds` for broadphase bounds. They can be
called independently or together. The existing `PhysicsDebugDraw` continues
to draw contact points and normals.

The engine allows 1,024 entities and 128 joints per world. Box3D's
`PhysicsGetStats` and `PhysicsGetMetrics` contact counts reflect native
persistent contact pairs, including some non-touching pairs. They are not
the number of contact points. The legacy values use its own solver
definitions. Box3D does not expose a directly comparable candidate count or
CCD hit count through this adapter, so those fields are zero.

Scenes and prefabs retain linear and angular velocity, exact mass overrides,
and primitive/compound convex collider definitions. Scene files also retain
joints. IDs are recreated at load; recreate joints after prefab spawn.
Mesh and heightfield collider data, worker settings, callbacks and character
runtime state are not serialized. Mesh collision can be created from caller
arrays; automatic GLB-to-collider extraction and convex decomposition are
not included.

The Box3D character controller uses the native capsule mover and supports a
configurable maximum walkable slope (`CharacterSpec.maxSlopeDegrees`, with
zero selecting 50 degrees) and bounded step-up. Moving-platform carry and
slope-aware stepping on the legacy backend are not provided.

## Shape queries and collider authoring

Use `PhysicsQueryFilter` with a layer mask and `includeTriggers` to control
shape queries. `PhysicsOverlapSphereFiltered`, `PhysicsOverlapBox` and
`PhysicsOverlapCapsule` fill a caller-owned entity array up to its capacity.
Overlap order is unspecified and duplicate entities can occur when a body
has multiple colliders. `PhysicsCastBox` and `PhysicsCastCapsule` return the
closest accepted hit along a translation. Shape dimensions are half extents,
radius and half segment. The box rotation is in degrees. Capsule axis is a
world direction. Cast results ignore initial overlap.

`PhysicsAddBoxCollider`, `PhysicsAddSphereCollider`,
`PhysicsAddCapsuleCollider` and `PhysicsAddConvexCollider` add local colliders
to static, dynamic or kinematic bodies. They return a `ColliderID`; use
`PhysicsRemoveCollider(world, entity, id)` to remove that added collider.
Primitive offsets and rotations are relative to the body. Box dimensions are
half extents. Capsule rotation is applied to its local Y axis. Convex vertices
are local points transformed by the supplied local rotation and offset.
Convex hulls accept 4 through 64 vertices. At most eight added colliders can
be attached to one body. The original collider created with the entity cannot
be removed through this API.

Added colliders inherit friction, restitution, layer, mask and trigger from
the entity's `BodySpec`. For dynamic bodies, each added collider uses the
primary collider's density, so the body's calculated mass and inertia include
the extra geometry. Use the legacy backend only for the original single
collider; compound additions return ID 0 there. `PhysicsAddConvexHull` remains
available as a compatibility helper and now accepts dynamic bodies too.
Use `PhysicsAddColliderInfo` when an added collider needs its own friction,
restitution, layer, mask, trigger state or density. `PhysicsSetMass` overrides
the total mass and scales the computed inertia; the override is retained when
compound colliders are added or removed and is serialized with scenes.

`PhysicsAddTriangleMeshCollider` and `PhysicsAddHeightFieldCollider` accept
caller-owned vertex/index or row-major height arrays and create static-only
colliders. Triangle indices are triples; winding controls the single-sided
mesh orientation. Heightfield rows run along local Z and columns along local
X. The engine builds and retains Box3D's collision data until the collider or
body is removed. These two resource-backed collider kinds are runtime-only
and are omitted from scene/prefab files; recreate them from the source
geometry after loading.

Scene and prefab files append a `SE_COLLIDERS 1` section after components.
Older scene and prefab files without that section still load. Saving through
the legacy backend writes an empty section; loading a file that contains
compound colliders requires the Box3D backend.

```c
Entity chassis = create.cube(world, spec);
ColliderID wheel = PhysicsAddSphereCollider(
    world, chassis, 0.35f, (Vector3){-1.0f, -0.4f, 0.0f});
if (wheel) PhysicsRemoveCollider(world, chassis, wheel);
```

## Tests and comparison

Run `scripts/test.bat --no-pause` for engine, GLB and physics integration
tests. Run `scripts/physics_compare.bat --bodies 256 --frames 60` for a
headless benchmark. It measures elapsed time after 30 warm-up steps using
the same initial stack. Different solvers can produce different contact and
sleep states, so results depend on the scene and machine.

The interactive `scripts/physics_showcase.bat` demonstrates the extended
joints and sphere queries. `scripts/physics_lab.bat` covers stacks, fast
bodies, distance joints and friction.
