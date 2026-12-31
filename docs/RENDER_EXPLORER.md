# Rendering Explorer

`examples/render_explorer.c` is a visible test scene for the R3D renderer and character controller. Run `scripts/run_render_explorer.bat`; it builds the viewer and opens the maximized scene window. Run `scripts/run_render_explorer.bat --capture` to save a three-frame test image to `build/render_explorer_capture.png` and exit.

## Controls

- **WASD** move; **mouse** look.
- **Space** jump; **left Shift** sprint.
- **1** toggle directional sun shadows.
- **2** toggle SSAO.
- **F** toggle the player flashlight.
- **Tab** release or recapture the mouse.
- **H** hide or show the HUD.
- **F12** save `build/render_explorer_capture.png`.
- **Esc** exit.

The character controller uses the engine capsule and collides with the floor, steps, walls, columns, and crates. The scene includes pushable physics crates, R3D rendered geometry, and imported GLB props. The HUD displays whether shadows and SSAO are active and the current shadow map size.

This exercises the available single directional shadow map and SSAO. Cascaded sun shadows are not implemented yet. For screenshots, use F12 while the scene is running.
