#include "se/animation.h"
#include <r3d/r3d.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

static bool IsIndex(const char *s){if(!s||!*s)return false;for(;*s;s++)if(!isdigit((unsigned char)*s))return false;return true;}

int main(int argc,char **argv){
    if(argc<2){fprintf(stderr,"Usage: run_glb_animation.exe <model.glb> [animation.glb] [clip-index]\n");return 2;}
    const char *modelPath=argv[1],*animationPath=modelPath;unsigned clip=0;
    if(argc>2){if(IsIndex(argv[2]))clip=(unsigned)strtoul(argv[2],NULL,10);else{animationPath=argv[2];if(argc>3)clip=(unsigned)strtoul(argv[3],NULL,10);}}
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);InitWindow(1280,720,"GLB Animation Runner");SetTargetFPS(60);
    if(!R3D_Init(GetScreenWidth(),GetScreenHeight())){CloseWindow();return 1;}
    R3D_GetEnvironment()->ambient.color=(Color){210,220,235,255};R3D_GetEnvironment()->ambient.energy=0.8f;
    R3D_Light sun=R3D_CreateLight(R3D_LIGHT_DIR);R3D_SetLightDirection(sun,(Vector3){-0.4f,-1,-0.5f});R3D_SetLightColor(sun,WHITE);R3D_SetLightEnergy(sun,2.3f);R3D_SetLightActive(sun,true);R3D_DisableShadow(sun);
    SEHumanReport report;SEHumanRuntime *human=se_human_runtime_load_retargeted(modelPath,animationPath,NULL,0,&report);
    if(!human){fprintf(stderr,"Could not load/retarget animation: %s\n",report.message);R3D_Close();CloseWindow();return 1;}
    unsigned count=se_human_runtime_clip_count(human);printf("Model: %s\nAnimation source: %s\nMapped joints: %u (%u unmapped)\nClips: %u\n",modelPath,animationPath,report.mappedJoints,report.unmappedJoints,count);
    for(unsigned i=0;i<count;i++)printf("%u: %s\n",i,se_human_runtime_clip_name(human,i));
    if(clip>=count){fprintf(stderr,"Clip index %u is out of range.\n",clip);se_human_runtime_release(human);R3D_Close();CloseWindow();return 2;}
    se_human_runtime_play(human,clip,true,1.0f);
    Camera3D camera={0};camera.position=(Vector3){0,1.4f,4};camera.target=(Vector3){0,0.9f,0};camera.up=(Vector3){0,1,0};camera.fovy=45;camera.projection=CAMERA_PERSPECTIVE;
    while(!WindowShouldClose()){
        float dt=GetFrameTime();
        if(IsKeyPressed(KEY_RIGHT)){clip=(clip+1)%count;se_human_runtime_crossfade(human,clip,0.3f,true,1.0f);}
        if(IsKeyPressed(KEY_LEFT)){clip=(clip+count-1)%count;se_human_runtime_crossfade(human,clip,0.3f,true,1.0f);}
        se_human_runtime_update(human,dt);
        BeginDrawing();ClearBackground((Color){25,32,42,255});R3D_Begin(camera);
        se_human_runtime_draw(human,(SETransform){{0,0,0},{0,0,0},{1,1,1}});R3D_End();
        DrawText(GetFileName(modelPath),22,20,20,RAYWHITE);DrawText(TextFormat("Clip %u/%u: %s",clip+1,count,se_human_runtime_clip_name(human,clip)),22,48,18,(Color){255,207,124,255});DrawText("Left/Right: switch clip   Esc: close",22,76,16,SKYBLUE);EndDrawing();
    }
    se_human_runtime_release(human);R3D_Close();CloseWindow();return 0;
}
