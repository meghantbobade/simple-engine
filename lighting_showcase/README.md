# Lighting Study

Run `run_lighting_showcase.bat` from Explorer or a terminal. The batch file builds against the current engine, then opens a maximized renderer scene.

It shows the R3D renderer's current high-end path: two-cascade sun shadows, SSAO, generated studio IBL, screen-space reflections, ACES tone mapping, several local point/spot lights, and metal/ceramic materials with different roughness. Bloom starts off; turn it on to compare.

Controls:

- WASD + mouse: explore
- Tab: release or recapture the mouse
- T: sun shadows
- A: SSAO
- B: bloom
- R: screen-space reflections
- 1 / 2 / 3: ACES / AgX / Filmic tone mapping
- Escape: close

The studio panorama and precomputed IBL cache are generated under `build/` the first time it runs.
