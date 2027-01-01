#include "se/render.h"
#include "glb.h"
#include "se/asset.h"
#include "internal.h"
#include "render_shaders.h"
#include "rlgl.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

#define RES_CAP 32
typedef struct { char path[256]; Texture2D tex; } TextureEntry;
typedef struct { char path[256]; Model model; } ModelEntry;
typedef struct { Entity id; World *world; MaterialSpec mat; SEMaterial material; } Binding;
typedef struct { Vector3 pos,dir; Color color; float power,range,inner,outer; bool spot; } Lamp;
typedef struct GLBAsset GLBAsset;
struct Renderer {
    GLBAsset *assets[16];
    unsigned assetGeneration[16];
    RenderConfig config; RenderSettings settings;
    Shader shader;
    Model shapes[4];
    TextureEntry textures[RES_CAP]; ModelEntry models[RES_CAP];
    int textureCount,modelCount;
    Binding bindings[CAP];
    SunSpec sun; Color ambient,fogColor; float ambientPower,fogStart,fogEnd;
    bool fog;
    Lamp lamps[4];
    int eye,dir,sunColor,ambientLoc,props,fogLoc,fogColorLoc,fogRange,lighting,mapFlags,emissiveColor,mapEmission,materialFlags;
    int posLoc[4],colorLoc[4],dirLoc[4],coneLoc[4];
    RenderStats stats;
    bool viewportActive;
    MaterialSpec savedMaterials[128]; unsigned materialGeneration[128]; bool materialUsed[128];
    LocalLightSpec dynamicLightSpecs[4]; unsigned lightGeneration[4]; bool lightUsed[4],lightEnabled[4],lightSpot[4];
};
static float Unit(float x) { return fmaxf(0,fminf(1,x)); }
static Vector3 RGB(Color c,float p) { return (Vector3){c.r*p/255.0f,c.g*p/255.0f,c.b*p/255.0f}; }
static Mesh CapsuleMesh(void) {
    Mesh m=GenMeshSphere(0.25f,16,20);
    for(int i=0;i<m.vertexCount;i++) {
        float y=m.vertices[i*3+1];
        m.vertices[i*3+1]+=y>=0?0.25f:-0.25f;
    }
    UpdateMeshBuffer(m,0,m.vertices,m.vertexCount*3*(int)sizeof(float),0);
    return m;
}
static Mesh CylinderMesh(void) {
    Mesh m=GenMeshCylinder(0.5f,1,20);
    for(int i=0;i<m.vertexCount;i++) m.vertices[i*3+1]-=0.5f;
    UpdateMeshBuffer(m,0,m.vertices,m.vertexCount*3*(int)sizeof(float),0);
    return m;
}
static void Attach(Renderer *r,Model *m) {
    for(int i=0;i<m->materialCount;i++) m->materials[i].shader=r->shader;
}
RenderConfig RenderDefaults(void) { return (RenderConfig){100,true,true}; }
RenderSettings RenderSettingsDefaults(void) { return (RenderSettings){.quality=RENDER_QUALITY_BALANCED,.resolutionScale=1.0f,.lighting=true,.shadowResolution=1024,.shadowDepthBias=0.0008f,.shadowSlopeBias=0.002f,.shadowSoftness=2,.shadowOpacity=1,.shadowDistance=80,.shadowCascadeCount=1,.shadowCascadeSplit=0.25f,.ssaoSampleCount=8,.ssaoRadius=0.8f,.ssaoBias=0.03f,.ssaoIntensity=1,.ssaoPower=1,.tonemap=RENDER_TONEMAP_LINEAR,.exposure=1,.tonemapWhite=1,.autoExposureMinEV=-1,.autoExposureMaxEV=1,.adaptationToBright=0.5f,.adaptationToDark=1,.bloomMode=RENDER_BLOOM_SCREEN,.bloomThreshold=1,.bloomSoftThreshold=0.5f,.bloomIntensity=0.05f,.bloomLevels=0.5f,.bloomFilterRadius=1}; }
RenderSettings RenderGetSettings(Renderer *r) { return r?r->settings:RenderSettingsDefaults(); }
bool RenderSetSettings(Renderer *r,RenderSettings s) { if(!r||s.quality<RENDER_QUALITY_LOW||s.quality>RENDER_QUALITY_HIGH||s.resolutionScale!=1.0f||s.shadows||s.ssao||s.bloom||s.ibl||s.ssr||s.shadowCascadeCount!=1||s.tonemap!=RENDER_TONEMAP_LINEAR||s.exposure!=1.0f||s.tonemapWhite!=1.0f||s.autoExposure)return false;r->settings=s;r->config.lighting=s.lighting;return true; }
RenderCapabilities RenderGetCapabilities(Renderer *r) { (void)r; return (RenderCapabilities){"raylib fallback",false,false,false,false,false,false,false,4,4,0,false,false}; }
RenderDiagnostics RenderGetDiagnostics(Renderer *r) { RenderDiagnostics d={0}; if(r) { for(int i=0;i<4;i++) if(r->lightUsed[i]&&r->lightEnabled[i])d.activeLights++; for(int i=0;i<128;i++)if(r->materialUsed[i])d.liveMaterials++; d.liveTextures=r->textureCount;d.liveModels=r->modelCount; } return d; }
void RenderBackground(Renderer *r,Color c) { (void)r; (void)c; /* ClearBackground supplies the raylib background. */ }
void RenderSetInstancing(Renderer *r,bool enabled) { (void)r; (void)enabled; }
bool RenderSupportsInstancing(void) { return false; }
MaterialSpec MaterialDefault(Color c) { return (MaterialSpec){.color=c,.roughness=0.65f,.normalScale=1.0f}; }
MaterialSpec MaterialMetal(Color c) { return (MaterialSpec){.color=c,.roughness=0.28f,.metallic=1.0f,.normalScale=1.0f}; }
MaterialSpec MaterialMatte(Color c) { return (MaterialSpec){.color=c,.roughness=0.95f,.normalScale=1.0f}; }
Renderer *RenderCreate(RenderConfig config) {
    if(!IsWindowReady()) return NULL;
    Renderer *r=calloc(1,sizeof(*r)); if(!r) return NULL;
    r->config=config; r->settings=RenderSettingsDefaults();r->settings.lighting=config.lighting; if(r->config.maxDistance<=0) r->config.maxDistance=100;
    r->shader=LoadShaderFromMemory(renderVS,renderFS);
    if(r->shader.id==rlGetShaderIdDefault()) { free(r); return NULL; }
    r->shader.locs[SHADER_LOC_MATRIX_MODEL]=GetShaderLocation(r->shader,"matModel");
    r->shader.locs[SHADER_LOC_MATRIX_NORMAL]=GetShaderLocation(r->shader,"matNormal");
    r->shapes[0]=LoadModelFromMesh(GenMeshCube(1,1,1));
    r->shapes[1]=LoadModelFromMesh(GenMeshSphere(0.5f,16,24));
    r->shapes[2]=LoadModelFromMesh(CylinderMesh());
    r->shapes[3]=LoadModelFromMesh(CapsuleMesh());
    for(int i=0;i<4;i++) Attach(r,&r->shapes[i]);
    r->sun=(SunSpec){{-0.5f,-1,-0.4f},{255,240,215,255},2.0f};
    r->ambient=(Color){190,210,235,255}; r->ambientPower=0.35f;
    r->shader.locs[SHADER_LOC_MAP_METALNESS]=GetShaderLocation(r->shader,"texture1");
    r->shader.locs[SHADER_LOC_MAP_EMISSION]=GetShaderLocation(r->shader,"texture5");
    r->emissiveColor=GetShaderLocation(r->shader,"emissiveColor");
    r->mapEmission=GetShaderLocation(r->shader,"mapEmission");
    r->materialFlags=GetShaderLocation(r->shader,"materialFlags");
    r->shader.locs[SHADER_LOC_MAP_NORMAL]=GetShaderLocation(r->shader,"texture2");
    r->shader.locs[SHADER_LOC_MAP_OCCLUSION]=GetShaderLocation(r->shader,"texture4");
    r->mapFlags=GetShaderLocation(r->shader,"mapFlags");
    r->eye=GetShaderLocation(r->shader,"eye");
    r->dir=GetShaderLocation(r->shader,"sunDir");
    r->sunColor=GetShaderLocation(r->shader,"sunColor");
    r->ambientLoc=GetShaderLocation(r->shader,"ambient");
    r->props=GetShaderLocation(r->shader,"props");
    r->fogLoc=GetShaderLocation(r->shader,"fogOn");
    r->fogColorLoc=GetShaderLocation(r->shader,"fogColor");
    r->fogRange=GetShaderLocation(r->shader,"fogRange");
    r->lighting=GetShaderLocation(r->shader,"lighting");
    for(int i=0;i<4;i++) {
        r->posLoc[i]=GetShaderLocation(r->shader,TextFormat("lightPos[%i]",i));
        r->colorLoc[i]=GetShaderLocation(r->shader,TextFormat("lightColor[%i]",i));
        r->dirLoc[i]=GetShaderLocation(r->shader,TextFormat("lightDir[%i]",i));
        r->coneLoc[i]=GetShaderLocation(r->shader,TextFormat("cones[%i]",i));
    }
    return r;
}
void RenderConfigure(Renderer *r,RenderConfig config) {
    if(!r) return;
    if(config.maxDistance<=0) config.maxDistance=100;
    r->config=config;r->settings.lighting=config.lighting;
}
static void DestroyGLBAsset(GLBAsset *a);
void RenderDestroy(Renderer *r) {
    if(!r) return;
    for(int i=0;i<16;i++) if(r->assets[i]) DestroyGLBAsset(r->assets[i]);
    for(int i=0;i<4;i++) UnloadModel(r->shapes[i]);
    for(int i=0;i<r->modelCount;i++) UnloadModel(r->models[i].model);
    for(int i=0;i<r->textureCount;i++) UnloadTexture(r->textures[i].tex);
    UnloadShader(r->shader); free(r);
}
void RenderSun(Renderer *r,SunSpec s) {
    if(!r) return;
    if(Vector3LengthSqr(s.direction)>0.0001f) r->sun.direction=Vector3Normalize(s.direction);
    else s.direction=r->sun.direction;
    r->sun=s; r->sun.intensity=fmaxf(0,s.intensity);
}
void RenderAmbient(Renderer *r,Color c,float p) { if(r) { r->ambient=c; r->ambientPower=fmaxf(0,p); } }
static void LampSet(Renderer *r,int i,LocalLightSpec s,bool spot) {
    if(!r || i<0 || i>=4) return;
    float inner=Unit(s.innerAngle/90)*90,outer=Unit(s.outerAngle/90)*90;
    if(outer<=inner) outer=fminf(90,inner+0.1f);
    r->lamps[i]=(Lamp){s.position,Vector3Normalize(s.direction),s.color,
        fmaxf(0,s.intensity),fmaxf(0,s.range),inner,outer,spot};
}
void RenderPoint(Renderer *r,int i,LocalLightSpec s) { LampSet(r,i,s,false); }
void RenderSpot(Renderer *r,int i,LocalLightSpec s) { LampSet(r,i,s,true); }
void RenderLightOff(Renderer *r,int i) { if(r && i>=0 && i<4) r->lamps[i]=(Lamp){0}; }
void RenderFog(Renderer *r,Color c,float a,float b) {
    if(r && b>a) { r->fog=true; r->fogColor=c; r->fogStart=a; r->fogEnd=b; }
}
void RenderFogOff(Renderer *r) { if(r) r->fog=false; }

