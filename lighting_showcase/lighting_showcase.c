#include "se/engine.h"
#include <raymath.h>
#include <math.h>
#include <stdio.h>

static World *world;
static Renderer *renderer;
static SEMaterial materials[24];
static unsigned materialCount;
static SELight movingLight;
static SEEnvironment environment;

static bool MakeStudioPanorama(const char *path) {
    if (FileExists(path)) return true;
    const int w=512,h=256;
    Image image=GenImageColor(w,h,BLACK);
    if(!IsImageValid(image)) return false;
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
        float v=(float)y/(float)(h-1);
        float horizon=expf(-powf((v-0.52f)*7.0f,2.0f));
        Color c={
            (unsigned char)(18.0f+35.0f*horizon+18.0f*(1.0f-v)),
            (unsigned char)(24.0f+48.0f*horizon+22.0f*(1.0f-v)),
            (unsigned char)(34.0f+64.0f*horizon+38.0f*(1.0f-v)),255};
        /* Large bright studio panels produce readable specular reflections. */
        bool panel=(x>46&&x<130&&y>28&&y<44)||(x>224&&x<291&&y>18&&y<33)||(x>378&&x<470&&y>38&&y<52);
        if(panel) c=(Color){235,239,255,255};
        if(y>157) {
            float floorTint=(float)(x%97)/97.0f;
            c=(Color){(unsigned char)(30+10*floorTint),(unsigned char)(35+12*floorTint),(unsigned char)(42+14*floorTint),255};
        }
        ImageDrawPixel(&image,x,y,c);
    }
    bool ok=ExportImage(image,path);UnloadImage(image);return ok;
}

static SEMaterial NewMaterial(MaterialSpec spec) {
    if(materialCount>=sizeof(materials)/sizeof(materials[0])) return 0;
    SEMaterial h=RenderMaterialCreate(renderer,spec);
    if(h) materials[materialCount++]=h;
    return h;
}

static Entity AddCube(const char *name,Vector3 position,Vector3 scale,SEMaterial material) {
    ObjectSpec spec=ObjectDefaults();spec.name=name;spec.transform.position=position;spec.transform.scale=scale;
    Entity e=create.cube(world,spec);if(e&&material)RenderBindMaterialInstance(renderer,world,e,material);return e;
}

static Entity AddSphere(const char *name,Vector3 position,float radius,SEMaterial material) {
    ObjectSpec spec=ObjectDefaults();spec.name=name;spec.transform.position=position;spec.transform.scale=(Vector3){radius*2,radius*2,radius*2};
    Entity e=create.sphere(world,spec);if(e&&material)RenderBindMaterialInstance(renderer,world,e,material);return e;
}

static SELight Point(Vector3 position,Color color,float intensity,float range,int priority) {
    LocalLightSpec spec={.position=position,.direction={0,-1,0},.color=color,.intensity=intensity,.range=range};
    return RenderLightCreate(renderer,false,spec,priority);
}

static SELight Spot(Vector3 position,Vector3 direction,Color color,float intensity,int priority) {
    LocalLightSpec spec={.position=position,.direction=direction,.color=color,.intensity=intensity,.range=14,.innerAngle=20,.outerAngle=33};
    return RenderLightCreate(renderer,true,spec,priority);
}

