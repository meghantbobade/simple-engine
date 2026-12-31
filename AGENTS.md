# V5.15 project guide

Keep this version self-contained; earlier version folders are preserved. Public C headers live in include/se. Keep the C runtime independent of Node.js. Run scripts/test.bat --no-pause after engine changes. Box3D is pinned under vendor/box3d-0.1.0. Keep the legacy physics backend working. Extended colliders and joints must return 0 on legacy. Preserve compatibility with scene files that lack newer optional sections. Keep headless physics regression tests in tests/physics_quality.c and document coverage limits in docs/PHYSICS_QUALITY.md.

The R3D backend builds with pinned vendored Assimp for GLB/FBX model animation and retargeting.
Use a no-space SUBST drive automatically when the workspace path contains spaces.
Read docs/ANIMATION.md and docs/AGENT_GUIDE.md for animation limits and API usage.
Prefer public headers in game code. Keep changes focused and preserve the
se/engine.h umbrella header and existing API signatures.
Phase 3 adds up to 8 additive clip layers with 256-bone joint masks; document their reference-pose behavior and limits.
Animation Phase 5 provides up to 8 model-space two-bone IK chains. Animation Phase 6 root motion composes extracted deltas onto kinematic physics entities before WorldStep.
The canonical human skeleton in se/animation/human_skeleton.h is a name and hierarchy contract for target assets. It does not create a rig or mesh; keep retargeting name-based and preserve the existing runtime API.
The human animation showcase is examples/animation_engine_showcase.c; its --test mode is part of scripts/test.bat. Keep imported demo assets and license/source notes under assets/animation/showcase and docs/ANIMATION_SHOWCASE.md.
The se/engine.h umbrella includes object animation APIs. Scene loaders may report errors through scene.load_with_error; non-dynamic body mass is ignored. Character controllers expose center-origin and feet-origin creation/query helpers.
Renderer materials, surface shaders, dynamic point/spot light handles, capabilities, settings and diagnostics are declared in include/se/render.h. R3D-specific behavior and current light limits are documented in docs/RENDERING_API.md; keep raylib fallback capabilities explicit.
Phase 4 adds global IBL environments with optional `.seibl` precomputed caches and static/manual/dynamic local probes. Environment sources are panorama or cubemap images; R3D-only IBL/probe calls fail explicitly on raylib. See docs/RENDERING_API.md and examples/ibl_probe_showcase.c.
Scene/object inspection lives in include/se/inspect.h and src/inspect.c; agent calls live in include/se/agent.h and src/agent.c. Keep JSON, create/edit, and image snapshot behavior covered by tests/inspect_test.c and examples/se_editor.c --test. The persistent build runner lives in examples/se_editor.c and launches games as separate processes; keep unique output paths so running Windows executables are never overwritten.


Rendering Phase 5 exposes R3D tone mapping, exposure, bloom, and ordered screen shader stages through the renderer API. Screen stages and limits are documented in docs/RENDERING_API.md; defaults must stay opt-in and preserve the linear baseline.