static unsigned MatIndex(SEMaterial h) { unsigned i=h&255u; return i&&i<=128?i-1:128; }
SEMaterial RenderMaterialCreate(Renderer *r,MaterialSpec spec) {
    if(!r||spec.shader) return 0;
    for(unsigned i=0;i<128;i++) if(!r->materialUsed[i]) { r->materialUsed[i]=true; if(++r->materialGeneration[i]==0)r->materialGeneration[i]=1; r->savedMaterials[i]=spec; return (r->materialGeneration[i]<<8)|(i+1); }
    return 0;
}
static bool RayMat(Renderer *r,SEMaterial h,unsigned *i) { unsigned n=MatIndex(h); if(!r||n>=128||!r->materialUsed[n]||r->materialGeneration[n]!=(h>>8))return false; if(i)*i=n;return true; }
SEMaterial RenderMaterialClone(Renderer *r,SEMaterial h) { unsigned i; return RayMat(r,h,&i)?RenderMaterialCreate(r,r->savedMaterials[i]):0; }
bool RenderMaterialRelease(Renderer *r,SEMaterial h) { unsigned i; if(!RayMat(r,h,&i))return false; r->materialUsed[i]=false;return true; }
bool RenderMaterialSetSpec(Renderer *r,SEMaterial h,MaterialSpec spec) { unsigned i; if(spec.shader||!RayMat(r,h,&i))return false;r->savedMaterials[i]=spec;return true; }
bool RenderMaterialGetSpec(Renderer *r,SEMaterial h,MaterialSpec *out) { unsigned i;if(!out||!RayMat(r,h,&i))return false;*out=r->savedMaterials[i];return true; }
bool RenderMaterialSetShader(Renderer *r,SEMaterial h,SESurfaceShader shader) { (void)r;(void)h;(void)shader;return false; }
bool RenderMaterialSetFloat(Renderer *r,SEMaterial h,const char *n,float v) { (void)r;(void)h;(void)n;(void)v;return false; }
bool RenderMaterialSetInt(Renderer *r,SEMaterial h,const char *n,int v) { (void)r;(void)h;(void)n;(void)v;return false; }
bool RenderMaterialSetVector2(Renderer *r,SEMaterial h,const char *n,Vector2 v) { (void)r;(void)h;(void)n;(void)v;return false; }
bool RenderMaterialSetVector3(Renderer *r,SEMaterial h,const char *n,Vector3 v) { (void)r;(void)h;(void)n;(void)v;return false; }
bool RenderMaterialSetVector4(Renderer *r,SEMaterial h,const char *n,Vector4 v) { (void)r;(void)h;(void)n;(void)v;return false; }
bool RenderMaterialSetTexture(Renderer *r,SEMaterial h,const char *n,SETexture t) { (void)r;(void)h;(void)n;(void)t;return false; }
bool RenderDrawGLBMaterialSlot(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { (void)r;(void)id;(void)index;(void)t;(void)h;return false; }
bool RenderDrawGLBWithMaterialSlotOverride(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { (void)r;(void)id;(void)index;(void)t;(void)h;return false; }
bool RenderDrawGLBPrimitiveMaterial(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { (void)r;(void)id;(void)index;(void)t;(void)h;return false; }
bool RenderDrawGLBWithPrimitiveOverride(Renderer *r,unsigned int id,unsigned index,SETransform t,SEMaterial h) { (void)r;(void)id;(void)index;(void)t;(void)h;return false; }
bool RenderMaterialSave(Renderer *r,SEMaterial h,const char *path,char *error,size_t cap) {
    unsigned i; if(!RayMat(r,h,&i)||!path) { if(error&&cap)snprintf(error,cap,"Invalid material or path");return false; }
    MaterialSpec m=r->savedMaterials[i];
    SETexture handles[4]={m.texture,m.normalTexture,m.occlusionTexture,m.emissionTexture};const char *paths[4]={NULL,NULL,NULL,NULL};
    for(int k=0;k<4;k++)if(handles[k]){if(handles[k]&0x80000000u||handles[k]>(unsigned)r->textureCount){if(error&&cap)snprintf(error,cap,"Fallback material cannot serialize embedded GLB texture handles");return false;}paths[k]=r->textures[handles[k]-1].path;}
    FILE *f=fopen(path,"w"); if(!f){if(error&&cap)snprintf(error,cap,"Cannot open material file");return false;}
    int ok=fprintf(f,"SE_MATERIAL 4\n%u %u %u %u %.9g %.9g %.9g %.9g\n",m.color.r,m.color.g,m.color.b,m.color.a,m.roughness,m.metallic,m.emission,m.normalScale)>0;
    for(int k=0;ok&&k<3;k++)ok=fprintf(f,"%s\n",paths[k]?paths[k]:"-")>0;
    if(ok)ok=fprintf(f,"-\n%s\n0\n",paths[3]?paths[3]:"-")>0;
    if(fclose(f))ok=0;
    if(error&&cap)snprintf(error,cap,"%s",ok?"":"Material write failed");
    return ok!=0;
}
SEMaterial RenderMaterialLoad(Renderer *r,const char *path,char *error,size_t cap) {
    FILE *f=path?fopen(path,"r"):NULL;if(!r||!f){if(error&&cap)snprintf(error,cap,"Cannot open material file");return 0;}
    char magic[32],paths[5][1024]={{0}};int version=0;unsigned cr,cg,cb,ca;float rough,metal,emission,normalScale=1;
    bool ok=fscanf(f,"%31s %d",magic,&version)==2&&!strcmp(magic,"SE_MATERIAL")&&(version==2||version==3||version==4);
    if(ok&&version>=4)ok=fscanf(f,"%u %u %u %u %f %f %f %f",&cr,&cg,&cb,&ca,&rough,&metal,&emission,&normalScale)==8;
    else if(ok)ok=fscanf(f,"%u %u %u %u %f %f %f",&cr,&cg,&cb,&ca,&rough,&metal,&emission)==7;
    int ch=fgetc(f);if(ch=='\r')ch=fgetc(f);if(ch!='\n')ok=false;
    int pathCount=version>=4?5:4;for(int k=0;k<pathCount&&ok;k++){if(!fgets(paths[k],sizeof(paths[k]),f))ok=false;else{size_t n=strlen(paths[k]);while(n&&(paths[k][n-1]=='\n'||paths[k][n-1]=='\r'))paths[k][--n]=0;}}
    unsigned uniforms=0;if(ok&&version>=3){if(fscanf(f,"%u",&uniforms)!=1||uniforms!=0)ok=false;}
    fclose(f);if(!ok||cr>255||cg>255||cb>255||ca>255){if(error&&cap)snprintf(error,cap,"Material file malformed or unsupported by raylib fallback");return 0;}
    MaterialSpec m=MaterialDefault((Color){cr,cg,cb,ca});m.roughness=rough;m.metallic=metal;m.emission=emission;m.normalScale=normalScale;
    int pathIndex[4]={0,1,2,4};SETexture *target[4]={&m.texture,&m.normalTexture,&m.occlusionTexture,&m.emissionTexture};for(int k=0;k<4;k++)if(paths[pathIndex[k]][0]&&strcmp(paths[pathIndex[k]],"-")){*target[k]=RenderLoadTexture(r,paths[pathIndex[k]]);if(!*target[k]){if(error&&cap)snprintf(error,cap,"Cannot load material texture: %s",paths[pathIndex[k]]);return 0;}}
    return RenderMaterialCreate(r,m);
}
SESurfaceShader RenderLoadSurfaceShader(Renderer *r,const char *path,RenderReport *report) { (void)r;(void)path;if(report){report->ok=false;snprintf(report->message,sizeof(report->message),"Custom surface shaders are unsupported by the raylib fallback");}return 0; }
bool RenderReleaseSurfaceShader(Renderer *r,SESurfaceShader h) { (void)r;(void)h;return false; }
unsigned RenderSurfaceShaderPropertyCount(Renderer *r,SESurfaceShader h) { (void)r;(void)h;return 0; }
bool RenderSurfaceShaderPropertyGet(Renderer *r,SESurfaceShader h,unsigned i,RenderShaderProperty *out) { (void)r;(void)h;(void)i;(void)out;return false; }
bool RenderReloadSurfaceShader(Renderer *r,SESurfaceShader h,RenderReport *report) { (void)r;(void)h;if(report){report->ok=false;snprintf(report->message,sizeof(report->message),"Custom surface shaders are unsupported by the raylib fallback");}return false; }
SEScreenShader RenderLoadScreenShader(Renderer *r,const char *path,RenderScreenStage stage,int order,RenderReport *report) { (void)r;(void)path;(void)stage;(void)order;if(report){report->ok=false;snprintf(report->message,sizeof(report->message),"Custom screen shaders are unsupported by the raylib fallback");}return 0; }
bool RenderScreenShaderSetEnabled(Renderer *r,SEScreenShader h,bool enabled) { (void)r;(void)h;(void)enabled;return false; }
bool RenderScreenShaderSetOrder(Renderer *r,SEScreenShader h,int order) { (void)r;(void)h;(void)order;return false; }
bool RenderScreenShaderSetStage(Renderer *r,SEScreenShader h,RenderScreenStage stage) { (void)r;(void)h;(void)stage;return false; }
bool RenderScreenShaderSetFloat(Renderer *r,SEScreenShader h,const char *name,float value) { (void)r;(void)h;(void)name;(void)value;return false; }
bool RenderScreenShaderSetInt(Renderer *r,SEScreenShader h,const char *name,int value) { (void)r;(void)h;(void)name;(void)value;return false; }
bool RenderScreenShaderSetVector2(Renderer *r,SEScreenShader h,const char *name,Vector2 value) { (void)r;(void)h;(void)name;(void)value;return false; }
bool RenderScreenShaderSetVector3(Renderer *r,SEScreenShader h,const char *name,Vector3 value) { (void)r;(void)h;(void)name;(void)value;return false; }
bool RenderScreenShaderSetVector4(Renderer *r,SEScreenShader h,const char *name,Vector4 value) { (void)r;(void)h;(void)name;(void)value;return false; }
bool RenderScreenShaderSetTexture(Renderer *r,SEScreenShader h,const char *name,SETexture texture) { (void)r;(void)h;(void)name;(void)texture;return false; }
bool RenderScreenShaderRelease(Renderer *r,SEScreenShader h) { (void)r;(void)h;return false; }
SEEnvironment RenderLoadEnvironment(Renderer *r,const char *source,const char *cache,RenderReport *report) { (void)r;(void)source;(void)cache;if(report){report->ok=false;snprintf(report->message,sizeof(report->message),"Environment lighting is unsupported by the raylib fallback");}return 0; }
bool RenderSetEnvironment(Renderer *r,SEEnvironment h,float intensity,float rotation) { (void)r;(void)h;(void)intensity;(void)rotation;return false; }
bool RenderSaveEnvironmentCache(Renderer *r,SEEnvironment h,const char *path,RenderReport *report) { (void)r;(void)h;(void)path;if(report){report->ok=false;snprintf(report->message,sizeof(report->message),"Environment cache is unsupported by the raylib fallback");}return false; }
bool RenderReleaseEnvironment(Renderer *r,SEEnvironment h) { (void)r;(void)h;return false; }
SEProbe RenderProbeCreate(Renderer *r,Vector3 p,float range,bool illumination,bool reflections) { (void)r;(void)p;(void)range;(void)illumination;(void)reflections;return 0; }
bool RenderProbeSetActive(Renderer *r,SEProbe h,bool active) { (void)r;(void)h;(void)active;return false; }
bool RenderProbeSetPosition(Renderer *r,SEProbe h,Vector3 p) { (void)r;(void)h;(void)p;return false; }
bool RenderProbeSetRange(Renderer *r,SEProbe h,float range) { (void)r;(void)h;(void)range;return false; }
bool RenderProbeSetFalloff(Renderer *r,SEProbe h,float falloff) { (void)r;(void)h;(void)falloff;return false; }
bool RenderProbeSetShadows(Renderer *r,SEProbe h,bool enabled) { (void)r;(void)h;(void)enabled;return false; }
bool RenderProbeSetDynamic(Renderer *r,SEProbe h,bool enabled) { (void)r;(void)h;(void)enabled;return false; }
bool RenderProbeRefresh(Renderer *r,SEProbe h) { (void)r;(void)h;return false; }
bool RenderProbeRelease(Renderer *r,SEProbe h) { (void)r;(void)h;return false; }
void RenderBindMaterialInstance(Renderer *r,World *w,Entity e,SEMaterial h) {
    unsigned i;
    if(!r||!w||!RayMat(r,h,&i))return;
    RenderBindMaterial(r,w,e,r->savedMaterials[i]);
    unsigned slot=e&65535u;
    if(slot&&slot<=CAP) r->bindings[slot-1].material=h;
}
void RenderModelDrawMaterial(Renderer *r,RenderModel id,SETransform t,SEMaterial h) { unsigned i;if(RayMat(r,h,&i))RenderModelDraw(r,id,t,r->savedMaterials[i]); }
void RenderDrawGLBMaterial(Renderer *r,unsigned int id,SETransform t,SEMaterial h) { (void)r;(void)id;(void)t;(void)h; }
SELight RenderLightCreate(Renderer *r,bool spot,LocalLightSpec spec,int priority) { (void)priority;if(!r)return 0;for(unsigned i=0;i<4;i++)if(!r->lightUsed[i]){r->lightUsed[i]=r->lightEnabled[i]=true;r->lightSpot[i]=spot;r->dynamicLightSpecs[i]=spec;if(++r->lightGeneration[i]==0)r->lightGeneration[i]=1;LampSet(r,(int)i,spec,spot);return(r->lightGeneration[i]<<8)|(i+1);}return 0; }
static bool RayLight(Renderer*r,SELight h,unsigned *i){unsigned n=h&255u;if(!r||!n||n>4||!r->lightUsed[n-1]||r->lightGeneration[n-1]!=(h>>8))return false;if(i)*i=n-1;return true;}
bool RenderLightUpdate(Renderer*r,SELight h,LocalLightSpec spec,int priority){(void)priority;unsigned i;if(!RayLight(r,h,&i))return false;r->dynamicLightSpecs[i]=spec;LampSet(r,(int)i,spec,r->lightSpot[i]);return true;}
bool RenderLightSetEnabled(Renderer*r,SELight h,bool enabled){unsigned i;if(!RayLight(r,h,&i))return false;r->lightEnabled[i]=enabled;if(enabled)LampSet(r,(int)i,r->dynamicLightSpecs[i],r->lightSpot[i]);else RenderLightOff(r,(int)i);return true;}
bool RenderLightRelease(Renderer*r,SELight h){unsigned i;if(!RayLight(r,h,&i))return false;r->lightUsed[i]=false;RenderLightOff(r,(int)i);return true;}
SETexture RenderLoadTexture(Renderer *r,const char *path) {
    if(!r || !path || strlen(path)>=256) return 0;
    for(int i=0;i<r->textureCount;i++) if(!strcmp(path,r->textures[i].path)) return i+1;
    if(r->textureCount==RES_CAP) return 0;
    Texture2D tex=LoadTexture(path); if(!tex.id) return 0;
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex,TEXTURE_FILTER_BILINEAR);
    int i=r->textureCount++; strcpy(r->textures[i].path,path); r->textures[i].tex=tex; return i+1;
}
RenderModel RenderLoadModel(Renderer *r,const char *path) {
    if(!r || !path || strlen(path)>=256) return 0;
    for(int i=0;i<r->modelCount;i++) if(!strcmp(path,r->models[i].path)) return i+1;
    if(r->modelCount==RES_CAP) return 0;
    Model m=LoadModel(path); if(m.meshCount<=0) { UnloadModel(m); return 0; }
    Attach(r,&m);
    int i=r->modelCount++; strcpy(r->models[i].path,path); r->models[i].model=m; return i+1;
}
void RenderBindMaterial(Renderer *r,World *w,Entity e,MaterialSpec m) {
    if(!r || !GetSlot(w,e)) return;
    r->bindings[(e&65535u)-1]=(Binding){e,w,m,0};
}
void RenderUnbindMaterial(Renderer *r,Entity e) {
    unsigned i=e&65535u; if(r && i && i<=CAP && r->bindings[i-1].id==e) r->bindings[i-1]=(Binding){0};
}
static void Uniforms(Renderer *r,Camera3D cam) {
    Shader s=r->shader;
    Vector3 dir=Vector3Normalize(r->sun.direction),sun=RGB(r->sun.color,r->sun.intensity);
    Vector3 amb=RGB(r->ambient,r->ambientPower),fog=RGB(r->fogColor,1);
    float range[2]={r->fogStart,r->fogEnd},on=r->fog?1.0f:0.0f,lit=r->config.lighting?1.0f:0.0f;
    SetShaderValue(s,r->eye,&cam.position,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->dir,&dir,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->sunColor,&sun,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->ambientLoc,&amb,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->fogLoc,&on,SHADER_UNIFORM_FLOAT);
    SetShaderValue(s,r->fogColorLoc,&fog,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->fogRange,range,SHADER_UNIFORM_VEC2);
    SetShaderValue(s,r->lighting,&lit,SHADER_UNIFORM_FLOAT);
    for(int i=0;i<4;i++) {
        Lamp l=r->lamps[i]; float p[4]={l.pos.x,l.pos.y,l.pos.z,l.range};
        Vector3 c=RGB(l.color,l.power);
        float cones[2]={l.spot?cosf(l.inner*DEG2RAD):-1.0f,cosf(l.outer*DEG2RAD)};
        SetShaderValue(s,r->posLoc[i],p,SHADER_UNIFORM_VEC4);
        SetShaderValue(s,r->colorLoc[i],&c,SHADER_UNIFORM_VEC3);
        SetShaderValue(s,r->dirLoc[i],&l.dir,SHADER_UNIFORM_VEC3);
        SetShaderValue(s,r->coneLoc[i],cones,SHADER_UNIFORM_VEC2);
    }
}
typedef struct { Texture2D tex[5]; Vector3 emission,flags; bool doubleSided; } DrawMaps;
static Texture2D ResolveTexture(Renderer *r,SETexture id);
static void DrawMapped(Renderer *r,Model *m,Matrix matrix,MaterialSpec mat,const DrawMaps *maps) {
    Vector3 props={Unit(mat.roughness),Unit(mat.metallic),fmaxf(0,mat.emission)};
    SetShaderValue(r->shader,r->props,&props,SHADER_UNIFORM_VEC3);
    Texture2D base=ResolveTexture(r,mat.texture),normal=ResolveTexture(r,mat.normalTexture);
    Texture2D occlusion=ResolveTexture(r,mat.occlusionTexture);
    Texture2D emissionTexture=ResolveTexture(r,mat.emissionTexture);
    float flags[2]={normal.id?1.0f:0.0f,occlusion.id?1.0f:0.0f};
    Vector3 mapFlags={flags[0],flags[1],0};
    Vector3 emission={0}; float hasEmission=emissionTexture.id?1.0f:0.0f;
    if(maps) {
        mapFlags=(Vector3){maps->tex[1].id?1:0,maps->tex[2].id?1:0,maps->tex[3].id?1:0};
        emission=maps->emission; hasEmission=maps->tex[4].id?1.0f:0.0f;
    }
    SetShaderValue(r->shader,r->mapFlags,&mapFlags,SHADER_UNIFORM_VEC3);
    SetShaderValue(r->shader,r->emissiveColor,&emission,SHADER_UNIFORM_VEC3);
    SetShaderValue(r->shader,r->mapEmission,&hasEmission,SHADER_UNIFORM_FLOAT);
    Vector3 materialFlags=maps?maps->flags:(Vector3){0};
    SetShaderValue(r->shader,r->materialFlags,&materialFlags,SHADER_UNIFORM_VEC3);
    m->transform=matrix;
    for(int i=0;i<m->materialCount;i++) {
        m->materials[i].maps[MATERIAL_MAP_METALNESS].texture=maps?maps->tex[3]:(Texture2D){0};
        m->materials[i].maps[MATERIAL_MAP_EMISSION].texture=maps?maps->tex[4]:emissionTexture;
        m->materials[i].maps[MATERIAL_MAP_NORMAL].texture=normal;
        m->materials[i].maps[MATERIAL_MAP_OCCLUSION].texture=occlusion;
        if(maps) {
            m->materials[i].maps[MATERIAL_MAP_NORMAL].texture=maps->tex[1];
            m->materials[i].maps[MATERIAL_MAP_OCCLUSION].texture=maps->tex[2];
        }
        m->materials[i].maps[MATERIAL_MAP_DIFFUSE].color=mat.color;
        m->materials[i].maps[MATERIAL_MAP_DIFFUSE].texture=maps && maps->tex[0].id?maps->tex[0]:
            base.id?base:(Texture2D){rlGetTextureIdDefault(),1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    }
    if(maps && maps->doubleSided) rlDisableBackfaceCulling();
    if(materialFlags.x==2) { BeginBlendMode(BLEND_ALPHA); rlDisableDepthMask(); }
    DrawModel(*m,(Vector3){0},1,WHITE);
    if(materialFlags.x==2) { rlEnableDepthMask(); EndBlendMode(); }
    if(maps && maps->doubleSided) rlEnableBackfaceCulling();
    r->stats.drawCalls+=m->meshCount;
}
static void Draw(Renderer *r,Model *m,Matrix matrix,MaterialSpec mat) {
    DrawMapped(r,m,matrix,mat,NULL);
}
void RenderPrepare(Renderer *r,Camera3D cam) { if(r) Uniforms(r,cam); }
void RenderBegin(Renderer *r,Camera3D cam) {
    if(r) r->stats=(RenderStats){0};
    BeginMode3D(cam); RenderPrepare(r,cam);
}
void RenderBeginViewport(Renderer *r,Camera3D cam,Rectangle viewport) {
    if(!r || viewport.width<=0 || viewport.height<=0) return;
    r->stats=(RenderStats){0}; BeginScissorMode((int)viewport.x,(int)viewport.y,(int)viewport.width,(int)viewport.height);
    BeginMode3D(cam); RenderPrepare(r,cam); r->viewportActive=true;
}
void RenderEnd(Renderer *r) { EndMode3D(); if(r && r->viewportActive) { EndScissorMode(); r->viewportActive=false; } }
const char *RenderBackendName(void) { return "raylib forward"; }
static bool Visible(Renderer *r,Camera3D cam,Vector3 p,float radius) {
    Vector3 f=Vector3Normalize(Vector3Subtract(cam.target,cam.position));
    Vector3 right=Vector3Normalize(Vector3CrossProduct(f,cam.up));
    Vector3 up=Vector3CrossProduct(right,f),d=Vector3Subtract(p,cam.position);
    if(Vector3Length(d)-radius>r->config.maxDistance) return false;
    if(!r->config.frustumCulling || cam.projection!=CAMERA_PERSPECTIVE) return true;
    float z=Vector3DotProduct(d,f); if(z< -radius) return false;
    float tanY=tanf(cam.fovy*DEG2RAD*0.5f);
    float aspect=(float)GetScreenWidth()/fmaxf(1,(float)GetScreenHeight());
    /* Conservative sphere-to-plane tests. */
    float ty=tanY,tx=tanY*aspect;
    if(fabsf(Vector3DotProduct(d,up))>z*ty+radius*sqrtf(1+ty*ty)) return false;
    if(fabsf(Vector3DotProduct(d,right))>z*tx+radius*sqrtf(1+tx*tx)) return false;
    return true;
}
void RenderWorld(Renderer *r,World *w,Camera3D cam) {
    if(!r || !w) return;
    Uniforms(r,cam);
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; if(!s->used || s->hidden) continue;
        Entity e=MakeId(w,i); Matrix m=WorldMatrix(w,e);
        Vector3 p=Vector3Transform((Vector3){0},m);
        /* Frobenius norm bounds all scales, including inherited shear. */
        float radius=0.5f*sqrtf(3.0f*(m.m0*m.m0+m.m1*m.m1+m.m2*m.m2+
            m.m4*m.m4+m.m5*m.m5+m.m6*m.m6+m.m8*m.m8+m.m9*m.m9+m.m10*m.m10));
        if(!Visible(r,cam,p,radius)) { r->stats.culled++; continue; }
        MaterialSpec mat=MaterialDefault(s->color);
        Binding *b=&r->bindings[i];
        if(b->id==e && b->world==w) {
            mat=b->mat;
            unsigned materialIndex;
            if(b->material && RayMat(r,b->material,&materialIndex)) mat=r->savedMaterials[materialIndex];
        }
        int shape=(int)s->shape; if(shape<0 || shape>3) continue;
        Draw(r,&r->shapes[shape],m,mat); r->stats.submitted++;
    }
}
void RenderModelDraw(Renderer *r,RenderModel id,SETransform t,MaterialSpec mat) {
    if(!r || !id || id>(unsigned)r->modelCount) return;
    Matrix m=MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),
        MatrixRotateXYZ(Vector3Scale(t.rotation,DEG2RAD))),MatrixTranslate(t.position.x,t.position.y,t.position.z));
    Draw(r,&r->models[id-1].model,m,mat);
}
RenderStats RenderGetStats(Renderer *r) { return r?r->stats:(RenderStats){0}; }

