# Human animation assets

`cesium_man.glb` is the CesiumMan animated glTF sample from the [Khronos glTF Sample Assets repository](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CesiumMan). It contains one skin and one animation and is used by `tests/animation_test.c`. Follow the attribution and license included with the upstream sample (CC BY 4.0).

`cesium_target.glb` and `cesium_clip_source.glb` are separate test copies used by `tests/retarget_test.c` to validate two-file loading. They share the same rig, so they validate the plumbing and name map, not cross-rig motion quality.

`casual_walker.glb` is the pinned v1 LOD0 download from [tevy's Casual Walker](https://tevy.dev/models/casual-walker), dedicated CC0 1.0. Its JSON references a second buffer that is not included in the GLB binary chunk, so the conforming loader rejects it. It is retained as an import edge-case example and is not used in automated tests.
