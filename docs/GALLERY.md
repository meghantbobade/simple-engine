# Rendering gallery

![R3D gallery on Intel HD Graphics 620](images/r3d_gallery.png)

Run `scripts/render_gallery.bat` from V3.7. The center displays the bundled Khronos Water Bottle GLB. The right shelves compare roughness and metallic response. The left panels compare texture and normal-map shading. The scene uses a directional light, two colored point lights and a spotlight. Emissive trim appears bright and does not illuminate nearby surfaces.

| Input | Action |
|---|---|
| 1 / 2 / 3 / 4 | Overview / bottle / materials / texture panels |
| Right mouse drag or arrows | Orbit |
| Mouse wheel | Zoom |
| WASD | Pan |
| P / K | Toggle point lights / spotlight |
| F / L | Toggle fog / direct lighting |
| T | Animate sun direction |
| Q | Switch window size |
| I | Toggle R3D instancing |
| H | Toggle labels and controls |
| Esc | Close |

The screenshot was captured on the local Intel HD Graphics 620. Live FPS depends on the scene and window size. The HUD counts render requests and engine culls.

The original model and credits are in `assets/source/`. To regenerate the optimized model, install Python and Pillow, then run `python scripts/prepare_water_bottle.py` from V3.7.