typedef struct {
    int model;
    Matrix node;
    MaterialSpec material;
    DrawMaps maps;
} GLBInstance;
struct GLBAsset {
    char path[512];
    unsigned refs;
    GLBReport report;
    Model *models;
    cgltf_primitive **keys;
    int modelCount, instanceCount, imageCount;
    GLBInstance *instances;
    Texture2D images[64];
};
static void DestroyGLBAsset(GLBAsset *a) {
    if(!a) return;
    for(int i=0;i<a->modelCount;i++) UnloadModel(a->models[i]);
    for(int i=0;i<a->imageCount;i++) if(a->images[i].id) UnloadTexture(a->images[i]);
    free(a->models); free(a->keys); free(a->instances); free(a);
}
static Matrix NodeMatrix(cgltf_node *node) {
    float a[16]; cgltf_node_transform_world(node,a);
    return (Matrix){a[0],a[4],a[8],a[12],a[1],a[5],a[9],a[13],
                    a[2],a[6],a[10],a[14],a[3],a[7],a[11],a[15]};
}
static bool InScene(cgltf_data *d,cgltf_node *n) {
    if(!d->scene) return true;
    int depth=0;
    while(n->parent && depth++<1024) n=n->parent;
    for(cgltf_size i=0;i<d->scene->nodes_count;i++) if(d->scene->nodes[i]==n) return true;
    return false;
}
static Texture2D ImageFor(cgltf_data *d,GLBAsset *a,cgltf_texture_view v) {
    if(!v.texture || !v.texture->image) return (Texture2D){0};
    cgltf_size i=cgltf_image_index(d,v.texture->image);
    return i<(cgltf_size)a->imageCount?a->images[i]:(Texture2D){0};
}
static Color FactorColor(const float *f) {
    return (Color){(unsigned char)(255*powf(Unit(f[0]),1/2.2f)),
        (unsigned char)(255*powf(Unit(f[1]),1/2.2f)),
        (unsigned char)(255*powf(Unit(f[2]),1/2.2f)),(unsigned char)(255*Unit(f[3]))};
}
static Mesh ImportMesh(cgltf_primitive *p,bool *ok) {
    Mesh m={0}; cgltf_accessor *pos=NULL,*normal=NULL,*uv=NULL,*color=NULL;
    for(cgltf_size k=0;k<p->attributes_count;k++) {
        cgltf_attribute *a=&p->attributes[k];
        if(a->type==cgltf_attribute_type_position) pos=a->data;
        if(a->type==cgltf_attribute_type_normal) normal=a->data;
        if(a->type==cgltf_attribute_type_texcoord && a->index==0) uv=a->data;
        if(a->type==cgltf_attribute_type_color && a->index==0) color=a->data;
    }
    if(!pos || !normal || !uv) { *ok=false; return m; }
    cgltf_size count=p->indices?p->indices->count:pos->count;
    if(count%3 || count>3000000 || !count) { *ok=false; return m; }
    m.vertexCount=(int)pos->count; m.triangleCount=(int)(count/3);
    m.vertices=MemAlloc(m.vertexCount*3*sizeof(float));
    m.normals=MemAlloc(m.vertexCount*3*sizeof(float));
    m.texcoords=MemAlloc(m.vertexCount*2*sizeof(float));
    m.indices=MemAlloc((unsigned int)count*sizeof(unsigned short));
    if(color) m.colors=MemAlloc(m.vertexCount*4);
    if(!m.vertices || !m.normals || !m.texcoords || !m.indices || (color && !m.colors)) *ok=false;
    for(int i=0;*ok && i<m.vertexCount;i++) {
        *ok=cgltf_accessor_read_float(pos,i,m.vertices+3*i,3) &&
            cgltf_accessor_read_float(normal,i,m.normals+3*i,3) &&
            cgltf_accessor_read_float(uv,i,m.texcoords+2*i,2);
        if(*ok) {
            for(int j=0;j<3;j++) if(!isfinite(m.vertices[3*i+j]) || !isfinite(m.normals[3*i+j])) *ok=false;
            for(int j=0;j<2;j++) if(!isfinite(m.texcoords[2*i+j])) *ok=false;
        }
        if(*ok && color) {
            float rgba[4]={1,1,1,1};
            *ok=cgltf_accessor_read_float(color,i,rgba,color->type==cgltf_type_vec3?3:4);
            if(*ok) for(int j=0;j<4;j++) m.colors[4*i+j]=(unsigned char)(255*Unit(rgba[j]));
        }
    }
    for(cgltf_size i=0;*ok && i<count;i++) {
        cgltf_size index=p->indices?cgltf_accessor_read_index(p->indices,i):i;
        if(index>=pos->count) { *ok=false; break; }
        m.indices[i]=(unsigned short)index;
    }
    if(*ok) UploadMesh(&m,false);
    else { MemFree(m.vertices); MemFree(m.normals); MemFree(m.texcoords); MemFree(m.indices); MemFree(m.colors); m=(Mesh){0}; }
    return m;
}
static bool ImportAsset(Renderer *r,GLBAsset *a,cgltf_data *d) {
    a->models=calloc(1024,sizeof(Model)); a->keys=calloc(1024,sizeof(*a->keys));
    a->instances=calloc(2048,sizeof(*a->instances));
    if(!a->models || !a->keys || !a->instances) return false;
    a->imageCount=(int)d->images_count;
    for(int i=0;i<a->imageCount;i++) {
        cgltf_buffer_view *v=d->images[i].buffer_view;
        Image img=LoadImageFromMemory(GLBImageFormat(&d->images[i]),cgltf_buffer_view_data(v),(int)v->size);
        if(!img.data || img.width>4096 || img.height>4096) { if(img.data) UnloadImage(img); return false; }
        a->images[i]=LoadTextureFromImage(img); UnloadImage(img);
        if(!a->images[i].id) return false;
        GenTextureMipmaps(&a->images[i]); SetTextureFilter(a->images[i],TEXTURE_FILTER_BILINEAR);
    }
    for(cgltf_size n=0;n<d->nodes_count;n++) {
        cgltf_node *node=&d->nodes[n];
        if(!node->mesh || !InScene(d,node)) continue;
        for(cgltf_size k=0;k<node->mesh->primitives_count;k++) {
            cgltf_primitive *p=&node->mesh->primitives[k];
            if(a->instanceCount>=2048) return false;
            int index=0; while(index<a->modelCount && a->keys[index]!=p) index++;
            if(index==a->modelCount) {
                if(index>=1024) return false;
                bool ok=true; Mesh mesh=ImportMesh(p,&ok); if(!ok) return false;
                a->models[index]=LoadModelFromMesh(mesh); Attach(r,&a->models[index]);
                a->keys[index]=p; a->modelCount++;
            }
            GLBInstance *inst=&a->instances[a->instanceCount++];
            inst->model=index; inst->node=NodeMatrix(node);
            inst->material=MaterialDefault(WHITE);
            inst->material.roughness=1.0f; inst->material.metallic=1.0f;
            if(p->material) {
                cgltf_material *m=p->material;
                cgltf_pbr_metallic_roughness *pbr=&m->pbr_metallic_roughness;
                inst->material.color=FactorColor(pbr->base_color_factor);
                inst->material.roughness=pbr->roughness_factor;
                inst->material.metallic=pbr->metallic_factor;
                inst->maps.tex[0]=ImageFor(d,a,pbr->base_color_texture);
                inst->maps.tex[1]=ImageFor(d,a,m->normal_texture);
                inst->maps.tex[2]=ImageFor(d,a,m->occlusion_texture);
                inst->maps.tex[3]=ImageFor(d,a,pbr->metallic_roughness_texture);
                inst->maps.tex[4]=ImageFor(d,a,m->emissive_texture);
                inst->maps.emission=(Vector3){m->emissive_factor[0],m->emissive_factor[1],m->emissive_factor[2]};
                float strength=m->has_emissive_strength?m->emissive_strength.emissive_strength:1;
                inst->maps.emission=Vector3Scale(inst->maps.emission,strength);
                inst->maps.flags=(Vector3){m->alpha_mode==cgltf_alpha_mode_mask?1:
                    m->alpha_mode==cgltf_alpha_mode_blend?2:0,m->alpha_cutoff,m->unlit?1:0};
                inst->maps.doubleSided=m->double_sided;
            }
        }
    }
    return a->instanceCount>0;
}
GLBAssetID RenderLoadGLB(Renderer *r,const char *path,GLBReport *report) {
    GLBReport local={0}; if(!report) report=&local;
    *report=(GLBReport){0};
    if(!r || !path || strlen(path)>=512) {
        strcpy(report->message,"Invalid renderer or path"); return 0;
    }
    int slot=-1;
    for(int i=0;i<16;i++) {
        if(r->assets[i] && !strcmp(r->assets[i]->path,path)) {
            r->assets[i]->refs++; *report=r->assets[i]->report; strcpy(report->message,"Cached GLB");
            return (r->assetGeneration[i]<<8)|(unsigned)(i+1);
        }
        if(!r->assets[i] && slot<0) slot=i;
    }
    if(slot<0) { strcpy(report->message,"GLB cache full"); return 0; }
    cgltf_data *d=GLBOpen(path,report); if(!d) return 0;
    GLBAsset *a=calloc(1,sizeof(*a));
    if(!a || !ImportAsset(r,a,d)) {
        GLBClose(d); DestroyGLBAsset(a);
        report->ok=false; strcpy(report->message,"GPU import failed or asset exceeds limits"); return 0;
    }
    /* Keys were only used for deduplication while cgltf data was alive. */
    free(a->keys); a->keys=NULL;
    GLBClose(d); strcpy(a->path,path); a->refs=1; a->report=*report;
    r->assets[slot]=a;
    if(++r->assetGeneration[slot]==0 || r->assetGeneration[slot]>0x001fffffu) r->assetGeneration[slot]=1;
    return (r->assetGeneration[slot]<<8)|(unsigned)(slot+1);
}
static GLBAsset *AssetFor(Renderer *r,GLBAssetID id,int *slot) {
    unsigned i=(id&255u); if(!r || !i || i>16 || r->assetGeneration[i-1]!=(id>>8)) return NULL;
    if(slot) *slot=(int)i-1;
    return r->assets[i-1];
}
SETexture RenderGLBTexture(Renderer *r,GLBAssetID id,int imageIndex) {
    int slot; GLBAsset *a=AssetFor(r,id,&slot);
    if(!a || imageIndex<0 || imageIndex>=a->imageCount) return 0;
    return 0x80000000u | (r->assetGeneration[slot]<<10) | ((unsigned)slot<<6) | (unsigned)imageIndex;
}
static Texture2D ResolveTexture(Renderer *r,SETexture id) {
    if(!r || !id) return (Texture2D){0};
    if(!(id&0x80000000u)) return id<=(unsigned)r->textureCount?r->textures[id-1].tex:(Texture2D){0};
    unsigned slot=(id>>6)&15u,gen=(id>>10)&0x001fffffu,index=id&63u;
    GLBAsset *a=r->assets[slot];
    return a && r->assetGeneration[slot]==gen && index<(unsigned)a->imageCount?a->images[index]:(Texture2D){0};
}
bool RenderTextureSetSampling(Renderer *r,SETexture handle,TextureFilter filter,TextureWrap wrap) {
    Texture2D texture=ResolveTexture(r,handle);if(!texture.id)return false;
    if(filter<TEXTURE_FILTER_POINT||filter>TEXTURE_FILTER_ANISOTROPIC_16X||wrap<TEXTURE_WRAP_REPEAT||wrap>TEXTURE_WRAP_MIRROR_CLAMP)return false;
    SetTextureFilter(texture,filter);SetTextureWrap(texture,wrap);return true;
}
void RenderReleaseGLB(Renderer *r,GLBAssetID id) {
    int i; GLBAsset *a=AssetFor(r,id,&i); if(!a) return;
    if(--a->refs==0) { DestroyGLBAsset(a); r->assets[i]=NULL; }
}
void RenderDrawGLB(Renderer *r,GLBAssetID id,SETransform t) {
    GLBAsset *a=AssetFor(r,id,NULL); if(!a) return;
    Matrix root=MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),
        MatrixRotateXYZ(Vector3Scale(t.rotation,DEG2RAD))),MatrixTranslate(t.position.x,t.position.y,t.position.z));
    for(int i=0;i<a->instanceCount;i++) {
        GLBInstance *v=&a->instances[i];
        DrawMapped(r,&a->models[v->model],MatrixMultiply(v->node,root),v->material,&v->maps);
    }
}
