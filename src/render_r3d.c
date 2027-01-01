#include "se/asset.h"
#include "glb.h"
#include "internal.h"
#include <r3d/r3d.h>
#include <r3d/r3d_texture.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <limits.h>
#if defined(_WIN32)
#define Rectangle WinRectangle
#define CloseWindow WinCloseWindow
#define ShowCursor WinShowCursor
#include <windows.h>
#include <GL/gl.h>
#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#undef LoadImage
#endif

#define RES_CAP 32
#define SHADER_PROPERTY_CAP 32
#define MATERIAL_UNIFORM_CAP 32
typedef struct { Entity id; World *world; MaterialSpec mat; SEMaterial material; } Binding;
typedef struct { unsigned generation; R3D_SurfaceShader *shader; char path[512]; unsigned refs; RenderShaderProperty properties[SHADER_PROPERTY_CAP]; unsigned propertyCount; } SurfaceEntry;
typedef struct { unsigned generation; R3D_ScreenShader *shader; char path[512]; RenderScreenStage stage; int order; bool used,enabled; } ScreenEntry;
typedef enum { UNIFORM_FLOAT, UNIFORM_INT, UNIFORM_VEC2, UNIFORM_VEC3, UNIFORM_VEC4, UNIFORM_TEXTURE } UniformType;
typedef struct { char name[64]; UniformType type; Vector4 value; SETexture texture; char texturePath[512]; } MaterialUniform;
typedef struct { unsigned generation; MaterialSpec spec; R3D_SurfaceShader *alias; unsigned sourceShader; MaterialUniform uniforms[MATERIAL_UNIFORM_CAP]; unsigned uniformCount; bool used; } MaterialEntry;
typedef struct { unsigned generation; R3D_Light light; LocalLightSpec spec; int priority; bool used,enabled,spot; } LightEntry;
typedef struct { unsigned generation; R3D_Cubemap sky; R3D_AmbientMap ambient; char sourcePath[512]; bool used; } EnvironmentEntry;
typedef struct { unsigned generation; R3D_Probe probe; bool used,refreshPending; } ProbeEntry;
typedef struct { char path[256]; Texture2D color,data; } TextureEntry;
typedef struct { char path[256]; R3D_Mesh *meshes; int count; } ModelEntry;
typedef struct { R3D_Mesh mesh; Matrix node; R3D_Material material; unsigned materialIndex,primitiveIndex; } Instance;
typedef struct {
    char path[512]; unsigned refs; GLBReport report;
    R3D_Mesh *meshes; cgltf_primitive **keys; int meshCount;
    Instance *instances; int instanceCount;
    R3D_Material *materials; int materialCount;
    Texture2D images[64], colors[64], packed[256]; int imageCount;
} Asset;
struct Renderer {
    RenderConfig config; RenderSettings settings; R3D_Mesh shapes[4]; Binding bindings[CAP];
    TextureEntry textures[RES_CAP]; int textureCount;
    ModelEntry models[RES_CAP]; int modelCount;
    Asset *assets[16]; unsigned generation[16];
    R3D_Light sun, local[4]; bool localSpot[4], active;
    float sunPower; LocalLightSpec lights[4];
    int width,height; RenderStats stats;
    R3D_InstanceBuffer batches[CAP]; int batchCount,batchCursor; bool instancing;
    SurfaceEntry surface[32]; ScreenEntry screen[32]; MaterialEntry materials[128]; LightEntry dynamicLights[64];
    EnvironmentEntry environments[8]; ProbeEntry probes[8]; unsigned activeEnvironment;
    float environmentIntensity,environmentRotation;
    unsigned lightOverflow,frameLightOverflow,frameCulledLightPairs,shaderCompileFailures;
};
static Renderer *owner;
static Asset *FindAsset(Renderer *r,GLBAssetID id,int *slot);
static R3D_Material MakeMaterial(Renderer *r,MaterialSpec m);
static void ApplyDynamicLight(Renderer *r,LightEntry *e);
static const char *TexturePath(Renderer *r,SETexture texture);
static float Unit(float x) { return fmaxf(0,fminf(1,x)); }
/* R3D_LoadTextureFromImage consumes its Image, so keep our source intact. */
static Texture2D UploadImage(Image image,bool color) {
    return R3D_LoadTextureFromImage(ImageCopy(image),color);
}
static Matrix Pose(SETransform t) {
    return MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),
        MatrixRotateXYZ(Vector3Scale(t.rotation,DEG2RAD))),MatrixTranslate(t.position.x,t.position.y,t.position.z));
}
RenderConfig RenderDefaults(void) { return (RenderConfig){100,true,true}; }
RenderSettings RenderSettingsDefaults(void) {
    return (RenderSettings){.quality=RENDER_QUALITY_BALANCED,.resolutionScale=1.0f,.lighting=true,
        .shadows=false,.ssao=false,.bloom=false,.ibl=false,.shadowResolution=1024,
        .shadowDepthBias=0.0008f,.shadowSlopeBias=0.002f,.shadowSoftness=2.0f,
        .shadowOpacity=1.0f,.shadowDistance=80.0f,.shadowCascadeCount=2,.shadowCascadeSplit=0.25f,.ssaoSampleCount=8,.ssaoRadius=0.8f,
        .ssaoBias=0.03f,.ssaoIntensity=1.0f,.ssaoPower=1.0f,
        .tonemap=RENDER_TONEMAP_LINEAR,.exposure=1.0f,.tonemapWhite=1.0f,
        .autoExposure=false,.autoExposureMinEV=-1.0f,.autoExposureMaxEV=1.0f,
        .exposureCompensation=0.0f,.adaptationToBright=0.5f,.adaptationToDark=1.0f,
        .bloomMode=RENDER_BLOOM_SCREEN,.bloomThreshold=1.0f,.bloomSoftThreshold=0.5f,
        .bloomIntensity=0.05f,.bloomLevels=0.5f,.bloomFilterRadius=1.0f,
        .ssr=false,.ssrMaxRaySteps=32,.ssrBinarySteps=4,.ssrStepSize=0.125f,.ssrThickness=0.2f,.ssrMaxDistance=4.0f,.ssrEdgeFade=0.25f};
}
MaterialSpec MaterialDefault(Color c) { return (MaterialSpec){.color=c,.roughness=0.65f,.normalScale=1.0f}; }
MaterialSpec MaterialMetal(Color c) { return (MaterialSpec){.color=c,.roughness=0.28f,.metallic=1.0f,.normalScale=1.0f}; }
MaterialSpec MaterialMatte(Color c) { return (MaterialSpec){.color=c,.roughness=0.95f,.normalScale=1.0f}; }
const char *RenderBackendName(void) { return "R3D 0.10.0"; }
bool RenderSupportsInstancing(void) { return true; }
static uint32_t MakeHandle(unsigned slot,unsigned generation) { return (generation<<8)|(slot+1); }
static Texture2D Resolve(Renderer *r,SETexture id,bool color);
static unsigned HandleSlot(uint32_t h,unsigned count) { unsigned n=h&255u; return n&&n<=count?n-1:count; }
static SurfaceEntry *GetSurface(Renderer *r,SESurfaceShader h) {
    unsigned i=HandleSlot(h,32); return r&&i<32&&r->surface[i].shader&&r->surface[i].generation==(h>>8)?&r->surface[i]:NULL;
}
static ScreenEntry *GetScreen(Renderer *r,SEScreenShader h) {
    unsigned i=HandleSlot(h,32); return r&&i<32&&r->screen[i].used&&r->screen[i].generation==(h>>8)?&r->screen[i]:NULL;
}
#define SE_SCREEN_CHAIN_CAP 8
static bool ValidScreenStage(RenderScreenStage stage) { return stage>=RENDER_SCREEN_STAGE_SCENE&&stage<=RENDER_SCREEN_STAGE_FINAL; }
static unsigned ScreenStageCount(Renderer *r,RenderScreenStage stage,SEScreenShader omit) {
    unsigned count=0; for(unsigned i=0;i<32;i++) if(r->screen[i].used&&r->screen[i].enabled&&r->screen[i].stage==stage&&MakeHandle(i,r->screen[i].generation)!=omit)count++;
    return count;
}
static void RebuildScreenChain(Renderer *r,RenderScreenStage stage) {
    unsigned slots[SE_SCREEN_CHAIN_CAP],count=0;
    for(unsigned i=0;i<32;i++) if(r->screen[i].used&&r->screen[i].enabled&&r->screen[i].stage==stage) {
        if(count==SE_SCREEN_CHAIN_CAP)break;
        unsigned at=count++;
        while(at>0) { ScreenEntry *a=&r->screen[slots[at-1]],*b=&r->screen[i]; if(a->order<b->order||(a->order==b->order&&slots[at-1]<i))break; slots[at]=slots[at-1];at--; }
        slots[at]=i;
    }
    R3D_ScreenShader *chain[SE_SCREEN_CHAIN_CAP];
    for(unsigned i=0;i<count;i++)chain[i]=r->screen[slots[i]].shader;
    R3D_SetScreenShaderChain((R3D_ScreenShaderStage)stage,chain,(int)count);
}
static MaterialEntry *GetMaterial(Renderer *r,SEMaterial h) {
    unsigned i=HandleSlot(h,128); return r&&i<128&&r->materials[i].used&&r->materials[i].generation==(h>>8)?&r->materials[i]:NULL;
}
static LightEntry *GetLight(Renderer *r,SELight h) {
    unsigned i=HandleSlot(h,64); return r&&i<64&&r->dynamicLights[i].used&&r->dynamicLights[i].generation==(h>>8)?&r->dynamicLights[i]:NULL;
}
static EnvironmentEntry *GetEnvironment(Renderer *r,SEEnvironment h) {
    unsigned i=HandleSlot(h,8); return r&&i<8&&r->environments[i].used&&r->environments[i].generation==(h>>8)?&r->environments[i]:NULL;
}
static ProbeEntry *GetProbe(Renderer *r,SEProbe h) {
    unsigned i=HandleSlot(h,8); return r&&i<8&&r->probes[i].used&&r->probes[i].generation==(h>>8)?&r->probes[i]:NULL;
}
static void ApplyEnvironment(Renderer *r) {
    if(!r) return;
    R3D_Environment *env=R3D_GetEnvironment();
    EnvironmentEntry *entry=GetEnvironment(r,r->activeEnvironment);
    env->background.sky=entry?entry->sky:(R3D_Cubemap){0};
    env->background.rotation=(Quaternion){0,sinf(r->environmentRotation*0.5f),0,cosf(r->environmentRotation*0.5f)};
    env->ambient.map=(entry&&r->settings.ibl)?entry->ambient:(R3D_AmbientMap){0};
    env->ambient.energy=entry?r->environmentIntensity:env->ambient.energy;
}
static bool SupportsR3D(void) {
#if defined(_WIN32)
    typedef const GLubyte *(APIENTRY *GetStringIndex)(GLenum,GLuint);
    PROC address=wglGetProcAddress("glGetStringi");
    GetStringIndex getIndex=NULL;
    memcpy(&getIndex,&address,sizeof(getIndex));
    GLint major=0,minor=0,count=0;
    glGetIntegerv(0x821B,&major); glGetIntegerv(0x821C,&minor); glGetIntegerv(0x821D,&count);
    if(major<3 || (major==3 && minor<3) || !getIndex) return false;
    for(GLint i=0;i<count;i++) {
        const char *name=(const char *)getIndex(GL_EXTENSIONS,(GLuint)i);
        if(name && !strcmp(name,"GL_ARB_texture_cube_map_array")) return true;
    }
    /* Cube-map arrays are core in OpenGL 4.0. */
    return major>=4;
#else
    return true;
#endif
}
void RenderSetInstancing(Renderer *r,bool enabled) { if(r) r->instancing=enabled; }
void RenderBackground(Renderer *r,Color c) {
    if(r) { R3D_GetEnvironment()->background.color=c; R3D_GetEnvironment()->background.energy=1; }
}

