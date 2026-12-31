#include "se/asset.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv) {
    bool capture=argc>1 && !strcmp(argv[1],"--capture");
    int frames=0;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1100,700,"SE 3.9 - GLB asset lab");
    SetTargetFPS(60);
    Renderer *r=RenderCreate(RenderDefaults());
    if(!r) { fprintf(stderr,"OpenGL 3.3 renderer unavailable.\n"); CloseWindow(); return 1; }
    GLBReport report;
    GLBAssetID asset=RenderLoadGLB(r,"assets/sample.glb",&report);
    if(!asset) { fprintf(stderr,"GLB: %s\n",report.message); RenderDestroy(r); CloseWindow(); return 1; }
    /* Loading the same path shares the resource. Release the extra reference. */
    GLBAssetID shared=RenderLoadGLB(r,"assets/sample.glb",NULL);
    RenderReleaseGLB(r,shared);
    World *world=WorldCreate();
    if(!world) { RenderReleaseGLB(r,asset); RenderDestroy(r); CloseWindow(); return 1; }
    ObjectSpec floor=ObjectDefaults();
    floor.transform.position=(Vector3){0,-0.25f,0};
    floor.transform.scale=(Vector3){18,0.5f,14};
    floor.color=(Color){100,115,130,255};
    create.cube(world,floor);
    ObjectSpec swatch=ObjectDefaults();
    swatch.transform.position=(Vector3){-7,0.5f,0};
    Entity swatchEntity=create.cube(world,swatch);
    MaterialSpec swatchMaterial=MaterialMatte(WHITE);
    swatchMaterial.texture=RenderGLBTexture(r,asset,0);
    RenderBindMaterial(r,world,swatchEntity,swatchMaterial);
    Camera3D camera={0}; camera.target=(Vector3){0,1,0}; camera.up=(Vector3){0,1,0};
    camera.fovy=50; camera.projection=CAMERA_PERSPECTIVE;
    float angle=0.65f, distance=13; bool spin=true, lighting=true;
    while(!WindowShouldClose()) {
        float dt=GetFrameTime();
        if(IsKeyPressed(KEY_O)) spin=!spin;
        if(IsKeyPressed(KEY_L)) lighting=!lighting;
        if(spin) angle+=dt*0.25f;
        if(IsKeyDown(KEY_LEFT)) angle-=dt;
        if(IsKeyDown(KEY_RIGHT)) angle+=dt;
        distance=fmaxf(5,fminf(24,distance-GetMouseWheelMove()*1.5f));
        camera.position=(Vector3){sinf(angle)*distance,6,cosf(angle)*distance};
        RenderConfig cfg=RenderDefaults(); cfg.lighting=lighting; RenderConfigure(r,cfg);
        RenderSun(r,(SunSpec){{-0.6f,-1,-0.4f},{255,232,195,255},2.2f});
        RenderBackground(r,(Color){164,207,229,255});
        BeginDrawing(); ClearBackground((Color){164,207,229,255});
        RenderBegin(r,camera);
        RenderWorld(r,world,camera);
        for(int i=0;i<3;i++) {
            SETransform t=TransformIdentity(); t.position=(Vector3){(i-1)*4.5f,1,0};
            t.rotation.y=i*35.0f; if(i==1) t.scale=(Vector3){0.8f,0.8f,0.8f};
            RenderDrawGLB(r,asset,t);
        }
        RenderEnd(r);
        DrawRectangle(10,10,470,104,Fade((Color){20,32,43,255},0.9f));
        DrawText("SE 3.9 / GLB ASSET LAB",22,20,22,WHITE);
        DrawText("O orbit | arrows rotate | wheel zoom | L lighting",22,49,17,WHITE);
        DrawText(TextFormat("%d nodes  %d primitives  %d PNG  |  %d FPS",report.nodes,report.primitives,report.images,GetFPS()),22,75,16,SKYBLUE);
        EndDrawing();
        if(capture && ++frames==30) { TakeScreenshot("asset_lab.png"); break; }
    }
    WorldDestroy(world); RenderReleaseGLB(r,asset); RenderDestroy(r); CloseWindow(); return 0;
}
