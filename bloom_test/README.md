# Bloom test scene

Run `run_bloom_test.bat`. The scene starts with bloom off and provides four bright emissive spheres and colored light bars against a dark floor.

- `B`: toggle bloom
- `T`: cycle Mix, Additive, Screen
- `+` / `-`: adjust strength
- `[` / `]`: adjust threshold
- `Q` / `E`: adjust bloom spread
- Arrow keys: orbit the view
- `A`: animate threshold and strength for artifact spotting
- `R`: reset settings
- `P`: save `bloom_test_capture.png`

The engine project used for compilation is the parent folder (`v5_14 - Copy`). The script calls its existing `scripts/build_game.bat` and outputs this test's executable beside the source.
