# Animation in Simple Engine 5.9

Animation has separate object and skeleton APIs. Phase 1 adds retargeting from a separate animation asset. Phase 2 adds a C state graph with float parameters, conditional transitions, one-dimensional and two-dimensional clip blend spaces, and crossfades. Phase 3 adds weighted additive layers with reference-pose deltas and optional joint masks. Phase 5 adds two-bone IK for human arms and legs. Phase 6 feeds extracted root motion into a kinematic physics entity. Phase 4 morph/facial animation remains unimplemented.

## Agent-facing graph and blend space

The graph is built through C calls, so a code agent can describe the desired states and conditions directly. A graph borrows its `SEHumanRuntime`; release the graph before releasing the runtime. Create the graph after loading the character:

```c
#include "se/animation.h"

SEHumanGraph *graph = se_human_graph_create(human);
se_human_graph_add_clip_state(graph, "idle", idleClip, true, 1.0f);
unsigned walkRun[] = { walkClip, runClip };
float speeds[] = { 0.0f, 6.0f };
se_human_graph_add_blend1d_state(graph, "locomotion", "speed",
    walkRun, speeds, 2, true, 1.0f);
se_human_graph_add_transition(graph, "idle", "locomotion", "speed",
    SE_ANIM_PARAM_GREATER, 0.1f, 0.18f);
se_human_graph_start(graph, "idle", 0.0f);

// Each frame, set gameplay parameters, evaluate the graph, then update/draw.
se_human_graph_set_float(graph, "speed", playerSpeed);
se_human_graph_update(graph);
se_human_runtime_update(human, GetFrameTime());
se_human_runtime_draw(human, transform);
```

Add states before transitions. Transition rules support `GREATER`, `GREATER_EQUAL`, `LESS`, `LESS_EQUAL`, `EQUAL`, and `NOT_EQUAL`; if multiple transitions from the active state match, the first added wins. Parameters are floats, so boolean flags can use 0 and 1. A 1D blend state needs sorted, strictly increasing sample positions and at least two clips. It clamps beyond the first and last sample and blends the adjacent pair between samples. Clip playback uses R3D Blend2 nodes; blend points are not time-warped or phase-synchronized, so use clips authored with compatible timing. Current graph limits are 32 states, 64 transitions, 32 parameters, and 64 samples per blend state. The runtime caches up to 512 blend nodes.

`se_human_runtime_blend1d` is also available for direct control without a graph. Use either the graph or direct playback/blend calls on a runtime at a time, since both control the same animation tree root.

## Two-dimensional blend spaces

Define sample points in a 2D parameter plane and triangles connecting them. Each point references a clip. At runtime the engine computes barycentric weights inside the mesh and clamps outside values to the nearest mesh edge. A valid mesh has 3–32 points, 1–64 triangles, valid indices, and no degenerate triangles. `se_human_runtime_blend2d` drives a runtime directly; `se_human_graph_add_blend2d_state` adds an agent-facing state driven by two float parameters.

```c
SEBlendPoint2D points[] = {
    { idleClip, { 0, 0 } },
    { walkClip, { 0, 1 } },
    { strafeClip, { 1, 0 } },
    { backClip, { 0, -1 } }
};
SEBlendTriangle2D triangles[] = { { 0, 1, 2 }, { 0, 2, 3 } };
se_human_graph_add_blend2d_state(graph, "move", "strafe", "forward",
    points, 4, triangles, 2, true, 1.0f);
```

Clip phases are not synchronized. Choose sample clips with compatible timing and consistent root motion.

## Foot locking

Add a foot lock to an existing two-bone IK chain. During update, a low-speed foot under the plant height captures a world-space anchor; the lock applies that anchor as the IK target. The lock releases when the foot rises over the release height or moves too fast. Call `se_human_runtime_update_foot_locks` after the animation update and pass the character world transform. Ground is a flat world-Y plane; slopes and moving platforms are not supported by this helper.

```c
int lock = se_human_runtime_add_foot_lock(human, footChain,
    groundY, 0.08f, 0.2f, 0.15f, 1.0f);
se_human_runtime_update(human, dt);
se_human_runtime_update_foot_locks(human, characterTransform, dt);
```