static void UpdateLight(Renderer *r,int i) {
    LocalLightSpec s=r->lights[i];
    R3D_SetLightPosition(r->local[i],s.position);
    if(r->localSpot[i]) {
        R3D_SetLightDirection(r->local[i],Vector3LengthSqr(s.direction)>0?s.direction:(Vector3){0,-1,0});
        R3D_SetLightInnerCutOff(r->local[i],s.innerAngle);
        R3D_SetLightOuterCutOff(r->local[i],s.outerAngle);
    }
    R3D_SetLightColor(r->local[i],s.color);
    R3D_SetLightRange(r->local[i],fmaxf(0.01f,s.range));
    R3D_SetLightEnergy(r->local[i],fmaxf(0,s.intensity));
    R3D_SetLightActive(r->local[i],r->config.lighting && s.intensity>0 && s.range>0);
}
static void NewLocal(Renderer *r,int i,bool spot) {
    if(r->local[i]>=0) R3D_DestroyLight(r->local[i]);
    r->local[i]=R3D_CreateLight(spot?R3D_LIGHT_SPOT:R3D_LIGHT_OMNI);
    r->localSpot[i]=spot; R3D_DisableShadow(r->local[i]);
}
Renderer *RenderCreate(RenderConfig config) {
    if(owner || !IsWindowReady()) return NULL;
    if(!SupportsR3D()) {
        TraceLog(LOG_ERROR,"SE: R3D requires OpenGL 3.3 and cube-map arrays. Build with --raylib.");
        return NULL;
    }
    Renderer *r=calloc(1,sizeof(*r)); if(!r) return NULL;
    r->width=GetRenderWidth(); r->height=GetRenderHeight();
    if(!R3D_Init(r->width,r->height)) {
        TraceLog(LOG_ERROR,"SE: R3D initialization failed. Try the raylib backend build.");
        free(r); return NULL;
    }
    /* R3D's resolution is module-global; reset it for each renderer lifetime. */
    if(!R3D_SetDirectionalShadowMapResolution(1024)) {
        R3D_Close(); free(r); return NULL;
    }
    owner=r; r->config=config; r->settings=RenderSettingsDefaults(); r->settings.lighting=config.lighting; r->instancing=true; if(r->config.maxDistance<=0) r->config.maxDistance=100;
    R3D_SetAntiAliasingMode(R3D_ANTI_ALIASING_MODE_NONE);
    r->shapes[0]=R3D_GenMeshCube(1,1,1);
    r->shapes[1]=R3D_GenMeshSphere(0.5f,16,24);
    r->shapes[2]=R3D_GenMeshCylinder(0.5f,1,20);
    r->shapes[3]=R3D_GenMeshCapsule(0.25f,0.5f,12,20);
    r->sun=R3D_CreateLight(R3D_LIGHT_DIR); R3D_DisableShadow(r->sun);
    for(int i=0;i<4;i++) { r->local[i]=-1; NewLocal(r,i,false); UpdateLight(r,i); }
    RenderSun(r,(SunSpec){{-0.5f,-1,-0.4f},{255,240,215,255},2});
    RenderAmbient(r,(Color){190,210,235,255},0.35f);
    return r;
}
void RenderConfigure(Renderer *r,RenderConfig config) {
    if(!r) return;
    r->config=config; r->settings.lighting=config.lighting; if(r->config.maxDistance<=0) r->config.maxDistance=100;
    R3D_SetLightActive(r->sun,config.lighting && r->sunPower>0);
    for(int i=0;i<4;i++) UpdateLight(r,i);
}
RenderSettings RenderGetSettings(Renderer *r) { return r?r->settings:RenderSettingsDefaults(); }
bool RenderSetSettings(Renderer *r,RenderSettings s) {
    if(!r||s.quality<RENDER_QUALITY_LOW||s.quality>RENDER_QUALITY_HIGH||!isfinite(s.resolutionScale)||s.resolutionScale<0.5f||s.resolutionScale>1.0f||
       s.shadowResolution<256||s.shadowResolution>8192||(s.shadowResolution&(s.shadowResolution-1))!=0||
       !isfinite(s.shadowDepthBias)||s.shadowDepthBias<0||!isfinite(s.shadowSlopeBias)||s.shadowSlopeBias<0||
       !isfinite(s.shadowSoftness)||s.shadowSoftness<0||!isfinite(s.shadowOpacity)||s.shadowOpacity<0||s.shadowOpacity>1||
       !isfinite(s.shadowDistance)||s.shadowDistance<1||s.shadowDistance>10000||s.ssaoSampleCount<1||s.ssaoSampleCount>64||
       !isfinite(s.ssaoRadius)||s.ssaoRadius<=0||!isfinite(s.ssaoBias)||s.ssaoBias<0||
       !isfinite(s.ssaoIntensity)||s.ssaoIntensity<0||!isfinite(s.ssaoPower)||s.ssaoPower<=0||
       s.tonemap<RENDER_TONEMAP_LINEAR||s.tonemap>RENDER_TONEMAP_AGX||!isfinite(s.exposure)||s.exposure<0||
       !isfinite(s.tonemapWhite)||s.tonemapWhite<=0||!isfinite(s.autoExposureMinEV)||!isfinite(s.autoExposureMaxEV)||s.autoExposureMinEV>=s.autoExposureMaxEV||
       !isfinite(s.exposureCompensation)||!isfinite(s.adaptationToBright)||s.adaptationToBright<=0||!isfinite(s.adaptationToDark)||s.adaptationToDark<=0||
       s.bloomMode<RENDER_BLOOM_MIX||s.bloomMode>RENDER_BLOOM_SCREEN||!isfinite(s.bloomThreshold)||s.bloomThreshold<0||
       !isfinite(s.bloomSoftThreshold)||s.bloomSoftThreshold<0||s.bloomSoftThreshold>1||!isfinite(s.bloomIntensity)||s.bloomIntensity<0||
       !isfinite(s.bloomLevels)||s.bloomLevels<=0||s.bloomLevels>1||!isfinite(s.bloomFilterRadius)||s.bloomFilterRadius<=0||
       (s.shadowCascadeCount!=1&&s.shadowCascadeCount!=2)||!isfinite(s.shadowCascadeSplit)||s.shadowCascadeSplit<0.05f||s.shadowCascadeSplit>0.95f||
       s.ssrMaxRaySteps<4||s.ssrMaxRaySteps>256||s.ssrBinarySteps<0||s.ssrBinarySteps>16||!isfinite(s.ssrStepSize)||s.ssrStepSize<=0||
       !isfinite(s.ssrThickness)||s.ssrThickness<=0||!isfinite(s.ssrMaxDistance)||s.ssrMaxDistance<=0||!isfinite(s.ssrEdgeFade)||s.ssrEdgeFade<0||s.ssrEdgeFade>=1) return false;
    if(!R3D_SetDirectionalShadowMapResolution((int)s.shadowResolution)) return false;
    if(!R3D_SetDirectionalShadowCascades((int)s.shadowCascadeCount,s.shadowCascadeSplit)) return false;
    r->settings=s; r->config.lighting=s.lighting; ApplyEnvironment(r);
    R3D_SetAntiAliasingPreset(s.quality==RENDER_QUALITY_LOW?R3D_ANTI_ALIASING_PRESET_LOW:
        s.quality==RENDER_QUALITY_HIGH?R3D_ANTI_ALIASING_PRESET_HIGH:R3D_ANTI_ALIASING_PRESET_MEDIUM);
    if(s.shadows) {
        R3D_EnableShadow(r->sun);
        R3D_SetLightRange(r->sun,s.shadowDistance);
        R3D_SetShadowDepthBias(r->sun,s.shadowDepthBias);
        R3D_SetShadowSlopeBias(r->sun,s.shadowSlopeBias);
        R3D_SetShadowSoftness(r->sun,s.shadowSoftness);
        R3D_SetShadowOpacity(r->sun,s.shadowOpacity);
    } else R3D_DisableShadow(r->sun);
    R3D_Environment *env=R3D_GetEnvironment();
    env->ssao.enabled=s.ssao;
    env->ssao.sampleCount=s.ssaoSampleCount;
    env->ssao.radius=s.ssaoRadius;
    env->ssao.bias=s.ssaoBias;
    env->ssao.intensity=s.ssaoIntensity;
    env->ssao.power=s.ssaoPower;
    env->ssr.enabled=s.ssr;env->ssr.maxRaySteps=s.ssrMaxRaySteps;env->ssr.binarySteps=s.ssrBinarySteps;
    env->ssr.stepSize=s.ssrStepSize;env->ssr.thickness=s.ssrThickness;env->ssr.maxDistance=s.ssrMaxDistance;env->ssr.edgeFade=s.ssrEdgeFade;
    env->tonemap.mode=(R3D_Tonemap)s.tonemap;
    env->tonemap.exposure=s.exposure;
    env->tonemap.white=s.tonemapWhite;
    env->autoExposure.enabled=s.autoExposure;
    env->autoExposure.minEV=s.autoExposureMinEV;
    env->autoExposure.maxEV=s.autoExposureMaxEV;
    env->autoExposure.exposureCompensation=s.exposureCompensation;
    env->autoExposure.adaptationToBright=s.adaptationToBright;
    env->autoExposure.adaptationToDark=s.adaptationToDark;
    env->bloom.mode=s.bloom?(R3D_Bloom)(s.bloomMode+1):R3D_BLOOM_DISABLED;
    env->bloom.threshold=s.bloomThreshold;
    env->bloom.softThreshold=s.bloomSoftThreshold;
    env->bloom.intensity=s.bloomIntensity;
    env->bloom.levels=s.bloomLevels;
    env->bloom.filterRadius=s.bloomFilterRadius;
    R3D_SetLightActive(r->sun,s.lighting&&r->sunPower>0); for(int i=0;i<4;i++)UpdateLight(r,i);
    for(int i=0;i<64;i++)if(r->dynamicLights[i].used)ApplyDynamicLight(r,&r->dynamicLights[i]);
    return true;
}
void RenderSun(Renderer *r,SunSpec s) {
    if(!r) return;
    R3D_SetLightDirection(r->sun,s.direction); R3D_SetLightColor(r->sun,s.color);
    r->sunPower=fmaxf(0,s.intensity); R3D_SetLightEnergy(r->sun,r->sunPower);
    R3D_SetLightActive(r->sun,r->config.lighting && r->sunPower>0);
}
void RenderAmbient(Renderer *r,Color c,float p) {
    if(!r) return;
    R3D_Environment *env=R3D_GetEnvironment();
    env->ambient.color=c; env->ambient.energy=fmaxf(0,p);
}
static void SetLocal(Renderer *r,int i,LocalLightSpec s,bool spot) {
    if(!r || i<0 || i>=4) return;
    if(r->localSpot[i]!=spot) NewLocal(r,i,spot);
    r->lights[i]=s; UpdateLight(r,i);
}
void RenderPoint(Renderer *r,int i,LocalLightSpec s) { SetLocal(r,i,s,false); }
void RenderSpot(Renderer *r,int i,LocalLightSpec s) { SetLocal(r,i,s,true); }
void RenderLightOff(Renderer *r,int i) { if(r && i>=0 && i<4) { r->lights[i].intensity=0; UpdateLight(r,i); } }
void RenderFog(Renderer *r,Color c,float a,float b) {
    if(!r || b<=a) return;
    R3D_Environment *e=R3D_GetEnvironment();
    e->fog.mode=R3D_FOG_LINEAR; e->fog.color=c; e->fog.start=a; e->fog.end=b;
}
void RenderFogOff(Renderer *r) { if(r) R3D_GetEnvironment()->fog.mode=R3D_FOG_DISABLED; }
void RenderBegin(Renderer *r,Camera3D cam) {
    if(!r || r->active) return;
    int w=(int)(GetRenderWidth()*r->settings.resolutionScale),h=(int)(GetRenderHeight()*r->settings.resolutionScale);
    if(w>0 && h>0 && (w!=r->width || h!=r->height)) {
        R3D_SetResolution(w,h); r->width=w; r->height=h;
    }
    r->stats=(RenderStats){0}; r->frameLightOverflow=0; r->frameCulledLightPairs=0; r->batchCursor=0; R3D_Begin(cam); r->active=true;
}
void RenderBeginViewport(Renderer *r,Camera3D cam,Rectangle viewport) {
    if(!r || r->active || viewport.width<=0 || viewport.height<=0) return;
    int w=(int)(GetRenderWidth()*r->settings.resolutionScale),h=(int)(GetRenderHeight()*r->settings.resolutionScale);
    if(w>0 && h>0 && (w!=r->width || h!=r->height)) {
        R3D_SetResolution(w,h); r->width=w; r->height=h;
    }
    r->stats=(RenderStats){0}; r->frameLightOverflow=0; r->frameCulledLightPairs=0; r->batchCursor=0;
    R3D_View view={0}; view.camera=R3D_CameraFromRL(cam); view.viewport=viewport;
    R3D_BeginPro(view); r->active=true;
}
void RenderEnd(Renderer *r) { if(r && r->active) { R3D_End(); r->active=false; for(unsigned i=0;i<8;i++)if(r->probes[i].used&&r->probes[i].refreshPending){R3D_SetProbeUpdateMode(r->probes[i].probe,R3D_PROBE_UPDATE_ONCE);r->probes[i].refreshPending=false;} } }
void RenderPrepare(Renderer *r,Camera3D cam) { (void)r; (void)cam; }
void RenderBindMaterial(Renderer *r,World *w,Entity e,MaterialSpec m) {
    if(r && GetSlot(w,e)) r->bindings[(e&65535u)-1]=(Binding){e,w,m,0};
}
void RenderBindMaterialInstance(Renderer *r,World *w,Entity e,SEMaterial h) {
    MaterialEntry *m=GetMaterial(r,h); if(!r||!GetSlot(w,e)||!m) return;
    r->bindings[(e&65535u)-1]=(Binding){e,w,m->spec,h};
}
void RenderUnbindMaterial(Renderer *r,Entity e) {
    unsigned i=e&65535u; if(r && i && i<=CAP && r->bindings[i-1].id==e) r->bindings[i-1]=(Binding){0};
}
void RenderModelDrawMaterial(Renderer *r,RenderModel id,SETransform t,SEMaterial h) {
    MaterialEntry *m=GetMaterial(r,h); if(!m||!r||!r->active||!id||id>(unsigned)r->modelCount) return;
    ModelEntry *model=&r->models[id-1]; Matrix pose=Pose(t); R3D_Material mat=MakeMaterial(r,m->spec);
    if(m->alias) mat.shader=m->alias;
    for(int i=0;i<model->count;i++) { R3D_DrawMeshPro(model->meshes[i],mat,pose); r->stats.drawCalls++; }
}
static bool DrawGLBInstances(Renderer *r,Asset *a,SETransform t,MaterialEntry *m,int filter,unsigned index) {
    if(!a||!m||!r->active)return false;
    Matrix root=Pose(t);R3D_Material mat=MakeMaterial(r,m->spec);if(m->alias)mat.shader=m->alias;unsigned draws=0;
    for(unsigned i=0;i<(unsigned)a->instanceCount;i++) {
        Instance *v=&a->instances[i];
        if(filter==1&&v->materialIndex!=index)continue;
        if(filter==2&&v->primitiveIndex!=index)continue;
        R3D_DrawMeshPro(v->mesh,mat,MatrixMultiply(v->node,root));r->stats.drawCalls++;draws++;
    }
    return draws>0;
}
void RenderDrawGLBMaterial(Renderer *r,unsigned int id,SETransform t,SEMaterial h) { DrawGLBInstances(r,FindAsset(r,id,NULL),t,GetMaterial(r,h),0,0); }
bool RenderDrawGLBMaterialSlot(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { return DrawGLBInstances(r,FindAsset(r,id,NULL),t,GetMaterial(r,h),1,index); }
bool RenderDrawGLBPrimitiveMaterial(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { return DrawGLBInstances(r,FindAsset(r,id,NULL),t,GetMaterial(r,h),2,index); }
static bool DrawGLBOverride(Renderer *r,unsigned int id,unsigned index,SETransform t,MaterialEntry *replacement,int filter) {
    Asset *a=FindAsset(r,id,NULL);if(!r||!r->active||!a||!replacement)return false;
    Matrix root=Pose(t);unsigned draws=0;
    for(unsigned i=0;i<(unsigned)a->instanceCount;i++) {
        Instance *v=&a->instances[i];unsigned key=filter==1?v->materialIndex:v->primitiveIndex;
        R3D_Material material=v->material;
        if(key==index){material=MakeMaterial(r,replacement->spec);if(replacement->alias)material.shader=replacement->alias;}
        R3D_DrawMeshPro(v->mesh,material,MatrixMultiply(v->node,root));r->stats.drawCalls++;draws++;
    }
    return draws>0;
}
bool RenderDrawGLBWithMaterialSlotOverride(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { return DrawGLBOverride(r,id,index,t,GetMaterial(r,h),1); }
bool RenderDrawGLBWithPrimitiveOverride(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { return DrawGLBOverride(r,id,index,t,GetMaterial(r,h),2); }
static void ApplyDynamicLight(Renderer *r,LightEntry *e) {
    LocalLightSpec s=e->spec;
    R3D_SetLightPosition(e->light,s.position);
    if(e->spot) {
        R3D_SetLightDirection(e->light,Vector3LengthSqr(s.direction)>0?s.direction:(Vector3){0,-1,0});
        R3D_SetLightInnerCutOff(e->light,s.innerAngle); R3D_SetLightOuterCutOff(e->light,s.outerAngle);
    }
    R3D_SetLightColor(e->light,s.color); R3D_SetLightRange(e->light,fmaxf(0.01f,s.range));
    R3D_SetLightEnergy(e->light,fmaxf(0,s.intensity));
    R3D_SetLightActive(e->light,e->enabled&&r->config.lighting&&s.intensity>0&&s.range>0);
}
static void ReorderLights(Renderer *r) {
    unsigned order[64],n=0; for(unsigned i=0;i<64;i++) if(r->dynamicLights[i].used) order[n++]=i;
    for(unsigned i=0;i<n;i++) for(unsigned j=i+1;j<n;j++)
        if(r->dynamicLights[order[j]].priority<r->dynamicLights[order[i]].priority) { unsigned t=order[i];order[i]=order[j];order[j]=t; }
    for(unsigned i=0;i<n;i++) R3D_DestroyLight(r->dynamicLights[order[i]].light);
    for(unsigned i=0;i<n;i++) {
        LightEntry *e=&r->dynamicLights[order[i]]; e->light=R3D_CreateLight(e->spot?R3D_LIGHT_SPOT:R3D_LIGHT_OMNI);
        if(e->light<0) { e->used=false; r->lightOverflow++; continue; }
        R3D_DisableShadow(e->light); ApplyDynamicLight(r,e);
    }
}
SELight RenderLightCreate(Renderer *r,bool spot,LocalLightSpec spec,int priority) {
    if(!r||!isfinite(spec.intensity)||!isfinite(spec.range)||spec.range<=0) return 0;
    for(unsigned i=0;i<64;i++) if(!r->dynamicLights[i].used) {
        LightEntry *e=&r->dynamicLights[i]; if(++e->generation==0) e->generation=1;
        e->used=true; e->enabled=true; e->spot=spot; e->spec=spec; e->priority=priority; e->light=-1;
        ReorderLights(r); return e->used?MakeHandle(i,e->generation):0;
    }
    r->lightOverflow++; return 0;
}
bool RenderLightUpdate(Renderer *r,SELight h,LocalLightSpec spec,int priority) {
    LightEntry *e=GetLight(r,h); if(!e||!isfinite(spec.intensity)||!isfinite(spec.range)||spec.range<=0) return false;
    bool reorder=e->priority!=priority; e->priority=priority; e->spec=spec;
    if(reorder) ReorderLights(r); else ApplyDynamicLight(r,e); return e->used;
}
bool RenderLightSetEnabled(Renderer *r,SELight h,bool enabled) {
    LightEntry *e=GetLight(r,h); if(!e) return false; e->enabled=enabled; ApplyDynamicLight(r,e); return true;
}
bool RenderLightRelease(Renderer *r,SELight h) {
    LightEntry *e=GetLight(r,h); if(!e) return false;
    R3D_DestroyLight(e->light); e->used=false; e->light=-1; ReorderLights(r); return true;
}
static Asset *FindAsset(Renderer *r,GLBAssetID id,int *slot) {
    unsigned i=id&255u;
    if(!r || !i || i>16 || r->generation[i-1]!=(id>>8)) return NULL;
    if(slot) *slot=(int)i-1;
    return r->assets[i-1];
}
static Texture2D Resolve(Renderer *r,SETexture id,bool color) {
    if(!r || !id) return (Texture2D){0};
    if(!(id&0x80000000u)) {
        if(id>(unsigned)r->textureCount) return (Texture2D){0};
        TextureEntry *t=&r->textures[id-1]; return color?t->color:t->data;
    }
    unsigned slot=(id>>6)&15u,gen=(id>>10)&0x001fffffu,index=id&63u;
    Asset *a=r->assets[slot];
    if(!a || gen!=r->generation[slot] || index>=(unsigned)a->imageCount) return (Texture2D){0};
    return color && a->colors[index].id?a->colors[index]:a->images[index];
}
static R3D_Material MakeMaterial(Renderer *r,MaterialSpec m) {
    R3D_Material out=R3D_GetDefaultMaterial();
    out.albedo.color=m.color; out.albedo.texture=Resolve(r,m.texture,true);
    out.normal.texture=Resolve(r,m.normalTexture,false);out.normal.scale=m.normalScale>0?m.normalScale:1.0f;
    out.orm.roughness=Unit(m.roughness); out.orm.metalness=Unit(m.metallic);
    out.orm.texture=Resolve(r,m.occlusionTexture,false);
    out.orm.occlusion=out.orm.texture.id?1:0;
    out.emission.color=m.color; out.emission.energy=fmaxf(0,m.emission);
    out.emission.texture=Resolve(r,m.emissionTexture,true);
    SurfaceEntry *shader=GetSurface(r,m.shader); if(shader) out.shader=shader->shader;
    return out;
}
static void Report(RenderReport *out,bool ok,const char *message) {
    if(!out) return;
    out->ok=ok; snprintf(out->message,sizeof(out->message),"%s",message?message:"");
}
static RenderShaderPropertyType PropertyType(const char *s,bool *ok) {
    *ok=true;
    if(!strcmp(s,"float"))return RENDER_SHADER_FLOAT;
    if(!strcmp(s,"int"))return RENDER_SHADER_INT;
    if(!strcmp(s,"bool"))return RENDER_SHADER_BOOL;
    if(!strcmp(s,"vec2"))return RENDER_SHADER_VECTOR2;
    if(!strcmp(s,"vec3"))return RENDER_SHADER_VECTOR3;
    if(!strcmp(s,"vec4"))return RENDER_SHADER_VECTOR4;
    if(!strcmp(s,"color"))return RENDER_SHADER_COLOR;
    if(!strcmp(s,"texture"))return RENDER_SHADER_TEXTURE;
    *ok=false;return RENDER_SHADER_FLOAT;
}
static bool LoadShaderProperties(const char *shaderPath,RenderShaderProperty *properties,unsigned *count,char *message,size_t cap) {
    char path[600]; *count=0;
    if(strlen(shaderPath)>=sizeof(path)-8){if(message&&cap)snprintf(message,cap,"Shader path is too long for a .seprops sidecar");return false;}
    snprintf(path,sizeof(path),"%s.seprops",shaderPath); FILE *f=fopen(path,"r");
    if(!f) return true;
    char line[512]; unsigned lineNo=0;
    while(fgets(line,sizeof(line),f)) {
        lineNo++; char *p=line; while(*p==' '||*p=='\t')p++; if(!*p||*p=='\n'||*p=='#')continue;
        char type[24]={0},name[64]={0},label[96]={0},range[16]={0};
        RenderShaderProperty v={0};
        int n=sscanf(p,"%23s %63s %95s %f %f %f %f %f %f %f %f %f %f %f %f %15s",
            type,name,label,&v.defaultValue.x,&v.defaultValue.y,&v.defaultValue.z,&v.defaultValue.w,
            &v.minimum.x,&v.minimum.y,&v.minimum.z,&v.minimum.w,&v.maximum.x,&v.maximum.y,&v.maximum.z,&v.maximum.w,range);
        bool validType=false; v.type=PropertyType(type,&validType);
        if(n!=16||!validType||*count>=SHADER_PROPERTY_CAP) {
            if(message&&cap)snprintf(message,cap,"Invalid shader metadata at line %u (max %u properties)",lineNo,SHADER_PROPERTY_CAP);
            fclose(f);*count=0;return false;
        }
        if(strcmp(range,"range")&&strcmp(range,"norange")) {
            if(message&&cap)snprintf(message,cap,"Expected range or norange at metadata line %u",lineNo);
            fclose(f);*count=0;return false;
        }
        for(unsigned i=0;i<*count;i++) if(!strcmp(properties[i].name,name)) {
            if(message&&cap)snprintf(message,cap,"Duplicate shader property '%s'",name);
            fclose(f);*count=0;return false;
        }
        snprintf(v.name,sizeof(v.name),"%s",name);snprintf(v.label,sizeof(v.label),"%s",label);v.hasRange=!strcmp(range,"range");
        if(!isfinite(v.defaultValue.x)||!isfinite(v.defaultValue.y)||!isfinite(v.defaultValue.z)||!isfinite(v.defaultValue.w)||
           !isfinite(v.minimum.x)||!isfinite(v.minimum.y)||!isfinite(v.minimum.z)||!isfinite(v.minimum.w)||
           !isfinite(v.maximum.x)||!isfinite(v.maximum.y)||!isfinite(v.maximum.z)||!isfinite(v.maximum.w)) {
            if(message&&cap)snprintf(message,cap,"Non-finite shader property value at metadata line %u",lineNo);
            fclose(f);*count=0;return false;
        }
        properties[(*count)++]=v;
    }
    fclose(f);return true;
}
unsigned RenderSurfaceShaderPropertyCount(Renderer *r,SESurfaceShader h) { SurfaceEntry *e=GetSurface(r,h);return e?e->propertyCount:0; }
bool RenderSurfaceShaderPropertyGet(Renderer *r,SESurfaceShader h,unsigned index,RenderShaderProperty *out) {
    SurfaceEntry *e=GetSurface(r,h);if(!e||!out||index>=e->propertyCount)return false;*out=e->properties[index];return true;
}
SESurfaceShader RenderLoadSurfaceShader(Renderer *r,const char *path,RenderReport *report) {
    if(!r||!path||!path[0]) { Report(report,false,"Invalid renderer or shader path"); return 0; }
    for(unsigned i=0;i<32;i++) if(r->surface[i].shader&&!strcmp(r->surface[i].path,path)) {
        Report(report,true,"Shader loaded (shared handle)"); return MakeHandle(i,r->surface[i].generation);
    }
    unsigned slot=32; for(unsigned i=0;i<32;i++) if(!r->surface[i].shader) { slot=i; break; }
    if(slot==32) { Report(report,false,"Surface shader handle table is full"); return 0; }
    RenderShaderProperty properties[SHADER_PROPERTY_CAP]={0};unsigned propertyCount=0;char metadataError[256];
    if(!LoadShaderProperties(path,properties,&propertyCount,metadataError,sizeof(metadataError))) { Report(report,false,metadataError);return 0; }
    R3D_SurfaceShader *shader=R3D_LoadSurfaceShader(path);
    if(!shader) { r->shaderCompileFailures++; Report(report,false,"R3D could not compile or load the surface shader; see R3D log for compiler details"); return 0; }
    SurfaceEntry *e=&r->surface[slot]; if(++e->generation==0) e->generation=1;
    e->shader=shader; e->refs=0; e->propertyCount=propertyCount;memcpy(e->properties,properties,sizeof(properties));snprintf(e->path,sizeof(e->path),"%s",path);
    Report(report,true,"Surface shader compiled"); return MakeHandle(slot,e->generation);
}
static void ApplyUniform(Renderer *r,R3D_SurfaceShader *alias,const MaterialUniform *u) {
    switch(u->type) {
        case UNIFORM_FLOAT: R3D_SetSurfaceShaderUniform(alias,u->name,&u->value.x);break;
        case UNIFORM_INT: { int value=(int)u->value.x;R3D_SetSurfaceShaderUniform(alias,u->name,&value);break; }
        case UNIFORM_VEC2: { Vector2 value={u->value.x,u->value.y};R3D_SetSurfaceShaderUniform(alias,u->name,&value);break; }
        case UNIFORM_VEC3: { Vector3 value={u->value.x,u->value.y,u->value.z};R3D_SetSurfaceShaderUniform(alias,u->name,&value);break; }
        case UNIFORM_VEC4: R3D_SetSurfaceShaderUniform(alias,u->name,&u->value);break;
        case UNIFORM_TEXTURE: { Texture2D tex=Resolve(r,u->texture,false);if(tex.id)R3D_SetSurfaceShaderSampler(alias,u->name,tex);break; }
    }
}
static bool StoreUniform(Renderer *r,MaterialEntry *m,const char *name,UniformType type,Vector4 value,SETexture texture);
static void ApplyMaterialDefaults(Renderer *r,MaterialEntry *m,SurfaceEntry *source) {
    if(!r||!m||!source)return;
    for(unsigned i=0;i<source->propertyCount;i++) {
        RenderShaderProperty *p=&source->properties[i];
        switch(p->type) {
            case RENDER_SHADER_FLOAT: StoreUniform(r,m,p->name,UNIFORM_FLOAT,p->defaultValue,0); break;
            case RENDER_SHADER_INT: case RENDER_SHADER_BOOL: StoreUniform(r,m,p->name,UNIFORM_INT,p->defaultValue,0); break;
            case RENDER_SHADER_VECTOR2: StoreUniform(r,m,p->name,UNIFORM_VEC2,p->defaultValue,0); break;
            case RENDER_SHADER_VECTOR3: StoreUniform(r,m,p->name,UNIFORM_VEC3,p->defaultValue,0); break;
            case RENDER_SHADER_VECTOR4: case RENDER_SHADER_COLOR: StoreUniform(r,m,p->name,UNIFORM_VEC4,p->defaultValue,0); break;
            case RENDER_SHADER_TEXTURE: break;
        }
    }
}
bool RenderReloadSurfaceShader(Renderer *r,SESurfaceShader h,RenderReport *report) {
    SurfaceEntry *e=GetSurface(r,h);if(!e){Report(report,false,"Invalid surface shader handle");return false;}
    RenderShaderProperty properties[SHADER_PROPERTY_CAP]={0};unsigned propertyCount=0;char metadataError[256];
    if(!LoadShaderProperties(e->path,properties,&propertyCount,metadataError,sizeof(metadataError))) {Report(report,false,metadataError);return false;}
    R3D_SurfaceShader *replacement=R3D_LoadSurfaceShader(e->path);
    if(!replacement){r->shaderCompileFailures++;Report(report,false,"Shader reload failed; the last working shader remains active. See R3D log for compiler details");return false;}
    R3D_SurfaceShader *aliases[128]={0};
    for(unsigned i=0;i<128;i++) if(r->materials[i].used&&r->materials[i].sourceShader==h) {
        aliases[i]=R3D_LoadSurfaceShaderAlias(replacement);
        if(!aliases[i]) {
            for(unsigned j=0;j<128;j++)if(aliases[j])R3D_UnloadSurfaceShader(aliases[j]);
            R3D_UnloadSurfaceShader(replacement);Report(report,false,"Could not allocate replacement shader aliases; current materials remain active");return false;
        }
        for(unsigned j=0;j<r->materials[i].uniformCount;j++)ApplyUniform(r,aliases[i],&r->materials[i].uniforms[j]);
    }
    R3D_SurfaceShader *old=e->shader;
    for(unsigned i=0;i<128;i++) if(aliases[i]) {R3D_UnloadSurfaceShader(r->materials[i].alias);r->materials[i].alias=aliases[i];}
    e->shader=replacement;e->propertyCount=propertyCount;memcpy(e->properties,properties,sizeof(properties));
    R3D_UnloadSurfaceShader(old);Report(report,true,"Surface shader reloaded; material handles and saved uniform values were preserved");return true;
}
bool RenderReleaseSurfaceShader(Renderer *r,SESurfaceShader h) {
    SurfaceEntry *e=GetSurface(r,h); if(!e||e->refs) return false;
    R3D_UnloadSurfaceShader(e->shader); e->shader=NULL; e->path[0]=0; return true;
}
SEScreenShader RenderLoadScreenShader(Renderer *r,const char *path,RenderScreenStage stage,int order,RenderReport *report) {
    if(!r||!path||!path[0]||strlen(path)>=512||!ValidScreenStage(stage)) { Report(report,false,"Invalid renderer, shader path, or screen stage"); return 0; }
    if(ScreenStageCount(r,stage,0)>=SE_SCREEN_CHAIN_CAP) { Report(report,false,"R3D screen stage chain is full (8 shaders maximum)"); return 0; }
    unsigned slot=32; for(unsigned i=0;i<32;i++)if(!r->screen[i].used){slot=i;break;}
    if(slot==32){Report(report,false,"Screen shader handle table is full");return 0;}
    R3D_ScreenShader *shader=R3D_LoadScreenShader(path);
    if(!shader){Report(report,false,"R3D could not compile or load the screen shader; see R3D log for compiler details");return 0;}
    ScreenEntry *e=&r->screen[slot];if(++e->generation==0)e->generation=1;
    e->shader=shader;e->stage=stage;e->order=order;e->enabled=true;e->used=true;snprintf(e->path,sizeof(e->path),"%s",path);
    RebuildScreenChain(r,stage);Report(report,true,"Screen shader compiled and inserted into ordered stage chain");return MakeHandle(slot,e->generation);
}
bool RenderScreenShaderSetEnabled(Renderer *r,SEScreenShader h,bool enabled) {
    ScreenEntry *e=GetScreen(r,h);if(!e)return false;
    if(enabled&&!e->enabled&&ScreenStageCount(r,e->stage,h)>=SE_SCREEN_CHAIN_CAP)return false;
    if(e->enabled!=enabled){e->enabled=enabled;RebuildScreenChain(r,e->stage);}return true;
}
bool RenderScreenShaderSetOrder(Renderer *r,SEScreenShader h,int order) {
    ScreenEntry *e=GetScreen(r,h);if(!e)return false;if(e->order!=order){e->order=order;if(e->enabled)RebuildScreenChain(r,e->stage);}return true;
}
bool RenderScreenShaderSetStage(Renderer *r,SEScreenShader h,RenderScreenStage stage) {
    ScreenEntry *e=GetScreen(r,h);if(!e||!ValidScreenStage(stage))return false;
    if(e->stage!=stage){if(e->enabled&&ScreenStageCount(r,stage,0)>=SE_SCREEN_CHAIN_CAP)return false;RenderScreenStage old=e->stage;e->stage=stage;if(e->enabled){RebuildScreenChain(r,old);RebuildScreenChain(r,stage);}}return true;
}
bool RenderScreenShaderSetFloat(Renderer *r,SEScreenShader h,const char *name,float value) { ScreenEntry *e=GetScreen(r,h);if(!e||!name||!name[0]||!isfinite(value))return false;R3D_SetScreenShaderUniform(e->shader,name,&value);return true; }
bool RenderScreenShaderSetInt(Renderer *r,SEScreenShader h,const char *name,int value) { ScreenEntry *e=GetScreen(r,h);if(!e||!name||!name[0])return false;R3D_SetScreenShaderUniform(e->shader,name,&value);return true; }
bool RenderScreenShaderSetVector2(Renderer *r,SEScreenShader h,const char *name,Vector2 value) { ScreenEntry *e=GetScreen(r,h);if(!e||!name||!name[0]||!isfinite(value.x)||!isfinite(value.y))return false;R3D_SetScreenShaderUniform(e->shader,name,&value);return true; }
bool RenderScreenShaderSetVector3(Renderer *r,SEScreenShader h,const char *name,Vector3 value) { ScreenEntry *e=GetScreen(r,h);if(!e||!name||!name[0]||!isfinite(value.x)||!isfinite(value.y)||!isfinite(value.z))return false;R3D_SetScreenShaderUniform(e->shader,name,&value);return true; }
bool RenderScreenShaderSetVector4(Renderer *r,SEScreenShader h,const char *name,Vector4 value) { ScreenEntry *e=GetScreen(r,h);if(!e||!name||!name[0]||!isfinite(value.x)||!isfinite(value.y)||!isfinite(value.z)||!isfinite(value.w))return false;R3D_SetScreenShaderUniform(e->shader,name,&value);return true; }
bool RenderScreenShaderSetTexture(Renderer *r,SEScreenShader h,const char *name,SETexture texture) { ScreenEntry *e=GetScreen(r,h);if(!e||!name||!name[0])return false;Texture2D tex=Resolve(r,texture,true);if(texture&&!tex.id)return false;R3D_SetScreenShaderSampler(e->shader,name,tex);return true; }
bool RenderScreenShaderRelease(Renderer *r,SEScreenShader h) { ScreenEntry *e=GetScreen(r,h);if(!e)return false;RenderScreenStage stage=e->stage;R3D_ScreenShader *shader=e->shader;e->used=false;e->enabled=false;e->shader=NULL;e->path[0]=0;RebuildScreenChain(r,stage);R3D_UnloadScreenShader(shader);return true; }
SEEnvironment RenderLoadEnvironment(Renderer *r,const char *sourcePath,const char *cachePath,RenderReport *report) {
    if(!r||!sourcePath||!sourcePath[0]) { Report(report,false,"Invalid renderer or environment source path"); return 0; }
    unsigned slot=8; for(unsigned i=0;i<8;i++) if(!r->environments[i].used) { slot=i; break; }
    if(slot==8) { Report(report,false,"Environment handle table is full"); return 0; }
    R3D_Cubemap sky=R3D_LoadCubemap(sourcePath,R3D_CUBEMAP_LAYOUT_AUTO_DETECT);
    if(!sky.texture) { Report(report,false,"R3D could not load the environment cubemap or panorama"); return 0; }
    R3D_AmbientMap ambient={0}; bool cacheLoaded=false;
    if(cachePath&&cachePath[0]&&FileExists(cachePath)) {
        ambient=R3D_LoadAmbientMapPrecomputed(cachePath);
        cacheLoaded=ambient.irradiance&&ambient.prefilter;
        if(!cacheLoaded&&ambient.flags) { R3D_UnloadAmbientMap(ambient); ambient=(R3D_AmbientMap){0}; }
    }
    if(!cacheLoaded) ambient=R3D_GenAmbientMap(sky,R3D_AMBIENT_ILLUMINATION|R3D_AMBIENT_REFLECTION);
    if(!ambient.irradiance||!ambient.prefilter) {
        R3D_UnloadAmbientMap(ambient); R3D_UnloadCubemap(sky);
        Report(report,false,"Could not generate both irradiance and specular IBL maps"); return 0;
    }
    EnvironmentEntry *e=&r->environments[slot]; if(++e->generation==0)e->generation=1;
    e->sky=sky; e->ambient=ambient; e->used=true; snprintf(e->sourcePath,sizeof(e->sourcePath),"%s",sourcePath);
    Report(report,true,cacheLoaded?"Environment loaded with precomputed IBL cache":"Environment loaded; IBL maps generated from source");
    return MakeHandle(slot,e->generation);
}
bool RenderSetEnvironment(Renderer *r,SEEnvironment h,float intensity,float rotationRadians) {
    if(!r||!GetEnvironment(r,h)||!isfinite(intensity)||intensity<0||!isfinite(rotationRadians)) return false;
    r->activeEnvironment=h; r->environmentIntensity=intensity; r->environmentRotation=rotationRadians;
    r->settings.ibl=true; ApplyEnvironment(r); return true;
}
bool RenderSaveEnvironmentCache(Renderer *r,SEEnvironment h,const char *path,RenderReport *report) {
    EnvironmentEntry *e=GetEnvironment(r,h);
    if(!e||!path||!path[0]) { Report(report,false,"Invalid environment handle or cache path"); return false; }
    bool ok=R3D_SaveAmbientMapPrecomputed(e->ambient,path);
    Report(report,ok,ok?"Precomputed IBL cache saved":"Could not save precomputed IBL cache"); return ok;
}
bool RenderReleaseEnvironment(Renderer *r,SEEnvironment h) {
    EnvironmentEntry *e=GetEnvironment(r,h); if(!e) return false;
    if(r->activeEnvironment==h) { r->activeEnvironment=0; ApplyEnvironment(r); }
    R3D_UnloadAmbientMap(e->ambient); R3D_UnloadCubemap(e->sky); e->used=false; e->sourcePath[0]=0; return true;
}
SEProbe RenderProbeCreate(Renderer *r,Vector3 position,float range,bool illumination,bool reflections) {
    if(!r||!isfinite(range)||range<=0||(!illumination&&!reflections)) return 0;
    unsigned slot=8; for(unsigned i=0;i<8;i++) if(!r->probes[i].used) { slot=i; break; }
    if(slot==8) return 0;
    R3D_ProbeFlags flags=(illumination?R3D_PROBE_ILLUMINATION:0)|(reflections?R3D_PROBE_REFLECTION:0);
    R3D_Probe probe=R3D_CreateProbe(flags); if(probe<0) return 0;
    R3D_SetProbePosition(probe,position); R3D_SetProbeRange(probe,range); R3D_SetProbeShadows(probe,false);
    R3D_SetProbeUpdateMode(probe,R3D_PROBE_UPDATE_ONCE); R3D_SetProbeActive(probe,true);
    ProbeEntry *e=&r->probes[slot]; if(++e->generation==0)e->generation=1;
    e->probe=probe; e->used=true; e->refreshPending=false; return MakeHandle(slot,e->generation);
}
bool RenderProbeSetActive(Renderer *r,SEProbe h,bool active) { ProbeEntry *e=GetProbe(r,h); if(!e)return false; R3D_SetProbeActive(e->probe,active); return true; }
bool RenderProbeSetPosition(Renderer *r,SEProbe h,Vector3 p) { ProbeEntry *e=GetProbe(r,h); if(!e||!isfinite(p.x)||!isfinite(p.y)||!isfinite(p.z))return false; R3D_SetProbePosition(e->probe,p); return true; }
bool RenderProbeSetRange(Renderer *r,SEProbe h,float range) { ProbeEntry *e=GetProbe(r,h); if(!e||!isfinite(range)||range<=0)return false; R3D_SetProbeRange(e->probe,range); return true; }
bool RenderProbeSetFalloff(Renderer *r,SEProbe h,float falloff) { ProbeEntry *e=GetProbe(r,h); if(!e||!isfinite(falloff)||falloff<=0)return false; R3D_SetProbeFalloff(e->probe,falloff); return true; }
bool RenderProbeSetShadows(Renderer *r,SEProbe h,bool enabled) { ProbeEntry *e=GetProbe(r,h); if(!e)return false; R3D_SetProbeShadows(e->probe,enabled); return true; }
bool RenderProbeSetDynamic(Renderer *r,SEProbe h,bool enabled) { ProbeEntry *e=GetProbe(r,h); if(!e)return false; e->refreshPending=false; R3D_SetProbeUpdateMode(e->probe,enabled?R3D_PROBE_UPDATE_ALWAYS:R3D_PROBE_UPDATE_ONCE); if(enabled)R3D_SetProbeActive(e->probe,true); return true; }
bool RenderProbeRefresh(Renderer *r,SEProbe h) { ProbeEntry *e=GetProbe(r,h); if(!e)return false; e->refreshPending=true; R3D_SetProbeUpdateMode(e->probe,R3D_PROBE_UPDATE_ALWAYS); R3D_SetProbeActive(e->probe,R3D_IsProbeActive(e->probe)); return true; }
bool RenderProbeRelease(Renderer *r,SEProbe h) { ProbeEntry *e=GetProbe(r,h); if(!e)return false; R3D_DestroyProbe(e->probe); e->used=false; e->refreshPending=false; return true; }
SEMaterial RenderMaterialCreate(Renderer *r,MaterialSpec spec) {
    if(!r) return 0;
    if(spec.shader&&!GetSurface(r,spec.shader)) return 0;
    for(unsigned i=0;i<128;i++) if(!r->materials[i].used) {
        MaterialEntry *m=&r->materials[i]; if(++m->generation==0) m->generation=1;
        m->spec=spec; m->alias=NULL; m->sourceShader=0; m->used=true;
        if(spec.shader) {
            SurfaceEntry *s=GetSurface(r,spec.shader); m->alias=R3D_LoadSurfaceShaderAlias(s->shader);
            if(!m->alias) { m->used=false; return 0; }
            m->sourceShader=spec.shader; s->refs++;
            ApplyMaterialDefaults(r,m,s);
        }
        return MakeHandle(i,m->generation);
    }
    return 0;
}
SEMaterial RenderMaterialClone(Renderer *r,SEMaterial h) {
    MaterialEntry *m=GetMaterial(r,h); if(!m)return 0;SEMaterial clone=RenderMaterialCreate(r,m->spec);MaterialEntry *c=GetMaterial(r,clone);
    if(!c)return 0;
    c->uniformCount=m->uniformCount;memcpy(c->uniforms,m->uniforms,sizeof(m->uniforms));
    for(unsigned i=0;i<c->uniformCount;i++)ApplyUniform(r,c->alias,&c->uniforms[i]);
    return clone;
}
bool RenderMaterialRelease(Renderer *r,SEMaterial h) {
    MaterialEntry *m=GetMaterial(r,h); if(!m) return false;
    if(m->alias) R3D_UnloadSurfaceShader(m->alias);
    SurfaceEntry *s=GetSurface(r,m->sourceShader); if(s&&s->refs) s->refs--;
    memset(&m->spec,0,sizeof(m->spec));memset(m->uniforms,0,sizeof(m->uniforms));m->uniformCount=0;m->alias=NULL; m->sourceShader=0; m->used=false; return true;
}
bool RenderMaterialSetSpec(Renderer *r,SEMaterial h,MaterialSpec spec) {
    MaterialEntry *m=GetMaterial(r,h); if(!m||(spec.shader&&!GetSurface(r,spec.shader))) return false;
    if(spec.shader!=m->sourceShader) {
        R3D_SurfaceShader *alias=NULL; SurfaceEntry *next=GetSurface(r,spec.shader);
        if(next) { alias=R3D_LoadSurfaceShaderAlias(next->shader); if(!alias) return false; next->refs++; }
        if(m->alias) R3D_UnloadSurfaceShader(m->alias);
        SurfaceEntry *old=GetSurface(r,m->sourceShader); if(old&&old->refs) old->refs--;
        m->alias=alias; m->sourceShader=spec.shader;
        m->uniformCount=0;memset(m->uniforms,0,sizeof(m->uniforms));
        if(next) ApplyMaterialDefaults(r,m,next);
    }
    m->spec=spec; return true;
}
bool RenderMaterialGetSpec(Renderer *r,SEMaterial h,MaterialSpec *out) {
    MaterialEntry *m=GetMaterial(r,h); if(!m||!out)return false; *out=m->spec; return true;
}
bool RenderMaterialSetShader(Renderer *r,SEMaterial h,SESurfaceShader shader) {
    MaterialEntry *m=GetMaterial(r,h); if(!m) return false;
    MaterialSpec spec=m->spec; spec.shader=shader; return RenderMaterialSetSpec(r,h,spec);
}
static bool StoreUniform(Renderer *r,MaterialEntry *m,const char *name,UniformType type,Vector4 value,SETexture texture) {
    if(!r||!m||!m->alias||!name||!name[0]||strlen(name)>=64)return false;
    SurfaceEntry *source=GetSurface(r,m->sourceShader);
    if(source)for(unsigned p=0;p<source->propertyCount;p++)if(!strcmp(source->properties[p].name,name)) {
        RenderShaderProperty *property=&source->properties[p];RenderShaderPropertyType declared=property->type;
        bool compatible=(type==UNIFORM_FLOAT&&declared==RENDER_SHADER_FLOAT)||
            (type==UNIFORM_INT&&(declared==RENDER_SHADER_INT||declared==RENDER_SHADER_BOOL))||
            (type==UNIFORM_VEC2&&declared==RENDER_SHADER_VECTOR2)||
            (type==UNIFORM_VEC3&&declared==RENDER_SHADER_VECTOR3)||
            (type==UNIFORM_VEC4&&(declared==RENDER_SHADER_VECTOR4||declared==RENDER_SHADER_COLOR))||
            (type==UNIFORM_TEXTURE&&declared==RENDER_SHADER_TEXTURE);
        if(!compatible)return false;
        if(property->hasRange&&type!=UNIFORM_TEXTURE) {
            value.x=fmaxf(property->minimum.x,fminf(property->maximum.x,value.x));
            value.y=fmaxf(property->minimum.y,fminf(property->maximum.y,value.y));
            value.z=fmaxf(property->minimum.z,fminf(property->maximum.z,value.z));
            value.w=fmaxf(property->minimum.w,fminf(property->maximum.w,value.w));
        }
        break;
    }
    unsigned i=0;for(;i<m->uniformCount;i++)if(!strcmp(m->uniforms[i].name,name))break;
    if(i==m->uniformCount&&m->uniformCount>=MATERIAL_UNIFORM_CAP)return false;
    MaterialUniform u={0};snprintf(u.name,sizeof(u.name),"%s",name);u.type=type;u.value=value;u.texture=texture;
    if(type==UNIFORM_TEXTURE){const char *p=TexturePath(r,texture);if(p)snprintf(u.texturePath,sizeof(u.texturePath),"%s",p);}
    if(type==UNIFORM_INT)u.value.x=(float)(int)value.x;
    if(i==m->uniformCount)m->uniformCount++;
    m->uniforms[i]=u;ApplyUniform(r,m->alias,&m->uniforms[i]);return true;
}
bool RenderMaterialSetFloat(Renderer *r,SEMaterial h,const char *name,float v) { MaterialEntry *m=GetMaterial(r,h);return isfinite(v)&&StoreUniform(r,m,name,UNIFORM_FLOAT,(Vector4){v,0,0,0},0); }
bool RenderMaterialSetInt(Renderer *r,SEMaterial h,const char *name,int v) { MaterialEntry *m=GetMaterial(r,h);return StoreUniform(r,m,name,UNIFORM_INT,(Vector4){(float)v,0,0,0},0); }
bool RenderMaterialSetVector2(Renderer *r,SEMaterial h,const char *name,Vector2 v) { MaterialEntry *m=GetMaterial(r,h);return isfinite(v.x)&&isfinite(v.y)&&StoreUniform(r,m,name,UNIFORM_VEC2,(Vector4){v.x,v.y,0,0},0); }
bool RenderMaterialSetVector3(Renderer *r,SEMaterial h,const char *name,Vector3 v) { MaterialEntry *m=GetMaterial(r,h);return isfinite(v.x)&&isfinite(v.y)&&isfinite(v.z)&&StoreUniform(r,m,name,UNIFORM_VEC3,(Vector4){v.x,v.y,v.z,0},0); }
bool RenderMaterialSetVector4(Renderer *r,SEMaterial h,const char *name,Vector4 v) { MaterialEntry *m=GetMaterial(r,h);return isfinite(v.x)&&isfinite(v.y)&&isfinite(v.z)&&isfinite(v.w)&&StoreUniform(r,m,name,UNIFORM_VEC4,v,0); }
bool RenderMaterialSetTexture(Renderer *r,SEMaterial h,const char *name,SETexture texture) { MaterialEntry *m=GetMaterial(r,h);Texture2D t=Resolve(r,texture,false);return t.id&&StoreUniform(r,m,name,UNIFORM_TEXTURE,(Vector4){0},texture); }
static const char *TexturePath(Renderer *r,SETexture texture) {
    if(!r||!texture||(texture&0x80000000u)||texture>(unsigned)r->textureCount) return NULL;
    return r->textures[texture-1].path;
}
static bool WritePath(FILE *f,const char *path) {
    if(!path) return fputs("-\n",f)>=0;
    for(const unsigned char *p=(const unsigned char*)path;*p;p++) if(fprintf(f,"%02x",*p)<0) return false;
    return fputc('\n',f)!=EOF;
}
static bool ReadPath(FILE *f,char *out,size_t capacity) {
    char encoded[1024]; if(!fgets(encoded,sizeof(encoded),f))return false;
    size_t n=strcspn(encoded,"\r\n"); encoded[n]=0;
    if(!strcmp(encoded,"-")){out[0]=0;return true;}
    if((n&1)||n/2>=capacity)return false;
    for(size_t i=0;i<n;i+=2){char b[3]={encoded[i],encoded[i+1],0},*end;unsigned long c=strtoul(b,&end,16);if(*end||!c)return false;out[i/2]=(char)c;}
    out[n/2]=0;return true;
}
bool RenderMaterialSave(Renderer *r,SEMaterial h,const char *path,char *error,size_t cap) {
    MaterialEntry *m=GetMaterial(r,h);
    if(!m||!path||!path[0]) { if(error&&cap) snprintf(error,cap,"Invalid material or path"); return false; }
    const char *base=TexturePath(r,m->spec.texture),*normal=TexturePath(r,m->spec.normalTexture),*ao=TexturePath(r,m->spec.occlusionTexture),*emission=TexturePath(r,m->spec.emissionTexture);
    SurfaceEntry *shader=GetSurface(r,m->sourceShader);
    if((m->spec.texture&&!base)||(m->spec.normalTexture&&!normal)||(m->spec.occlusionTexture&&!ao)||(m->spec.emissionTexture&&!emission)||(m->sourceShader&&!shader)) {
        if(error&&cap) snprintf(error,cap,"Material contains an embedded GLB texture that cannot be saved as a standalone path");
        return false;
    }
    for(unsigned i=0;i<m->uniformCount;i++)if(m->uniforms[i].type==UNIFORM_TEXTURE&&!m->uniforms[i].texturePath[0]) {
        if(error&&cap)snprintf(error,cap,"Custom shader sampler '%s' uses a GLB-embedded texture and cannot be saved by path",m->uniforms[i].name);
        return false;
    }
    FILE *f=fopen(path,"w"); if(!f) { if(error&&cap) snprintf(error,cap,"Cannot open material file for writing"); return false; }
    int ok=fprintf(f,"SE_MATERIAL 4\n%u %u %u %u %.9g %.9g %.9g %.9g\n",m->spec.color.r,m->spec.color.g,m->spec.color.b,m->spec.color.a,m->spec.roughness,m->spec.metallic,m->spec.emission,m->spec.normalScale)>0;
    if(ok) ok=WritePath(f,base)&&WritePath(f,normal)&&WritePath(f,ao)&&WritePath(f,shader?shader->path:NULL)&&WritePath(f,emission);
    if(ok) ok=fprintf(f,"%u\n",m->uniformCount)>0;
    for(unsigned i=0;ok&&i<m->uniformCount;i++) {
        const MaterialUniform *u=&m->uniforms[i];ok=fprintf(f,"%d %.9g %.9g %.9g %.9g\n",(int)u->type,u->value.x,u->value.y,u->value.z,u->value.w)>0&&WritePath(f,u->name)&&WritePath(f,u->type==UNIFORM_TEXTURE?u->texturePath:NULL);
    }
    if(fclose(f)) ok=0;
    if(error&&cap) snprintf(error,cap,"%s",ok?"":"Material write failed");
    return ok!=0;
}
SEMaterial RenderMaterialLoad(Renderer *r,const char *path,char *error,size_t cap) {
    if(error&&cap) error[0]=0;
    FILE *f=path?fopen(path,"r"):NULL; if(!r||!f) { if(error&&cap) snprintf(error,cap,"Invalid renderer or cannot open material file"); return 0; }
    char magic[32]; int version; unsigned cr,cg,cb,ca; float rough,metal,emission,normalScale=1.0f;
    char base[512],normal[512],ao[512],shaderPath[512],emissionPath[512]={0};
    bool ok=fscanf(f,"%31s %d",magic,&version)==2&&!strcmp(magic,"SE_MATERIAL")&&(version==2||version==3||version==4)&&
        fscanf(f,version>=4?"%u %u %u %u %f %f %f %f":"%u %u %u %u %f %f %f",&cr,&cg,&cb,&ca,&rough,&metal,&emission,version>=4?&normalScale:NULL)==(version>=4?8:7)&&
        cr<=255&&cg<=255&&cb<=255&&ca<=255&&isfinite(rough)&&isfinite(metal)&&isfinite(emission)&&
        isfinite(normalScale)&&fgetc(f)=='\n'&&ReadPath(f,base,sizeof(base))&&ReadPath(f,normal,sizeof(normal))&&
        ReadPath(f,ao,sizeof(ao))&&ReadPath(f,shaderPath,sizeof(shaderPath))&&(version<4||ReadPath(f,emissionPath,sizeof(emissionPath)));
    MaterialUniform uniforms[MATERIAL_UNIFORM_CAP]={0};unsigned uniformCount=0;
    if(ok&&version>=3) {
        ok=fscanf(f,"%u",&uniformCount)==1&&uniformCount<=MATERIAL_UNIFORM_CAP&&fgetc(f)=='\n';
        for(unsigned i=0;ok&&i<uniformCount;i++) {
            int type=-1;MaterialUniform *u=&uniforms[i];
            ok=fscanf(f,"%d %f %f %f %f",&type,&u->value.x,&u->value.y,&u->value.z,&u->value.w)==5&&type>=UNIFORM_FLOAT&&type<=UNIFORM_TEXTURE&&
                isfinite(u->value.x)&&isfinite(u->value.y)&&isfinite(u->value.z)&&isfinite(u->value.w)&&fgetc(f)=='\n';
            u->type=(UniformType)type;
            if(ok)ok=ReadPath(f,u->name,sizeof(u->name))&&u->name[0]&&ReadPath(f,u->texturePath,sizeof(u->texturePath));
            for(unsigned j=0;ok&&j<i;j++)if(!strcmp(uniforms[j].name,u->name))ok=false;
        }
    }
    fclose(f); if(!ok) { if(error&&cap) snprintf(error,cap,"Material file is malformed or unsupported"); return 0; }
    MaterialSpec spec=MaterialDefault((Color){cr,cg,cb,ca}); spec.roughness=Unit(rough); spec.metallic=Unit(metal); spec.emission=fmaxf(0,emission);spec.normalScale=normalScale;
    if(base[0]&&!(spec.texture=RenderLoadTexture(r,base))) { if(error&&cap)snprintf(error,cap,"Cannot load material base texture");return 0; }
    if(normal[0]&&!(spec.normalTexture=RenderLoadTexture(r,normal))) { if(error&&cap)snprintf(error,cap,"Cannot load material normal texture");return 0; }
    if(ao[0]&&!(spec.occlusionTexture=RenderLoadTexture(r,ao))) { if(error&&cap)snprintf(error,cap,"Cannot load material occlusion texture");return 0; }
    if(emissionPath[0]&&!(spec.emissionTexture=RenderLoadTexture(r,emissionPath))) { if(error&&cap)snprintf(error,cap,"Cannot load material emission texture");return 0; }
    if(shaderPath[0]) { RenderReport report; spec.shader=RenderLoadSurfaceShader(r,shaderPath,&report); if(!spec.shader){if(error&&cap)snprintf(error,cap,"%s",report.message);return 0;} }
    SEMaterial h=RenderMaterialCreate(r,spec); if(!h){if(error&&cap)snprintf(error,cap,"Material handle table is full");return 0;}
    for(unsigned i=0;i<uniformCount;i++) {
        MaterialUniform *u=&uniforms[i];bool applied=false;
        switch(u->type) {
            case UNIFORM_FLOAT:applied=RenderMaterialSetFloat(r,h,u->name,u->value.x);break;
            case UNIFORM_INT:applied=RenderMaterialSetInt(r,h,u->name,(int)u->value.x);break;
            case UNIFORM_VEC2:applied=RenderMaterialSetVector2(r,h,u->name,(Vector2){u->value.x,u->value.y});break;
            case UNIFORM_VEC3:applied=RenderMaterialSetVector3(r,h,u->name,(Vector3){u->value.x,u->value.y,u->value.z});break;
            case UNIFORM_VEC4:applied=RenderMaterialSetVector4(r,h,u->name,u->value);break;
            case UNIFORM_TEXTURE:{SETexture tex=RenderLoadTexture(r,u->texturePath);applied=tex&&RenderMaterialSetTexture(r,h,u->name,tex);break;}
        }
        if(!applied){RenderMaterialRelease(r,h);if(error&&cap)snprintf(error,cap,"Could not restore custom shader uniform '%s'",u->name);return 0;}
    }
    return h;
}
static bool Visible(RenderConfig cfg,Camera3D cam,Vector3 p,float radius) {
    Vector3 f=Vector3Normalize(Vector3Subtract(cam.target,cam.position));
    Vector3 right=Vector3Normalize(Vector3CrossProduct(f,cam.up));
    Vector3 up=Vector3CrossProduct(right,f),d=Vector3Subtract(p,cam.position);
    if(Vector3Length(d)-radius>cfg.maxDistance) return false;
    if(!cfg.frustumCulling || cam.projection!=CAMERA_PERSPECTIVE) return true;
    float z=Vector3DotProduct(d,f); if(z< -radius) return false;
    float ty=tanf(cam.fovy*DEG2RAD*0.5f),tx=ty*(float)GetScreenWidth()/fmaxf(1,GetScreenHeight());
    return fabsf(Vector3DotProduct(d,up))<=z*ty+radius*sqrtf(1+ty*ty) &&
           fabsf(Vector3DotProduct(d,right))<=z*tx+radius*sqrtf(1+tx*tx);
}
typedef struct {
    Matrix matrix; SETransform local; MaterialSpec material; SEMaterial instance; Shape shape;
    bool root, drawn;
} DrawItem;
static bool SameMaterial(MaterialSpec a,MaterialSpec b) {
    return a.color.r==b.color.r && a.color.g==b.color.g && a.color.b==b.color.b &&
        a.color.a==b.color.a && a.roughness==b.roughness && a.metallic==b.metallic &&
        a.emission==b.emission && a.texture==b.texture &&
        a.normalTexture==b.normalTexture && a.occlusionTexture==b.occlusionTexture && a.shader==b.shader;
}
static void DrawOne(Renderer *r,DrawItem *item) {
    Matrix m=item->matrix;
    /* R3D's capsule starts at Y=0; the engine's capsule is centered. */
    if(item->shape==SE_CAPSULE) m=MatrixMultiply(MatrixTranslate(0,-0.25f,0),m);
    R3D_Material material=MakeMaterial(r,item->material); MaterialEntry *entry=GetMaterial(r,item->instance);
    if(entry&&entry->alias) material.shader=entry->alias;
    R3D_DrawMeshPro(r->shapes[item->shape],material,m);
    item->drawn=true; r->stats.drawCalls++;
}
void RenderWorld(Renderer *r,World *w,Camera3D cam) {
    if(!r || !r->active || !w) return;
    DrawItem items[CAP]; int count=0;
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; if(!s->used || s->hidden) continue;
        Entity e=MakeId(w,i); Matrix m=WorldMatrix(w,e);
        Vector3 p=Vector3Transform((Vector3){0},m);
        float radius=0.5f*sqrtf(3*(m.m0*m.m0+m.m1*m.m1+m.m2*m.m2+
            m.m4*m.m4+m.m5*m.m5+m.m6*m.m6+m.m8*m.m8+m.m9*m.m9+m.m10*m.m10));
        if(!Visible(r->config,cam,p,radius)) { r->stats.culled++; continue; }
        if(s->shape<0 || s->shape>SE_CAPSULE) continue;
        unsigned affecting=0;
        for(int li=0;li<64;li++) {
            LightEntry *light=&r->dynamicLights[li]; if(!light->used||!light->enabled) continue;
            float distance=Vector3Distance(light->spec.position,p);
            if(distance>light->spec.range+radius) r->frameCulledLightPairs++;
            else if(++affecting>(unsigned)RenderGetCapabilities(r).maxLightsPerMesh) r->frameLightOverflow++;
        }
        MaterialSpec spec=MaterialDefault(s->color);
        Binding *b=&r->bindings[i]; SEMaterial instance=0;
        if(b->id==e && b->world==w) {
            spec=b->mat;
            instance=b->material;
            /* A binding refers to a reusable material handle, so edits made
               after binding must be visible on the next frame. */
            MaterialEntry *live=GetMaterial(r,instance);
            if(live) spec=live->spec;
        }
        items[count++]=(DrawItem){m,s->local,spec,instance,s->shape,!s->parent,false};
        r->stats.submitted++;
    }
    for(int i=0;i<count;i++) {
        DrawItem *first=&items[i]; if(first->drawn) continue;
        if(!r->instancing || !first->root || first->shape==SE_CAPSULE ||
           first->local.scale.x<=0 || first->local.scale.y<=0 || first->local.scale.z<=0) {
            DrawOne(r,first); continue;
        }
        Vector3 positions[CAP],scales[CAP]; Quaternion rotations[CAP]; int indices[CAP],n=0;
        for(int j=i;j<count;j++) {
            DrawItem *v=&items[j]; Vector3 scale=v->local.scale;
            if(v->drawn || !v->root || v->shape!=first->shape || scale.x<=0 || scale.y<=0 ||
               scale.z<=0 || v->instance!=first->instance || !SameMaterial(v->material,first->material)) continue;
            indices[n]=j; positions[n]=v->local.position; scales[n]=scale;
            rotations[n]=QuaternionFromMatrix(MatrixRotateXYZ(Vector3Scale(v->local.rotation,DEG2RAD))); n++;
        }
        if(n<2 || r->batchCursor>=CAP) { DrawOne(r,first); continue; }
        int batch=r->batchCursor++;
        if(batch==r->batchCount) {
            r->batches[batch]=R3D_LoadInstanceBuffer(n,R3D_INSTANCE_POSITION|R3D_INSTANCE_ROTATION|R3D_INSTANCE_SCALE);
            r->batchCount++;
        } else if(r->batches[batch].capacity<n) R3D_ResizeInstanceBuffer(&r->batches[batch],n,false);
        R3D_InstanceBuffer buf=r->batches[batch];
        if(!buf.buffers[0] || buf.capacity<n) { DrawOne(r,first); continue; }
        R3D_UploadInstances(buf,R3D_INSTANCE_POSITION,0,n,positions,true);
        R3D_UploadInstances(buf,R3D_INSTANCE_ROTATION,0,n,rotations,true);
        R3D_UploadInstances(buf,R3D_INSTANCE_SCALE,0,n,scales,true);
        R3D_Material material=MakeMaterial(r,first->material); MaterialEntry *entry=GetMaterial(r,first->instance);
        if(entry&&entry->alias) material.shader=entry->alias;
        R3D_DrawMeshInstanced(r->shapes[first->shape],material,buf,n);
        for(int j=0;j<n;j++) items[indices[j]].drawn=true;
        r->stats.drawCalls++;
    }
}
RenderStats RenderGetStats(Renderer *r) { return r?r->stats:(RenderStats){0}; }
RenderCapabilities RenderGetCapabilities(Renderer *r) {
    (void)r; return (RenderCapabilities){"R3D 0.10.0 + SE rendering extensions",true,true,true,true,true,true,true,64,8,8,true,true};
}
RenderDiagnostics RenderGetDiagnostics(Renderer *r) {
    RenderDiagnostics d={0}; if(!r) return d;
    for(int i=0;i<64;i++) if(r->dynamicLights[i].used&&r->dynamicLights[i].enabled) d.activeLights++;
    d.lightOverflow=r->lightOverflow+r->frameLightOverflow; d.culledLights=r->frameCulledLightPairs;
    for(int i=0;i<32;i++) if(r->surface[i].shader) d.liveSurfaceShaders++;
    for(int i=0;i<32;i++) if(r->screen[i].used) { d.liveScreenShaders++; if(r->screen[i].enabled)d.activeScreenShaders++; }
    for(int i=0;i<128;i++) if(r->materials[i].used) d.liveMaterials++;
    d.liveTextures=(unsigned)r->textureCount; d.liveModels=(unsigned)r->modelCount;
    for(int i=0;i<16;i++) if(r->assets[i]) d.liveGlbAssets++;
    d.shaderCompileFailures=r->shaderCompileFailures;
    d.activeShadowMaps=R3D_IsShadowEnabled(r->sun)?r->settings.shadowCascadeCount:0u;
    for(int i=0;i<8;i++) { if(r->environments[i].used)d.liveEnvironmentMaps++; if(r->probes[i].used&&R3D_IsProbeActive(r->probes[i].probe))d.activeProbes++; }
    return d;
}

SETexture RenderLoadTexture(Renderer *r,const char *path) {
    if(!r || !path || strlen(path)>=256) return 0;
    for(int i=0;i<r->textureCount;i++) if(!strcmp(path,r->textures[i].path)) return i+1;
    if(r->textureCount==RES_CAP) return 0;
    Image image=LoadImage(path); if(!IsImageValid(image)) return 0;
    TextureEntry t={0}; t.color=UploadImage(image,true);
    t.data=UploadImage(image,false); UnloadImage(image);
    if(!t.color.id || !t.data.id) {
        if(t.color.id) R3D_UnloadTexture(t.color);
        if(t.data.id) R3D_UnloadTexture(t.data);
        return 0;
    }
    strcpy(t.path,path); int i=r->textureCount++; r->textures[i]=t; return i+1;
}
bool RenderTextureSetSampling(Renderer *r,SETexture handle,TextureFilter filter,TextureWrap wrap) {
    Texture2D color=Resolve(r,handle,true),data=Resolve(r,handle,false);if(!color.id||!data.id)return false;
    if(filter<TEXTURE_FILTER_POINT||filter>TEXTURE_FILTER_ANISOTROPIC_16X||wrap<TEXTURE_WRAP_REPEAT||wrap>TEXTURE_WRAP_MIRROR_CLAMP)return false;
    SetTextureFilter(color,filter);if(data.id!=color.id)SetTextureFilter(data,filter);
    SetTextureWrap(color,wrap);if(data.id!=color.id)SetTextureWrap(data,wrap);return true;
}
static R3D_Mesh RayMesh(Mesh m) {
    R3D_Mesh empty={0};
    if(!m.vertices || m.vertexCount<=0 || m.triangleCount<=0) return empty;
    int count=m.triangleCount*3;
    R3D_MeshData d=R3D_LoadMeshData(m.vertexCount,count);
    if(!d.vertices || !d.indices) { R3D_UnloadMeshData(d); return empty; }
    d.vertexCount=m.vertexCount; d.indexCount=count;
    for(int i=0;i<m.vertexCount;i++) {
        Vector3 p={m.vertices[3*i],m.vertices[3*i+1],m.vertices[3*i+2]};
        Vector3 n=m.normals?(Vector3){m.normals[3*i],m.normals[3*i+1],m.normals[3*i+2]}:(Vector3){0,1,0};
        Vector2 uv=m.texcoords?(Vector2){m.texcoords[2*i],m.texcoords[2*i+1]}:(Vector2){0};
        d.vertices[i]=R3D_MakeVertex(p,uv,n,(Vector4){1,0,0,1},WHITE);
    }
    for(int i=0;i<count;i++) d.indices[i]=m.indices?m.indices[i]:(unsigned)i;
    R3D_GenMeshDataTangents(&d,R3D_PRIMITIVE_TRIANGLES);
    R3D_Mesh result=R3D_LoadMesh(R3D_PRIMITIVE_TRIANGLES,d,NULL);
    R3D_UnloadMeshData(d); return result;
}
RenderModel RenderLoadModel(Renderer *r,const char *path) {
    if(!r || !path || strlen(path)>=256) return 0;
    for(int i=0;i<r->modelCount;i++) if(!strcmp(path,r->models[i].path)) return i+1;
    if(r->modelCount==RES_CAP) return 0;
    Model model=LoadModel(path);
    if(model.meshCount<=0) { UnloadModel(model); return 0; }
    ModelEntry entry={0}; entry.meshes=calloc(model.meshCount,sizeof(R3D_Mesh));
    if(!entry.meshes) { UnloadModel(model); return 0; }
    for(int i=0;i<model.meshCount;i++) {
        entry.meshes[i]=RayMesh(model.meshes[i]);
        if(!R3D_IsMeshValid(entry.meshes[i])) {
            for(int k=0;k<i;k++) R3D_UnloadMesh(entry.meshes[k]);
            free(entry.meshes); UnloadModel(model); return 0;
        }
        entry.count++;
    }
    UnloadModel(model); strcpy(entry.path,path);
    int index=r->modelCount++; r->models[index]=entry; return index+1;
}
void RenderModelDraw(Renderer *r,RenderModel id,SETransform t,MaterialSpec mat) {
    if(!r || !r->active || !id || id>(unsigned)r->modelCount) return;
    ModelEntry *m=&r->models[id-1]; Matrix pose=Pose(t); R3D_Material material=MakeMaterial(r,mat);
    for(int i=0;i<m->count;i++) { R3D_DrawMeshPro(m->meshes[i],material,pose); r->stats.drawCalls++; }
}

static Matrix NodeMatrix(cgltf_node *node) {
    float a[16]; cgltf_node_transform_world(node,a);
    return (Matrix){a[0],a[4],a[8],a[12],a[1],a[5],a[9],a[13],
                    a[2],a[6],a[10],a[14],a[3],a[7],a[11],a[15]};
}
static bool InScene(cgltf_data *d,cgltf_node *n) {
    if(!d->scene) return true;
    int depth=0; while(n->parent && depth++<1024) n=n->parent;
    for(cgltf_size i=0;i<d->scene->nodes_count;i++) if(d->scene->nodes[i]==n) return true;
    return false;
}
static R3D_Mesh ImportMesh(cgltf_primitive *p,bool *ok) {
    cgltf_accessor *pos=NULL,*norm=NULL,*uv=NULL,*color=NULL;
    for(cgltf_size i=0;i<p->attributes_count;i++) {
        cgltf_attribute a=p->attributes[i];
        if(a.type==cgltf_attribute_type_position) pos=a.data;
        if(a.type==cgltf_attribute_type_normal) norm=a.data;
        if(a.type==cgltf_attribute_type_texcoord && a.index==0) uv=a.data;
        if(a.type==cgltf_attribute_type_color && a.index==0) color=a.data;
    }
    R3D_Mesh empty={0}; *ok=false;
    if(!pos || !norm || !uv) return empty;
    int count=(int)(p->indices?p->indices->count:pos->count);
    R3D_MeshData d=R3D_LoadMeshData((int)pos->count,count);
    if(!d.vertices || !d.indices) { R3D_UnloadMeshData(d); return empty; }
    d.vertexCount=(int)pos->count; d.indexCount=count;
    bool valid=true;
    for(int i=0;valid && i<d.vertexCount;i++) {
        float a[3],b[3],c[2];
        valid=cgltf_accessor_read_float(pos,i,a,3) && cgltf_accessor_read_float(norm,i,b,3) &&
              cgltf_accessor_read_float(uv,i,c,2);
        if(valid) {
            for(int j=0;j<3;j++) if(!isfinite(a[j]) || !isfinite(b[j])) valid=false;
            for(int j=0;j<2;j++) if(!isfinite(c[j])) valid=false;
        }
        Color tint=WHITE;
        if(color) {
            float rgba[4]={1,1,1,1};
            if(!cgltf_accessor_read_float(color,i,rgba,color->type==cgltf_type_vec3?3:4)) valid=false;
            tint=(Color){(unsigned char)(255*Unit(rgba[0])),(unsigned char)(255*Unit(rgba[1])),
                         (unsigned char)(255*Unit(rgba[2])),(unsigned char)(255*Unit(rgba[3]))};
        }
        if(valid) d.vertices[i]=R3D_MakeVertex((Vector3){a[0],a[1],a[2]},(Vector2){c[0],c[1]},
            (Vector3){b[0],b[1],b[2]},(Vector4){1,0,0,1},tint);
    }
    for(int i=0;valid && i<count;i++) {
        cgltf_size index=p->indices?cgltf_accessor_read_index(p->indices,i):(cgltf_size)i;
        if(index>=pos->count) valid=false; else d.indices[i]=(uint32_t)index;
    }
    R3D_Mesh result={0};
    if(valid) {
        R3D_GenMeshDataTangents(&d,R3D_PRIMITIVE_TRIANGLES);
        result=R3D_LoadMesh(R3D_PRIMITIVE_TRIANGLES,d,NULL);
        *ok=R3D_IsMeshValid(result);
    }
    R3D_UnloadMeshData(d); return result;
}
static Color FactorColor(const float *f) {
    return (Color){(unsigned char)(255*powf(Unit(f[0]),1/2.2f)),
        (unsigned char)(255*powf(Unit(f[1]),1/2.2f)),
        (unsigned char)(255*powf(Unit(f[2]),1/2.2f)),255};
}
static int ImageIndex(cgltf_data *d,cgltf_texture_view v) {
    return v.texture && v.texture->image?(int)cgltf_image_index(d,v.texture->image):-1;
}
static Texture2D ColorImage(Asset *a,Image *images,int index) {
    if(index<0) return (Texture2D){0};
    if(!a->colors[index].id) a->colors[index]=UploadImage(images[index],true);
    return a->colors[index];
}
/* Pack separate glTF occlusion and metallic/roughness images into R3D's ORM. */
static Texture2D PackORM(Asset *a,Image *images,int ao,int mr,int material) {
    if(ao<0 && mr<0) return (Texture2D){0};
    if(ao==mr) return a->images[ao];
    int w=mr>=0?images[mr].width:images[ao].width;
    int h=mr>=0?images[mr].height:images[ao].height;
    Image ai={0},mi={0};
    if(ao>=0) { ai=ImageCopy(images[ao]); ImageResize(&ai,w,h); ImageFormat(&ai,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8); }
    if(mr>=0) { mi=ImageCopy(images[mr]); ImageResize(&mi,w,h); ImageFormat(&mi,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8); }
    Image packed=GenImageColor(w,h,WHITE);
    if(!IsImageValid(packed) || (ao>=0 && !IsImageValid(ai)) || (mr>=0 && !IsImageValid(mi))) {
        if(ai.data) UnloadImage(ai);
        if(mi.data) UnloadImage(mi);
        if(packed.data) UnloadImage(packed);
        return (Texture2D){0};
    }
    Color *dst=packed.data,*ap=ai.data,*mp=mi.data;
    for(int i=0;i<w*h;i++) { dst[i].r=ap?ap[i].r:255; dst[i].g=mp?mp[i].g:255; dst[i].b=mp?mp[i].b:255; }
    a->packed[material]=UploadImage(packed,false);
    UnloadImage(packed); if(ai.data) UnloadImage(ai); if(mi.data) UnloadImage(mi);
    return a->packed[material];
}
static void DestroyAsset(Asset *a) {
    if(!a) return;
    for(int i=0;i<a->meshCount;i++) R3D_UnloadMesh(a->meshes[i]);
    for(int i=0;i<a->imageCount;i++) {
        if(a->images[i].id) R3D_UnloadTexture(a->images[i]);
        if(a->colors[i].id) R3D_UnloadTexture(a->colors[i]);
    }
    for(int i=0;i<a->materialCount;i++) if(a->packed[i].id) R3D_UnloadTexture(a->packed[i]);
    free(a->meshes); free(a->keys); free(a->instances); free(a->materials); free(a);
}
static bool ImportAsset(Asset *a,cgltf_data *d) {
    a->meshes=calloc(1024,sizeof(*a->meshes)); a->keys=calloc(1024,sizeof(*a->keys));
    a->instances=calloc(2048,sizeof(*a->instances));
    a->materials=calloc(d->materials_count?d->materials_count:1,sizeof(*a->materials));
    if(!a->meshes || !a->keys || !a->instances || !a->materials) return false;
    Image images[64]={{0}}; bool ok=true;
    a->imageCount=(int)d->images_count; a->materialCount=(int)d->materials_count;
    for(int i=0;i<a->imageCount && ok;i++) {
        cgltf_buffer_view *v=d->images[i].buffer_view;
        images[i]=LoadImageFromMemory(GLBImageFormat(&d->images[i]),cgltf_buffer_view_data(v),(int)v->size);
        if(!IsImageValid(images[i])) { ok=false; break; }
        a->images[i]=UploadImage(images[i],false);
        if(!a->images[i].id) ok=false;
    }
    for(int i=0;i<a->materialCount && ok;i++) {
        cgltf_material *m=&d->materials[i]; cgltf_pbr_metallic_roughness *p=&m->pbr_metallic_roughness;
        R3D_Material out=R3D_GetDefaultMaterial();
        out.albedo.color=FactorColor(p->base_color_factor);
        out.albedo.color.a=(unsigned char)(255*Unit(p->base_color_factor[3]));
        out.cullMode=m->double_sided?R3D_CULL_NONE:R3D_CULL_BACK;
        out.unlit=m->unlit;
        out.alphaCutoff=m->alpha_mode==cgltf_alpha_mode_mask?m->alpha_cutoff:0.0f;
        out.transparencyMode=m->alpha_mode==cgltf_alpha_mode_blend?R3D_TRANSPARENCY_ALPHA:R3D_TRANSPARENCY_DISABLED;
        if(m->alpha_mode==cgltf_alpha_mode_opaque) out.albedo.color.a=255;
        out.albedo.texture=ColorImage(a,images,ImageIndex(d,p->base_color_texture));
        int normal=ImageIndex(d,m->normal_texture);
        if(normal>=0) out.normal.texture=a->images[normal];
        out.normal.scale=m->normal_texture.scale;
        int ao=ImageIndex(d,m->occlusion_texture),mr=ImageIndex(d,p->metallic_roughness_texture);
        out.orm.texture=PackORM(a,images,ao,mr,i);
        if((ao>=0 || mr>=0) && !out.orm.texture.id) { ok=false; break; }
        out.orm.occlusion=ao>=0?m->occlusion_texture.scale:0;
        out.orm.roughness=p->roughness_factor; out.orm.metalness=p->metallic_factor;
        int emission=ImageIndex(d,m->emissive_texture);
        out.emission.texture=ColorImage(a,images,emission);
        out.emission.color=FactorColor(m->emissive_factor);
        out.emission.energy=m->has_emissive_strength?m->emissive_strength.emissive_strength:1;
        if((p->base_color_texture.texture && !out.albedo.texture.id) ||
           (emission>=0 && !out.emission.texture.id)) { ok=false; break; }
        a->materials[i]=out;
    }
    for(int i=0;i<a->imageCount;i++) if(images[i].data) UnloadImage(images[i]);
    if(!ok) return false;
    for(cgltf_size n=0;n<d->nodes_count;n++) {
        cgltf_node *node=&d->nodes[n];
        if(!node->mesh || !InScene(d,node)) continue;
        for(cgltf_size j=0;j<node->mesh->primitives_count;j++) {
            cgltf_primitive *p=&node->mesh->primitives[j];
            if(a->instanceCount>=2048) return false;
            int k=0; while(k<a->meshCount && a->keys[k]!=p) k++;
            if(k==a->meshCount) {
                if(k>=1024) return false;
                a->meshes[k]=ImportMesh(p,&ok); if(!ok) return false;
                a->keys[k]=p; a->meshCount++;
            }
            R3D_Material mat=R3D_GetDefaultMaterial();
            mat.orm.roughness=1; mat.orm.metalness=1;
            if(p->material) mat=a->materials[cgltf_material_index(d,p->material)];
            unsigned materialIndex=p->material?(unsigned)cgltf_material_index(d,p->material):UINT_MAX;
            unsigned primitiveIndex=(unsigned)a->instanceCount;
            a->instances[a->instanceCount++]=(Instance){a->meshes[k],NodeMatrix(node),mat,materialIndex,primitiveIndex};
        }
    }
    return a->instanceCount>0;
}
GLBAssetID RenderLoadGLB(Renderer *r,const char *path,GLBReport *report) {
    GLBReport local={0}; if(!report) report=&local; *report=(GLBReport){0};
    if(!r || !path || strlen(path)>=512) { strcpy(report->message,"Invalid renderer or path"); return 0; }
    int slot=-1;
    for(int i=0;i<16;i++) {
        if(r->assets[i] && !strcmp(r->assets[i]->path,path)) {
            r->assets[i]->refs++; *report=r->assets[i]->report; strcpy(report->message,"Cached GLB");
            return (r->generation[i]<<8)|(unsigned)(i+1);
        }
        if(!r->assets[i] && slot<0) slot=i;
    }
    if(slot<0) { strcpy(report->message,"GLB cache full"); return 0; }
    cgltf_data *d=GLBOpen(path,report); if(!d) return 0;
    Asset *a=calloc(1,sizeof(*a));
    if(!a || !ImportAsset(a,d)) {
        GLBClose(d); DestroyAsset(a); report->ok=false;
        strcpy(report->message,"R3D import failed or asset exceeds limits"); return 0;
    }
    GLBClose(d); free(a->keys); a->keys=NULL; strcpy(a->path,path); a->refs=1; a->report=*report;
    r->assets[slot]=a; if(++r->generation[slot]>0x001fffffu) r->generation[slot]=1;
    return (r->generation[slot]<<8)|(unsigned)(slot+1);
}
SETexture RenderGLBTexture(Renderer *r,GLBAssetID id,int index) {
    int slot; Asset *a=FindAsset(r,id,&slot);
    if(!a || index<0 || index>=a->imageCount) return 0;
    /* A borrowed image may be used as either color or linear data. */
    if(!a->colors[index].id) {
        cgltf_data *d=GLBOpen(a->path,NULL);
        if(!d || index>=(int)d->images_count) { GLBClose(d); return 0; }
        cgltf_buffer_view *v=d->images[index].buffer_view;
        Image image=LoadImageFromMemory(GLBImageFormat(&d->images[index]),cgltf_buffer_view_data(v),(int)v->size);
        if(IsImageValid(image)) {
            a->colors[index]=UploadImage(image,true);
            UnloadImage(image);
        }
        GLBClose(d);
        if(!a->colors[index].id) return 0;
    }
    return 0x80000000u|(r->generation[slot]<<10)|((unsigned)slot<<6)|(unsigned)index;
}
void RenderReleaseGLB(Renderer *r,GLBAssetID id) {
    int slot; Asset *a=FindAsset(r,id,&slot); if(!a) return;
    if(--a->refs==0) { DestroyAsset(a); r->assets[slot]=NULL; }
}
void RenderDrawGLB(Renderer *r,GLBAssetID id,SETransform t) {
    Asset *a=FindAsset(r,id,NULL); if(!a || !r->active) return;
    Matrix root=Pose(t);
    for(int i=0;i<a->instanceCount;i++) {
        Instance *v=&a->instances[i];
        R3D_DrawMeshPro(v->mesh,v->material,MatrixMultiply(v->node,root)); r->stats.drawCalls++;
    }
}
void RenderDestroy(Renderer *r) {
    if(!r) return;
    if(r->active) RenderEnd(r);
    for(int i=0;i<r->batchCount;i++) if(r->batches[i].buffers[0]) R3D_UnloadInstanceBuffer(r->batches[i]);
    for(int i=0;i<16;i++) DestroyAsset(r->assets[i]);
    for(int i=0;i<128;i++) if(r->materials[i].used&&r->materials[i].alias) R3D_UnloadSurfaceShader(r->materials[i].alias);
    for(int stage=0;stage<4;stage++)R3D_SetScreenShaderChain((R3D_ScreenShaderStage)stage,NULL,0);
    for(int i=0;i<32;i++)if(r->screen[i].used)R3D_UnloadScreenShader(r->screen[i].shader);
    for(int i=0;i<32;i++) if(r->surface[i].shader) R3D_UnloadSurfaceShader(r->surface[i].shader);
    for(int i=0;i<64;i++) if(r->dynamicLights[i].used&&r->dynamicLights[i].light>=0) R3D_DestroyLight(r->dynamicLights[i].light);
    for(int i=0;i<8;i++) { if(r->probes[i].used)R3D_DestroyProbe(r->probes[i].probe); if(r->environments[i].used){R3D_UnloadAmbientMap(r->environments[i].ambient);R3D_UnloadCubemap(r->environments[i].sky);} }
    for(int i=0;i<4;i++) { R3D_UnloadMesh(r->shapes[i]); R3D_DestroyLight(r->local[i]); }
    R3D_DestroyLight(r->sun);
    for(int i=0;i<r->textureCount;i++) {
        R3D_UnloadTexture(r->textures[i].color); R3D_UnloadTexture(r->textures[i].data);
    }
    for(int i=0;i<r->modelCount;i++) {
        for(int j=0;j<r->models[i].count;j++) R3D_UnloadMesh(r->models[i].meshes[j]);
        free(r->models[i].meshes);
    }
    R3D_Close(); owner=NULL; free(r);
}