int main(void) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_WINDOW_MAXIMIZED|FLAG_MSAA_4X_HINT);
    InitWindow(1600,900,"Simple Engine 5.20 | Lighting Study");SetTargetFPS(90);
    renderer=RenderCreate(RenderDefaults());world=WorldCreate();
    if(!renderer||!world){fprintf(stderr,"Renderer or world creation failed.\n");goto cleanup;}

    RenderBackground(renderer,(Color){25,31,42,255});
    RenderSun(renderer,(SunSpec){{-0.45f,-1.0f,-0.30f},{255,239,220,255},1.35f});
    RenderAmbient(renderer,(Color){142,163,191,255},0.20f);
    RenderSettings settings=RenderSettingsDefaults();
    settings.quality=RENDER_QUALITY_HIGH;settings.shadows=true;settings.shadowResolution=2048;
    settings.shadowCascadeCount=2;settings.shadowCascadeSplit=0.28f;settings.shadowDistance=48;
    settings.shadowDepthBias=0.0007f;settings.shadowSlopeBias=0.0018f;settings.shadowSoftness=1.8f;settings.shadowOpacity=0.95f;
    settings.ssao=true;settings.ssaoSampleCount=16;settings.ssaoRadius=0.65f;settings.ssaoIntensity=0.9f;
    settings.ibl=true;settings.ssr=true;settings.ssrMaxRaySteps=48;settings.ssrThickness=0.18f;settings.ssrMaxDistance=12;
    settings.tonemap=RENDER_TONEMAP_ACES;settings.exposure=1.0f;
    settings.bloom=false;settings.bloomThreshold=1.2f;settings.bloomIntensity=0.12f;settings.bloomLevels=0.45f;
    if(!RenderSetSettings(renderer,settings)){fprintf(stderr,"Renderer rejected the high quality settings.\n");goto cleanup;}

    if(!DirectoryExists("build"))MakeDirectory("build");
    const char *panorama="build/lighting_studio.png",*iblCache="build/lighting_studio.seibl";
    if(MakeStudioPanorama(panorama)) {
        RenderReport report;environment=RenderLoadEnvironment(renderer,panorama,iblCache,&report);
        if(environment){RenderSetEnvironment(renderer,environment,0.72f,0.0f);if(!FileExists(iblCache))RenderSaveEnvironmentCache(renderer,environment,iblCache,&report);}
        else TraceLog(LOG_WARNING,"Studio IBL not loaded: %s",report.message);
    }

    SEMaterial floorMat=NewMaterial(MaterialMatte((Color){49,55,64,255}));
    SEMaterial wallMat=NewMaterial(MaterialMatte((Color){76,84,95,255}));
    MaterialSpec chromeSpec=MaterialMetal((Color){205,218,232,255});chromeSpec.roughness=0.12f;
    SEMaterial chrome=NewMaterial(chromeSpec);
    MaterialSpec goldSpec=MaterialMetal((Color){218,157,73,255});goldSpec.roughness=0.24f;
    SEMaterial gold=NewMaterial(goldSpec);
    MaterialSpec ceramicSpec=MaterialDefault((Color){48,118,176,255});ceramicSpec.roughness=0.32f;
    SEMaterial ceramic=NewMaterial(ceramicSpec);
    MaterialSpec copperSpec=MaterialMetal((Color){176,86,47,255});copperSpec.roughness=0.30f;
    SEMaterial copper=NewMaterial(copperSpec);
    MaterialSpec bulbSpec=MaterialDefault((Color){255,183,91,255});bulbSpec.emission=2.8f;
    SEMaterial warmBulb=NewMaterial(bulbSpec);bulbSpec.color=(Color){104,190,255,255};bulbSpec.emission=2.2f;
    SEMaterial coolBulb=NewMaterial(bulbSpec);
    if(!floorMat||!wallMat||!chrome||!gold||!ceramic||!copper||!warmBulb||!coolBulb)goto cleanup;

    AddCube("studio-floor",(Vector3){0,-0.2f,0},(Vector3){24,0.4f,20},floorMat);
    AddCube("rear-wall",(Vector3){0,4.4f,-9.8f},(Vector3){24,9,0.4f},wallMat);
    AddCube("left-wall",(Vector3){-11.8f,4.4f,0},(Vector3){0.4f,9,20},wallMat);
    AddCube("right-wall",(Vector3){11.8f,4.4f,0},(Vector3){0.4f,9,20},wallMat);
    /* Pedestals and varied roughness/metal response make light differences clear. */
    const float xs[4]={-6.0f,-2.0f,2.0f,6.0f};
    SEMaterial sampleMats[4]={chrome,gold,ceramic,copper};
    const char *sampleNames[4]={"polished-chrome","brushed-gold","blue-ceramic","copper"};
    for(int i=0;i<4;i++) {
        AddCube("stone-pedestal",(Vector3){xs[i],0.52f,-1.0f},(Vector3){2.5f,1.0f,2.5f},wallMat);
        AddSphere(sampleNames[i],(Vector3){xs[i],2.05f,-1.0f},1.05f,sampleMats[i]);
        AddCube("shadow-test-block",(Vector3){xs[i]+0.9f,0.75f,-4.1f},(Vector3){0.55f,1.5f,0.55f},sampleMats[i]);
    }
    /* Emissive mesh markers identify the source of warm/cool point lights. */
    AddSphere("warm-light-marker",(Vector3){-7.0f,5.8f,-3.0f},0.23f,warmBulb);
    AddSphere("cool-light-marker",(Vector3){7.0f,5.8f,-3.0f},0.23f,coolBulb);
    AddCube("warm-light-baffle",(Vector3){-7.0f,6.2f,-3.0f},(Vector3){1.5f,0.14f,0.8f},wallMat);
    AddCube("cool-light-baffle",(Vector3){7.0f,6.2f,-3.0f},(Vector3){1.5f,0.14f,0.8f},wallMat);

    SELight warm=Point((Vector3){-7.0f,5.5f,-3.0f},(Color){255,158,74,255},13.0f,13.0f,0);
    SELight cool=Point((Vector3){7.0f,5.5f,-3.0f},(Color){93,170,255,255},12.0f,13.0f,1);
    SELight key=Spot((Vector3){0,8.0f,1.0f},(Vector3){0,-1,-0.45f},(Color){255,239,220,255},18.0f,2);
    SELight rim=Spot((Vector3){0,6.0f,-7.4f},(Vector3){0,-0.45f,1.0f},(Color){176,201,255,255},16.0f,3);
    movingLight=Point((Vector3){0,3.8f,4.0f},(Color){255,95,58,255},8.5f,10.0f,4);
    if(!warm||!cool||!key||!rim||!movingLight)TraceLog(LOG_WARNING,"A local light handle could not be allocated");

    Camera3D camera={.position={0,3.0f,13.5f},.target={0,2.2f,0},.up={0,1,0},.fovy=52,.projection=CAMERA_PERSPECTIVE};
    bool cursorCaptured=true;float elapsed=0;
    DisableCursor();
    while(!WindowShouldClose()) {
        float dt=fminf(GetFrameTime(),0.05f);elapsed+=dt;
        if(IsKeyPressed(KEY_TAB)){cursorCaptured=!cursorCaptured;if(cursorCaptured)DisableCursor();else EnableCursor();}
        if(cursorCaptured)UpdateCamera(&camera,CAMERA_FIRST_PERSON);
        if(movingLight) {
            LocalLightSpec moving={.position={sinf(elapsed*0.65f)*4.5f,3.8f,4.0f},.direction={0,-1,0},.color={255,95,58,255},.intensity=8.5f,.range=10};
            RenderLightUpdate(renderer,movingLight,moving,4);
        }
        if(IsKeyPressed(KEY_T)){settings.shadows=!settings.shadows;RenderSetSettings(renderer,settings);}
        if(IsKeyPressed(KEY_A)){settings.ssao=!settings.ssao;RenderSetSettings(renderer,settings);}
        if(IsKeyPressed(KEY_B)){settings.bloom=!settings.bloom;RenderSetSettings(renderer,settings);}
        if(IsKeyPressed(KEY_R)){settings.ssr=!settings.ssr;RenderSetSettings(renderer,settings);}
        if(IsKeyPressed(KEY_ONE))settings.tonemap=RENDER_TONEMAP_ACES;
        if(IsKeyPressed(KEY_TWO))settings.tonemap=RENDER_TONEMAP_AGX;
        if(IsKeyPressed(KEY_THREE))settings.tonemap=RENDER_TONEMAP_FILMIC;
        if(IsKeyPressed(KEY_ONE)||IsKeyPressed(KEY_TWO)||IsKeyPressed(KEY_THREE))RenderSetSettings(renderer,settings);
        BeginDrawing();ClearBackground((Color){22,28,38,255});
        RenderBegin(renderer,camera);RenderWorld(renderer,world,camera);RenderEnd(renderer);
        DrawRectangle(16,16,690,120,(Color){10,15,23,228});
        DrawText("SIMPLE ENGINE | LIGHTING STUDY",30,25,22,RAYWHITE);
        DrawText("WASD + mouse explore | T shadows | A SSAO | B bloom | R SSR | Tab cursor",30,56,16,(Color){190,215,238,255});
        DrawText(TextFormat("Sun CSM: %s x%u   IBL: %s   SSAO: %s   Bloom: %s   SSR: %s",
            settings.shadows?"on":"off",settings.shadowCascadeCount,environment?"on":"off",
            settings.ssao?"on":"off",settings.bloom?"on":"off",settings.ssr?"on":"off"),30,82,16,(Color){255,207,142,255});
        DrawText("1 ACES | 2 AgX | 3 Filmic | Samples: chrome / gold / ceramic / copper",30,108,15,LIGHTGRAY);
        EndDrawing();
    }
cleanup:
    if(world)WorldDestroy(world);
    for(unsigned i=0;i<materialCount;i++)RenderMaterialRelease(renderer,materials[i]);
    if(environment)RenderReleaseEnvironment(renderer,environment);
    RenderDestroy(renderer);CloseWindow();return 0;
}
