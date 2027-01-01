# Animation upgrades in v5.18

This version adds retarget profiles, phase-synchronized blend playback, reusable graph files, physics-probed foot planting, surface-normal foot orientation, and capsule-cast root-motion movement.

## Retarget profiles

`se_human_runtime_load_with_profile()` accepts a profile with explicit source/target joint names, per-joint translation multipliers and quaternion axis corrections, optional root and pelvis translation scales, and an optional root orientation correction. Exact-name matching remains the default for joints not listed in the profile.

```c
SERetargetJointMap joints[] = {
    { "mixamorig:LeftArm", "se_upper_arm_l", {1,1,1}, {0,0,0,1} },
    { "mixamorig:LeftForeArm", "se_lower_arm_l", {1,1,1}, {0,0,0,1} }
};
SERetargetProfile profile = {
    .joints = joints, .jointCount = 2,
    .sourceRoot = "mixamorig:Hips", .sourcePelvis = "mixamorig:Hips",
    .rootTranslationScale = 1.0f, .pelvisTranslationScale = 1.0f,
    .rootOrientation = {0,0,0,1}
};
SEHumanReport report;
SEHumanRuntime *human = se_human_runtime_load_with_profile(
    "character.glb", "animations.glb", &profile, &report);
```

`duplicateTargetMappings` counts multiple source joints assigned to one target joint. `suspiciousMappings` counts profile mappings with recognizable role mismatches (such as pelvis-to-arm) or left/right mismatches. Review those mappings in the preview rather than treating the count as an automatic failure. `mappedJoints` and `unmappedJoints` retain their earlier meanings.

## Phase synchronization and graph files

Use `se_human_runtime_blend1d_sync()` or `se_human_runtime_blend2d_sync()` for cyclic clips. Their speed argument is cycles per second; participating clips advance at the same normalized phase based on each clip's duration. This fixes duration mismatch, but does not infer semantic left-foot/right-foot phase offsets from authored mocap. Clips should still share a compatible gait start pose and root-motion convention.

Graph states can opt into the same behavior with `se_human_graph_set_state_phase_sync()`. `se_human_graph_save()` and `se_human_graph_load()` persist parameters, clip/blend states, phase-sync settings, transitions, and the current active state. The versioned `.graph` format uses UTF-8 names without spaces; graph assets should be regenerated if the format version changes.

One-shot clips continue to use the graph's clip-state crossfade. Blend-space state switches currently select their new blend node immediately; use a clip state as a transition state when a blend-space-to-action transition needs an authored intermediate.

## Terrain-aware foot planting and root motion

`se_human_runtime_update_foot_locks_world()` probes down through the physics backend, stores the hit point and surface normal, and drives the existing IK target. Pass the character body entity so its own capsule is excluded from the probe. While planted, the end-joint local up axis is aligned to the surface normal. This is useful for slopes and small height changes. The normal is available through `se_human_runtime_foot_lock_surface_normal()`.

`se_human_runtime_apply_root_motion_capsule()` sweeps the character capsule through the frame's root delta, stops at the first obstacle, projects the remainder onto the contact plane, and tries one slide cast. Pass the capsule dimensions and center offset that match the character controller. The query ignores that entity itself. It does not replace a full stair-step controller or solve multi-contact corners in one frame.

## Preview and CC0 clips

Run `scripts\retarget_validation.bat` to open the mannequin preview. Keys 1, 2, and 3 switch between walk, jog/run, and jump take-off. `scripts\retarget_validation.bat --smoke` checks profile loading, synchronized blend setup, graph save/load, IK orientation, a physics-probed foot lock, and capsule root-motion application, then exits.

The source clips are from the KinemIQ Free Animation Pack, licensed CC0 1.0. Animation-only source GLBs have no skin, so `scripts\\merge_animation_glbs.py` combines their channels by exact joint name with the skinned mannequin into `assets/animation/external_cc0/Retarget_Validation.glb`. The source files and the author's license notes remain in `assets/animation/external_cc0/`.
