#ifndef SE_RENDER_H
#define SE_RENDER_H
#include "se/world.h"

typedef struct Renderer Renderer;
typedef unsigned int SETexture;
typedef unsigned int RenderModel;
typedef uint32_t SESurfaceShader;
typedef uint32_t SEScreenShader;
typedef uint32_t SEEnvironment;
typedef uint32_t SEMaterial;
typedef uint32_t SELight;
typedef uint32_t SEProbe;
typedef struct {
    bool ok;
    char message[256];
} RenderReport;
typedef enum {
    RENDER_SHADER_FLOAT, RENDER_SHADER_INT, RENDER_SHADER_BOOL,
    RENDER_SHADER_VECTOR2, RENDER_SHADER_VECTOR3, RENDER_SHADER_VECTOR4,
    RENDER_SHADER_COLOR, RENDER_SHADER_TEXTURE
} RenderShaderPropertyType;
typedef struct {
    char name[64];
    char label[96];
    RenderShaderPropertyType type;
    Vector4 defaultValue;
    Vector4 minimum, maximum;
    bool hasRange;
} RenderShaderProperty;
typedef struct {
    const char *backend;
    bool customSurfaceShaders,screenShaders,shadows,ssao,bloom,ibl,instancing;
    unsigned maxSceneLights,maxLightsPerMesh,maxScreenShadersPerStage;
    bool screenSpaceReflections,directionalShadowCascades;
} RenderCapabilities;
typedef enum { RENDER_QUALITY_LOW,RENDER_QUALITY_BALANCED,RENDER_QUALITY_HIGH } RenderQuality;
typedef enum { RENDER_TONEMAP_LINEAR,RENDER_TONEMAP_REINHARD,RENDER_TONEMAP_FILMIC,RENDER_TONEMAP_ACES,RENDER_TONEMAP_AGX } RenderTonemap;
typedef enum { RENDER_BLOOM_MIX,RENDER_BLOOM_ADDITIVE,RENDER_BLOOM_SCREEN } RenderBloomMode;
typedef enum { RENDER_SCREEN_STAGE_SCENE,RENDER_SCREEN_STAGE_POST,RENDER_SCREEN_STAGE_OUTPUT,RENDER_SCREEN_STAGE_FINAL } RenderScreenStage;
typedef struct {
    RenderQuality quality;
    float resolutionScale;
    bool lighting,shadows,ssao,bloom,ibl;
    unsigned shadowResolution;
    float shadowDepthBias,shadowSlopeBias,shadowSoftness,shadowOpacity,shadowDistance;
    unsigned shadowCascadeCount;
    float shadowCascadeSplit;
    int ssaoSampleCount;
    float ssaoRadius,ssaoBias,ssaoIntensity,ssaoPower;
    RenderTonemap tonemap;
    float exposure,tonemapWhite;
    bool autoExposure;
    float autoExposureMinEV,autoExposureMaxEV,exposureCompensation,adaptationToBright,adaptationToDark;
    RenderBloomMode bloomMode;
    float bloomThreshold,bloomSoftThreshold,bloomIntensity,bloomLevels,bloomFilterRadius;
    bool ssr;
    int ssrMaxRaySteps,ssrBinarySteps;
    float ssrStepSize,ssrThickness,ssrMaxDistance,ssrEdgeFade;
} RenderSettings;
typedef struct {
    unsigned activeLights,culledLights,lightOverflow,activeShadowMaps;
    unsigned liveSurfaceShaders,liveScreenShaders,activeScreenShaders,liveMaterials,liveTextures,liveModels,liveGlbAssets,shaderCompileFailures;
    unsigned liveEnvironmentMaps,activeProbes;
} RenderDiagnostics;
typedef struct {
    Color color;
    float roughness, metallic, emission;
    SETexture texture, normalTexture, occlusionTexture;
    SESurfaceShader shader;
    SETexture emissionTexture;
    float normalScale;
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
RenderCapabilities RenderGetCapabilities(Renderer *r);
RenderDiagnostics RenderGetDiagnostics(Renderer *r);
RenderSettings RenderSettingsDefaults(void);
RenderSettings RenderGetSettings(Renderer *r);
/* Returns false and leaves settings unchanged when a requested feature is unsupported. */
bool RenderSetSettings(Renderer *r,RenderSettings settings);
Renderer *RenderCreate(RenderConfig config); /* after InitWindow */
void RenderDestroy(Renderer *r);
/* Begin/End own the 3D pass. Call between BeginDrawing and EndDrawing. */
void RenderBegin(Renderer *r,Camera3D camera);
/* Begin a 3D pass clipped and rendered into a window-space rectangle. */
void RenderBeginViewport(Renderer *r,Camera3D camera,Rectangle viewport);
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
/* Materials are renderer-owned reusable handles. Release all materials and shaders before the renderer. */
SEMaterial RenderMaterialCreate(Renderer *r,MaterialSpec spec);
SEMaterial RenderMaterialClone(Renderer *r,SEMaterial source);
bool RenderMaterialRelease(Renderer *r,SEMaterial material);
bool RenderMaterialSetSpec(Renderer *r,SEMaterial material,MaterialSpec spec);
bool RenderMaterialGetSpec(Renderer *r,SEMaterial material,MaterialSpec *out);
bool RenderMaterialSetShader(Renderer *r,SEMaterial material,SESurfaceShader shader);
bool RenderMaterialSetFloat(Renderer *r,SEMaterial material,const char *name,float value);
bool RenderMaterialSetInt(Renderer *r,SEMaterial material,const char *name,int value);
bool RenderMaterialSetVector2(Renderer *r,SEMaterial material,const char *name,Vector2 value);
bool RenderMaterialSetVector3(Renderer *r,SEMaterial material,const char *name,Vector3 value);
bool RenderMaterialSetVector4(Renderer *r,SEMaterial material,const char *name,Vector4 value);
bool RenderMaterialSetTexture(Renderer *r,SEMaterial material,const char *name,SETexture texture);
bool RenderMaterialSave(Renderer *r,SEMaterial material,const char *path,char *error,size_t capacity);
SEMaterial RenderMaterialLoad(Renderer *r,const char *path,char *error,size_t capacity);
SESurfaceShader RenderLoadSurfaceShader(Renderer *r,const char *path,RenderReport *report);
bool RenderReleaseSurfaceShader(Renderer *r,SESurfaceShader shader);
/* Optional metadata is read from <shader path>.seprops. Missing metadata is valid. */
unsigned RenderSurfaceShaderPropertyCount(Renderer *r,SESurfaceShader shader);
bool RenderSurfaceShaderPropertyGet(Renderer *r,SESurfaceShader shader,unsigned index,RenderShaderProperty *out);
/* Compile first and replace atomically; failure leaves the current shader and materials active. */
bool RenderReloadSurfaceShader(Renderer *r,SESurfaceShader shader,RenderReport *report);
/* Screen passes execute in ascending order within each R3D stage; lower order is earlier. */
SEScreenShader RenderLoadScreenShader(Renderer *r,const char *path,RenderScreenStage stage,int order,RenderReport *report);
bool RenderScreenShaderSetEnabled(Renderer *r,SEScreenShader shader,bool enabled);
bool RenderScreenShaderSetOrder(Renderer *r,SEScreenShader shader,int order);
bool RenderScreenShaderSetStage(Renderer *r,SEScreenShader shader,RenderScreenStage stage);
bool RenderScreenShaderSetFloat(Renderer *r,SEScreenShader shader,const char *name,float value);
bool RenderScreenShaderSetInt(Renderer *r,SEScreenShader shader,const char *name,int value);
bool RenderScreenShaderSetVector2(Renderer *r,SEScreenShader shader,const char *name,Vector2 value);
bool RenderScreenShaderSetVector3(Renderer *r,SEScreenShader shader,const char *name,Vector3 value);
bool RenderScreenShaderSetVector4(Renderer *r,SEScreenShader shader,const char *name,Vector4 value);
bool RenderScreenShaderSetTexture(Renderer *r,SEScreenShader shader,const char *name,SETexture texture);
bool RenderScreenShaderRelease(Renderer *r,SEScreenShader shader);
/* sourcePath is a panorama/cubemap image; cachePath may name a .seibl precomputed cache. */
SEEnvironment RenderLoadEnvironment(Renderer *r,const char *sourcePath,const char *cachePath,RenderReport *report);
bool RenderSetEnvironment(Renderer *r,SEEnvironment environment,float intensity,float rotationRadians);
bool RenderSaveEnvironmentCache(Renderer *r,SEEnvironment environment,const char *path,RenderReport *report);
bool RenderReleaseEnvironment(Renderer *r,SEEnvironment environment);
/* Probes default to static, no shadow capture. Refresh schedules one capture at the next RenderEnd. */
SEProbe RenderProbeCreate(Renderer *r,Vector3 position,float range,bool illumination,bool reflections);
bool RenderProbeSetActive(Renderer *r,SEProbe probe,bool active);
bool RenderProbeSetPosition(Renderer *r,SEProbe probe,Vector3 position);
bool RenderProbeSetRange(Renderer *r,SEProbe probe,float range);
bool RenderProbeSetFalloff(Renderer *r,SEProbe probe,float falloff);
bool RenderProbeSetShadows(Renderer *r,SEProbe probe,bool enabled);
bool RenderProbeSetDynamic(Renderer *r,SEProbe probe,bool enabled);
bool RenderProbeRefresh(Renderer *r,SEProbe probe);
bool RenderProbeRelease(Renderer *r,SEProbe probe);
void RenderBindMaterialInstance(Renderer *r,World *w,Entity e,SEMaterial material);
void RenderModelDrawMaterial(Renderer *r,RenderModel model,SETransform transform,SEMaterial material);
void RenderDrawGLBMaterial(Renderer *r,unsigned int asset,SETransform transform,SEMaterial material);
/* Override only primitives using a specified GLB material index; cached asset materials stay unchanged. */
bool RenderDrawGLBMaterialSlot(Renderer *r,unsigned int asset,unsigned materialIndex,SETransform transform,SEMaterial material);
bool RenderDrawGLBWithMaterialSlotOverride(Renderer *r,unsigned int asset,unsigned materialIndex,SETransform transform,SEMaterial material);
/* Override one draw-instance index in the imported scene; index order is GLB scene traversal order. */
bool RenderDrawGLBPrimitiveMaterial(Renderer *r,unsigned int asset,unsigned primitiveIndex,SETransform transform,SEMaterial material);
bool RenderDrawGLBWithPrimitiveOverride(Renderer *r,unsigned int asset,unsigned primitiveIndex,SETransform transform,SEMaterial material);
/* Applies raylib filter/wrap settings to renderer or borrowed GLB texture handles. */
bool RenderTextureSetSampling(Renderer *r,SETexture texture,TextureFilter filter,TextureWrap wrap);
/* Dynamic scene lights; R3D's current default shader evaluates at most 8 local lights per mesh. */
SELight RenderLightCreate(Renderer *r,bool spot,LocalLightSpec spec,int priority);
bool RenderLightUpdate(Renderer *r,SELight light,LocalLightSpec spec,int priority);
bool RenderLightSetEnabled(Renderer *r,SELight light,bool enabled);
bool RenderLightRelease(Renderer *r,SELight light);
#endif

