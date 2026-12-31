#include "se/engine.h"
#include <stdio.h>
#include <math.h>

static bool MakePanorama(const char *path) {
    if(FileExists(path)) return true;
    Image image=GenImageColor(512,256,(Color){72,105,150,255});
    if(!IsImageValid(image)) return false;
    for(int y=0;y<256;y++) for(int x=0;x<512;x++) {
        float horizon=1.0f-fabsf((float)y/255.0f-0.48f)*1.7f;
        Color c;
        if(y<125) c=(Color){(unsigned char)(30+80*horizon),(unsigned char)(55+115*horizon),(unsigned char)(100+140*horizon),255};
        else c=(Color){(unsigned char)(26+48*horizon),(unsigned char)(48+62*horizon),(unsigned char)(32+32*horizon),255};
        if(y>124 && ((x/32)%4==1) && y>175 && y<226) c=(Color){(unsigned char)(110+x%90),(unsigned char)(70+x%45),(unsigned char)48,255};
        ImageDrawPixel(&image,x,y,c);
    }
    bool ok=ExportImage(image,path); UnloadImage(image); return ok;
}

int main(void) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(1440,900,"SE 5.14 | HDR and Screen Pass Showcase");
    SetTargetFPS(60); DisableCursor();
    if(!DirectoryExists("build")) MakeDirectory("build");
    const char *panorama="build/ibl_showcase_panorama.png", *cache="build/ibl_showcase.seibl";
    if(!MakePanorama(panorama)) { fprintf(stderr,"Could not create panorama source.\n"); CloseWindow(); return 1; }
    Renderer *renderer=RenderCreate(RenderDefaults()); World *world=WorldCreate();
    if(!renderer||!world) { WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 2; }

    RenderReport report;
    SEEnvironment env=RenderLoadEnvironment(renderer,panorama,cache,&report);
    if(!env) { fprintf(stderr,"Environment: %s\n",report.message); WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 3; }
    char environmentStatus[256]; snprintf(environmentStatus,sizeof(environmentStatus),"%s",report.message);
    if(!FileExists(cache) && !RenderSaveEnvironmentCache(renderer,env,cache,&report)) fprintf(stderr,"IBL cache: %s\n",report.message);
    RenderSetEnvironment(renderer,env,0.8f,0.0f);
    RenderSettings settings=RenderSettingsDefaults(); settings.ibl=true;
    settings.exposure=1.0f; settings.bloomThreshold=1.0f; settings.bloomIntensity=0.18f;
    if(!RenderSetSettings(renderer,settings)) fprintf(stderr,"Could not apply baseline render settings.\n");
    RenderReport screenReport;
    SEScreenShader warm=RenderLoadScreenShader(renderer,"assets/shaders/screen_warm_grade.glsl",RENDER_SCREEN_STAGE_OUTPUT,10,&screenReport);
    if(!warm)fprintf(stderr,"Warm screen shader: %s\n",screenReport.message);
    SEScreenShader vignette=RenderLoadScreenShader(renderer,"assets/shaders/screen_vignette.glsl",RENDER_SCREEN_STAGE_OUTPUT,20,&screenReport);
    if(!vignette)fprintf(stderr,"Vignette screen shader: %s\n",screenReport.message);
    if(warm)RenderScreenShaderSetFloat(renderer,warm,"u_strength",0.7f);
    if(vignette)RenderScreenShaderSetFloat(renderer,vignette,"u_strength",0.6f);
    SEProbe probe=RenderProbeCreate(renderer,(Vector3){0,1.5f,0},9.0f,true,true);
    if(!probe) fprintf(stderr,"Probe creation failed; global IBL remains active.\n");
    if(probe) RenderProbeSetFalloff(renderer,probe,2.0f);

    ObjectSpec floor=ObjectDefaults(); floor.transform.position=(Vector3){0,-0.25f,0};
    floor.transform.scale=(Vector3){24,0.5f,24}; floor.color=(Color){75,88,101,255};
    floor.body=StaticBody(SE_CUBE); create.cube(world,floor);
    const Color colors[5]={{225,70,50,255},{40,155,235,255},{230,175,45,255},{100,220,150,255},{205,205,220,255}};
    for(int i=0;i<5;i++) {
        ObjectSpec orb=ObjectDefaults(); orb.transform.position=(Vector3){(float)(i-2)*2.5f,1.0f,0};
        orb.transform.scale=(Vector3){1.7f,1.7f,1.7f}; orb.color=colors[i]; create.sphere(world,orb);
        ObjectSpec stand=ObjectDefaults(); stand.transform.position=(Vector3){(float)(i-2)*2.5f,0.2f,0};
        stand.transform.scale=(Vector3){1.8f,0.4f,1.8f}; stand.color=(Color){50,55,65,255}; create.cube(world,stand);
    }
    LocalLightSpec lamp={.position={1.5f,4,2},.direction={0,-1,0},.color={255,190,120,255},.intensity=12,.range=10};
    RenderLightCreate(renderer,false,lamp,0);
    Camera3D camera={.position={8,4,9},.target={0,1,0},.up={0,1,0},.fovy=55,.projection=CAMERA_PERSPECTIVE};
    float intensity=0.8f,rotation=0.0f; bool dynamic=false,customPasses=true;
    while(!WindowShouldClose()) {
        float dt=GetFrameTime();
        UpdateCamera(&camera,CAMERA_FREE);
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD))settings.exposure=fminf(5.0f,settings.exposure+0.1f);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT))settings.exposure=fmaxf(0.1f,settings.exposure-0.1f);
        if(IsKeyPressed(KEY_RIGHT_BRACKET))intensity=fminf(4.0f,intensity+0.1f);
        if(IsKeyPressed(KEY_LEFT_BRACKET))intensity=fmaxf(0,intensity-0.1f);
        if(IsKeyPressed(KEY_T))settings.tonemap=(RenderTonemap)((settings.tonemap+1)%5);
        if(IsKeyPressed(KEY_B))settings.bloom=!settings.bloom;
        if(IsKeyPressed(KEY_V)){customPasses=!customPasses;if(warm)RenderScreenShaderSetEnabled(renderer,warm,customPasses);if(vignette)RenderScreenShaderSetEnabled(renderer,vignette,customPasses);}
        if(IsKeyPressed(KEY_L))settings.autoExposure=!settings.autoExposure;
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD)||IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT)||IsKeyPressed(KEY_T)||IsKeyPressed(KEY_B)||IsKeyPressed(KEY_L))RenderSetSettings(renderer,settings);
        if(IsKeyDown(KEY_LEFT)) rotation-=dt*0.6f;
        if(IsKeyDown(KEY_RIGHT)) rotation+=dt*0.6f;
        if(IsKeyPressed(KEY_D)) { dynamic=!dynamic; if(probe)RenderProbeSetDynamic(renderer,probe,dynamic); }
        if(IsKeyPressed(KEY_F)&&probe&&!dynamic) RenderProbeRefresh(renderer,probe);
        RenderSetEnvironment(renderer,env,intensity,rotation);
        BeginDrawing(); ClearBackground((Color){19,25,37,255});
        RenderBegin(renderer,camera); RenderWorld(renderer,world,camera); RenderEnd(renderer);
        DrawRectangle(14,14,720,176,(Color){8,12,20,215});
        DrawText("HDR TONE MAPPING + BLOOM + CUSTOM SCREEN PASSES",26,24,19,RAYWHITE);
        DrawText(TextFormat("exposure %.1f  tone %s  bloom %s  custom passes %s",settings.exposure,
            settings.tonemap==RENDER_TONEMAP_LINEAR?"linear":settings.tonemap==RENDER_TONEMAP_REINHARD?"reinhard":settings.tonemap==RENDER_TONEMAP_FILMIC?"filmic":settings.tonemap==RENDER_TONEMAP_ACES?"ACES":"AgX",
            settings.bloom?"on":"off",customPasses?"on":"off"),26,53,16,(Color){185,220,255,255});
        DrawText(TextFormat("IBL %.1f  rotation %.2f rad  probe %s  auto exposure %s",intensity,rotation,dynamic?"dynamic":"static",settings.autoExposure?"on":"off"),26,77,15,(Color){190,220,195,255});
        DrawText(environmentStatus,26,101,14,(Color){160,235,175,255});
        DrawText("WASD + mouse | +/- exposure | [ ] IBL | T tone | B bloom | V passes | L auto exposure",26,126,14,LIGHTGRAY);
        DrawText("arrows rotate | F refresh probe | D dynamic probe",26,148,14,LIGHTGRAY);
        EndDrawing();
    }
    if(probe) RenderProbeRelease(renderer,probe);
    if(vignette)RenderScreenShaderRelease(renderer,vignette);
    if(warm)RenderScreenShaderRelease(renderer,warm);
    RenderReleaseEnvironment(renderer,env); WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
}