`se_human_runtime_foot_lock_active` reports whether an anchor is currently held. The lock is a lightweight plant/release detector and does not do contact probing or terrain alignment.

## Additive layers and joint masks

Add an animation clip as a layer over the currently active clip, graph state, or blend space. `referenceTimeSeconds` selects the pose in that layer clip treated as zero; a value of `0.0f` uses its first pose. The engine subtracts that reference pose from the sampled clip before adding the weighted delta to the base pose. Pass a list of exact skeleton joint names to restrict the layer; pass `NULL, 0` for a full-body layer.

```c
const char *upperBody[] = { "Spine", "Chest", "LeftArm", "RightArm" };
int aimLayer = se_human_runtime_additive_layer(
    human, aimClip, 0.65f, 0.0f, upperBody, 4);
if (aimLayer >= 0) {
    // Update this from aim input each frame, then update/draw the runtime.
    se_human_runtime_set_additive_layer_weight(human, (unsigned)aimLayer, aimWeight);
    se_human_runtime_set_additive_layer_playback(human, (unsigned)aimLayer, true, 1.0f);
}
```

Layers are applied in the order they are added, with a maximum of 8 per runtime. A mask contains only the joint names listed; include every joint that should receive the layer. R3D masks support skeletons of up to 256 bones. Weight is clamped to 0 through 1. Layers start looping at speed 1; use `se_human_runtime_set_additive_layer_playback` to change those values. Additive pose deltas are translation/scale offsets and quaternion component deltas relative to the chosen reference pose; this is suitable for basic authored additive clips, but is not a full anatomical additive solver. Layers and graph state changes compose together on the same runtime.

## Phase 5: two-bone IK

Use one chain for a hand or foot. Upper, lower, and end joints must be direct parent/child links in that order. The target and pole vector are in the character model's local space. Pole direction selects the elbow/knee bend plane. The solver clamps unreachable targets to the chain's reachable range and supports up to 8 chains per runtime. After the animation graph evaluates, IK updates the chain's local joint matrices and rebuilds model-space matrices from that same animated pose; this preserves the clip pose on unaffected joints. `se_human_runtime_ik_error` reports the final endpoint residual in metres.

```c
int handIk = se_human_runtime_add_two_bone_ik(
    human, "UpperArm_L", "LowerArm_L", "Hand_L",
    handTargetModelSpace, (Vector3){0, 0, 1}, 1.0f);
// Move the target as gameplay changes it.
se_human_runtime_set_two_bone_ik_target(
    human, (unsigned)handIk, handTargetModelSpace, (Vector3){0, 0, 1}, 1.0f);
se_human_runtime_update(human, dt); // samples animation, solves IK, uploads skin pose
```

Use exact names from `se_human_runtime_joint_name`. IK adjusts bone rotations after animation and additive layers, before skin upload. It does not solve end-effector orientation or joint limits, and target/pole coordinates do not include the entity's world transform.

The current two-bone solver is a basic prototype. On the bundled Cesium rig, the automated reachable-target check measured 0.0795 model units of endpoint error. Validate reach and pole behavior on the target rig before relying on precise hand or foot placement; tighter endpoint accuracy and non-uniform-scale handling remain follow-up work.

## Phase 6: root motion into physics

Enable extraction with `se_human_runtime_set_root_motion`, then use `se_human_runtime_apply_root_motion` after animation update and before `WorldStep`. The helper composes the frame's extracted translation and rotation onto the entity transform. It accepts kinematic bodies so the physics backend sees the movement on its next sync.

```c
se_human_runtime_set_root_motion(human, "Hips");
se_human_runtime_update(human, dt);
se_human_runtime_apply_root_motion(human, world, characterBody); // KinematicBody
WorldStep(world, dt);
```

The helper consumes one frame's root delta. It rejects non-kinematic or invalid entities. Kinematic motion is applied as a transform update before the physics step; it does not perform a swept capsule/character-controller solve. For collision-safe movement against walls, pair it with a game-level cast/slide controller.

## Canonical human skeleton naming

`se/animation/human_skeleton.h` defines the engine's 53-joint target naming contract. Joint names are lowercase and case-sensitive, use `se_` prefix, and use `_l` / `_r` suffixes. Numbered spine and finger joints start at `01`. The canonical hierarchy is:

