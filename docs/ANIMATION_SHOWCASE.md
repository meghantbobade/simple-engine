# Human animation showcase

Build and launch the interactive test from the version folder:

```bat
scripts\animation_engine_showcase.bat
```

The scene places six humans side by side. Each actor is assigned one animation feature:

1. **Clip playback:** looping walk clip.
2. **Separate-file retarget:** suit model with clips loaded from a different GLB file. The two Quaternius assets use the same rig naming, so this demonstrates separate-asset name mapping, not cross-proportion retargeting.
3. **State graph and 1D blend:** idle transitions into a walk/run blend controlled by a `speed` float.
4. **Additive layer:** punch clip layered over idle and masked to the upper body.
5. **Two-bone IK:** moving target for the left arm chain.
6. **Root motion:** run clip drives a kinematic physics entity.

Controls: Up/Down changes graph speed, plus/minus changes additive weight, Left/Right moves the IK target, and Escape closes the window.

The test runner also performs a setup check without showing a window:

```bat
build\bin\r3d\animation_engine_showcase.exe --test
```

The three GLB files in `assets/animation/showcase/` come from the engine-ready GLB tier of the Quaternius Animated Men Pack conversion on Hugging Face. The pack is marked CC0 on [Quaternius' official page](https://quaternius.com/packs/animatedmen.html). The downloaded GLBs already have embedded geometry, textures, skeletons, and animation clips. They are not passed through `prepare_model.bat`, since that tool bakes the default skin pose and is intended for the static model rendering path.

Files:

- `quaternius_casual.glb`
- `quaternius_suit.glb`
- `quaternius_longsleeve.glb`

Asset source: [Quaternius Animated Men Pack](https://quaternius.com/packs/animatedmen.html), [engine-ready GLB conversion](https://huggingface.co/datasets/codepawl/quaternius-glb).
