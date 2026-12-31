# Animation showcase assets

The three GLB files in this folder are Quaternius Animated Men Pack characters, downloaded from the engine-ready GLB conversion dataset. The source pack is marked CC0 on Quaternius' official asset page.

- Casual: `quaternius_casual.glb`
- Suit: `quaternius_suit.glb`
- Long sleeves: `quaternius_longsleeve.glb`

Sources:

- https://quaternius.com/packs/animatedmen.html
- https://huggingface.co/datasets/codepawl/quaternius-glb

The GLBs were downloaded as standard embedded-buffer GLB files and used without modification. `scripts/prepare_model.bat` was intentionally not run because it bakes skin/morph pose data for static rendering and can remove the animated rig behavior this showcase tests.
