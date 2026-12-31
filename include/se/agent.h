#ifndef SE_AGENT_H
#define SE_AGENT_H

#include "se/inspect.h"
#include "se/scene.h"

/* Small, stable C bridge for an AI/tool host running inside the game process. */
Entity SEAgentFind(World *world,const char *name);
bool SEAgentInspect(World *world,const char *name,SEObjectInfo *out);
size_t SEAgentInspectJson(World *world,const char *name,char *out,size_t capacity);
size_t SEAgentSceneJson(World *world,char *out,size_t capacity);
Entity SEAgentCreate(World *world,Shape shape,const char *name,SETransform transform,
                     Color color,BodySpec body);
bool SEAgentSetTransform(World *world,const char *name,SETransform localTransform);
bool SEAgentSetVisible(World *world,const char *name,bool visible);
bool SEAgentDestroy(World *world,const char *name);
bool SEAgentSaveScene(World *world,const char *path);
/* Call after rendering, between BeginDrawing and EndDrawing. Writes a PNG. */
bool SEAgentCaptureScreenshot(const char *path);
/* Captures a window-space rectangle; coordinates are scaled to drawable pixels for DPI-aware crop. */
bool SEAgentCaptureViewportScreenshot(const char *path,Rectangle viewport);

#endif
