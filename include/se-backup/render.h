#ifndef SE_RENDER_H
#define SE_RENDER_H
#include "se/engine.h"

typedef struct Renderer Renderer;
typedef unsigned int SETexture;
typedef unsigned int RenderModel;
typedef struct {
    Color color;
    float roughness, metallic, emission;
    SETexture texture, normalTexture, occlusionTexture;
} MaterialSpec;
typedef struct {
    Vector3 direction;
    Color color;
    float intensity;
} SunSpec;
typedef struct {
    Vector3 position, direction;
    Color color;
    float intensity, range, innerAngle, outerAngle;
} LocalLightSpec;
typedef struct {
    float maxDistance;
    bool frustumCulling, lighting;
} RenderConfig;
typedef struct { int submitted, culled, drawCalls; } RenderStats;

RenderConfig RenderDefaults(void);
Renderer *RenderCreate(RenderConfig config); /* after InitWindow */
void RenderDestroy(Renderer *r);
/* Begin/End own the 3D pass. Call between BeginDrawing and EndDrawing. */
void RenderBegin(Renderer *r,Camera3D camera);
void RenderEnd(Renderer *r);
const char *RenderBackendName(void);
void RenderBackground(Renderer *r,Color color);
void RenderSetInstancing(Renderer *r,bool enabled);
bool RenderSupportsInstancing(void);
void RenderConfigure(Renderer *r,RenderConfig config);
void RenderWorld(Renderer *r,World *w,Camera3D camera); /* inside RenderBegin/RenderEnd */
RenderStats RenderGetStats(Renderer *r);
void RenderBindMaterial(Renderer *r,World *w,Entity e,MaterialSpec material);
void RenderUnbindMaterial(Renderer *r,Entity e);
void RenderModelDraw(Renderer *r,RenderModel model,SETransform transform,MaterialSpec material);
SETexture RenderLoadTexture(Renderer *r,const char *path);
RenderModel RenderLoadModel(Renderer *r,const char *path);
void RenderSun(Renderer *r,SunSpec sun);
void RenderAmbient(Renderer *r,Color color,float intensity);
void RenderPoint(Renderer *r,int slot,LocalLightSpec light);
void RenderSpot(Renderer *r,int slot,LocalLightSpec light);
void RenderLightOff(Renderer *r,int slot);
void RenderFog(Renderer *r,Color color,float start,float end);
void RenderFogOff(Renderer *r);
MaterialSpec MaterialDefault(Color color);
MaterialSpec MaterialMetal(Color color);
MaterialSpec MaterialMatte(Color color);
#endif