```text
se_root
└─ se_pelvis
   ├─ se_spine_01 → se_spine_02 → se_spine_03 → se_neck → se_head
   │  ├─ se_clavicle_l → se_upper_arm_l → se_lower_arm_l → se_hand_l → left fingers
   │  └─ se_clavicle_r → se_upper_arm_r → se_lower_arm_r → se_hand_r → right fingers
   ├─ se_thigh_l → se_calf_l → se_foot_l → se_toe_l
   └─ se_thigh_r → se_calf_r → se_foot_r → se_toe_r
```

Each hand has `thumb`, `index`, `middle`, `ring`, and `pinky` joints numbered `01` through `03`, for example `se_index_01_l`. Query names and parent IDs with `se_human_skeleton_joint_info`, or look up a canonical name with `se_human_skeleton_find_joint`.

This is a contract for how a model can be rigged and named. The engine does not generate a mesh, skin weights, or an armature from it. The retargeter still matches names only. If the target model uses these names, a source clip with the same names maps directly. Otherwise, pass explicit source-to-target name pairs:

```c
SERetargetOverride map[] = {
    { "mixamorig:Hips", "se_pelvis" },
    { "mixamorig:LeftArm", "se_upper_arm_l" },
    { "mixamorig:LeftForeArm", "se_lower_arm_l" },
    { "mixamorig:LeftHand", "se_hand_l" }
};
SEHumanReport report;
SEHumanRuntime *human = se_human_runtime_load_retargeted(
    "character_with_se_names.glb", "walk.glb", map,
    sizeof(map)/sizeof(map[0]), &report);
```

Overrides rename matches; they do not automatically map roles or repair different skeleton hierarchies. Mapping a joint with the wrong role can produce incorrect motion. Check `mappedJoints` and `unmappedJoints`, then inspect the result. `tests/human_skeleton_test.c` verifies that all canonical names are unique and the hierarchy is valid.

## Load separate files

Use `SERetargetOverride` only for differing joint names. Exact names map automatically. Create and use the runtime after `R3D_Init`:

```c
SERetargetOverride map[] = {
    { "mixamorig:Hips", "Hips" },
    { "mixamorig:LeftArm", "upperarm_l" }
};
SEHumanReport report;
SEHumanRuntime *human = se_human_runtime_load_retargeted(
    "assets/character.glb", "assets/walk_run.glb", map, 2, &report);
if (!human) printf("retarget error: %s\n", report.message);
else {
    printf("mapped %u joints, skipped %u\n", report.mappedJoints, report.unmappedJoints);
    se_human_runtime_play(human, 0, true, 1.0f);
}
```

Update and draw inside the usual R3D frame:

```c
se_human_runtime_update(human, GetFrameTime());
se_human_runtime_draw(human, transform);
```

`se_human_runtime_load(path, report)` remains as a same-file shorthand. Both assets must contain a skeleton. R3D/Assimp reads GLB and FBX; the target model needs a skinned mesh, while the separate animation source needs its source skeleton and clips. Unmapped source channels are skipped and target-only joints remain at bind pose. Overrides take precedence over automatic name matching.

Run the bundled separate-file test with `scripts/test.bat --no-pause`. The fixtures `cesium_target.glb` and `cesium_clip_source.glb` are separate copies of the same rig, so the test checks separate-asset loading and playback, not a different-axis retarget profile. The runner supports separate assets too:

```bat
scripts\run_glb_animation.bat "C:\assets\character.glb" "C:\assets\mixamo_walk.glb" 0
```

## Retargeting limits

This phase uses exact joint-name matching plus explicit source-to-target overrides and local bind-pose translation/rotation/scale compensation. It does not infer semantic humanoid roles, convert arbitrary coordinate conventions, retarget root motion, or guarantee good results across very different proportions or rigs. Inspect `mappedJoints` and `unmappedJoints`, and test the resulting pose. A full humanoid profile and motion validation are later work.

## Object animation

`se/animation/object.h` supports time-ordered transform keys with linear interpolation, play/pause, seek, speed, and looping. The caller applies the returned transform to an entity or model.

## Still planned

Morph/facial animation is not implemented yet. Blend spaces are currently 1D; 2D locomotion spaces and automatic state completion transitions remain future work.
