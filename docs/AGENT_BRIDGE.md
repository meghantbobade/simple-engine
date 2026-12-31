# AI agent bridge

The agent interface is a C API called by code inside the same game process.
It reads and changes the live `World`; it does not automate mouse clicks or
depend on a human editor window. Include `se/engine.h`.

```c
SESceneInfo summary;
unsigned count=SEInspectScene(world,NULL,0,&summary);

/* Ask for exact structured state, sized first so the JSON is never clipped. */
size_t bytes=SEAgentSceneJson(world,NULL,0);
char *json=malloc(bytes+1);
if(json) {
    SEAgentSceneJson(world,json,bytes+1);
    agent_send_observation(json); /* replace with your agent transport */
    free(json);
}

SEObjectInfo object;
if(SEAgentInspect(world,"Player",&object)) {
    object.localTransform.position.x += 1.0f;
    SEAgentSetTransform(world,"Player",object.localTransform);
}
```

Available calls:

- `SEAgentSceneJson` and `SEAgentInspectJson` return machine-readable JSON.
- `SEInspectScene` and `SEAgentInspect` return typed snapshots, including
  transforms, physics state, colliders, hierarchy, and component names.
- `SEAgentFind`, `SEAgentCreate`, `SEAgentSetTransform`, `SEAgentSetVisible`,
  and `SEAgentDestroy` address objects by stable scene name.
- `SEAgentSaveScene` saves the current scene.
- `SEAgentCaptureScreenshot(path)` captures the current rendered window as a
  PNG. Call it after rendering and before `EndDrawing`; the image includes the
  whole application window, including any editor UI drawn in that frame.

Call these functions from the game's update/tool callback so the agent sees the
same world that is being rendered and simulated. The facade does not launch an
agent process or define a transport; connect it to the agent runtime your game
uses. Object names must be unique if the agent addresses objects by name.

Example frame order for visual observation:

```c
BeginDrawing();
ClearBackground(BLACK);
RenderBegin(renderer,camera);
RenderWorld(renderer,world,camera);
RenderEnd(renderer);
SEAgentCaptureScreenshot("agent_observation.png");
EndDrawing();
```

`examples/se_editor.c` is the persistent build runner. It watches and launches
the agent-authored game source, but it does not yet provide a transport for
calling the scene bridge across processes. The bridge test is part of
`scripts/test.bat`.
