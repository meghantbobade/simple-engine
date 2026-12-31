#include "se/asset.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static void Capture(void) {
    int w=GetScreenWidth(),h=GetScreenHeight();
    unsigned char *pixels=rlReadScreenPixels(w,h);
    if(pixels) {
        Image image={pixels,w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        ExportImage(image,"model_viewer_capture.png");
        UnloadImage(image);
    }
}

int main(int argc,char **argv) {
    const char *path=argc>1 && strcmp(argv[1],"--capture")?argv[1]:"assets/sample.glb";
    bool capture=(argc>1 && !strcmp(argv[1],"--capture")) || (argc>2 && !strcmp(argv[2],"--capture"));
    int frames=0;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_WINDOW_MAXIMIZED);
    InitWindow(1280,800,"SE 3.9 - GLB model viewer");
    SetTargetFPS(60);
    Renderer *r=RenderCreate(RenderDefaults());
    if(!r) { CloseWindow(); return 1; }
    GLBReport report; GLBAssetID asset=RenderLoadGLB(r,path,&report);
    if(!asset) { fprintf(stderr,"GLB: %s (%s)\n",report.message,path); RenderDestroy(r); CloseWindow(); return 1; }
    BoundingBox bounds;
    Vector3 center={0,1,0}; float fit=5;
    if(GLBGetBounds(path,&bounds)) {
        center=(Vector3){(bounds.min.x+bounds.max.x)*0.5f,(bounds.min.y+bounds.max.y)*0.5f,
                         (bounds.min.z+bounds.max.z)*0.5f};
        float x=bounds.max.x-center.x,y=bounds.max.y-center.y,z=bounds.max.z-center.z;
        fit=fmaxf(0.1f,sqrtf(x*x+y*y+z*z)/sinf(25.0f*DEG2RAD)*1.15f);
    }
    float angle=0.65f,elevation=0.3f,distance=fit,scale=1;
    Vector3 focus=center; bool spin=false,light=true;
    Camera3D cam={0}; cam.up=(Vector3){0,1,0}; cam.fovy=50; cam.projection=CAMERA_PERSPECTIVE;
    Color bg={42,55,70,255}; RenderBackground(r,bg);
    while(!WindowShouldClose()) {
        float dt=fminf(GetFrameTime(),0.05f);
        if(IsKeyPressed(KEY_O)) spin=!spin;
        if(IsKeyPressed(KEY_L)) light=!light;
        if(IsKeyPressed(KEY_R)) { angle=0.65f; elevation=0.3f; distance=fit; scale=1; focus=center; }
        if(IsKeyDown(KEY_LEFT)) angle-=dt;
        if(IsKeyDown(KEY_RIGHT)) angle+=dt;
        if(spin) angle+=dt*0.3f;
        if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            Vector2 d=GetMouseDelta(); angle-=d.x*0.006f; elevation+=d.y*0.006f;
        }
        elevation=fmaxf(-1.4f,fminf(1.4f,elevation));
        distance=fmaxf(0.05f,fminf(10000,distance*powf(0.82f,GetMouseWheelMove())));
        if(IsKeyDown(KEY_EQUAL)) scale=fminf(10000,scale*powf(2,dt));
        if(IsKeyDown(KEY_MINUS)) scale=fmaxf(0.001f,scale*powf(0.5f,dt));
        if(IsKeyDown(KEY_W)) focus.z-=distance*dt;
        if(IsKeyDown(KEY_S)) focus.z+=distance*dt;
        if(IsKeyDown(KEY_A)) focus.x-=distance*dt;
        if(IsKeyDown(KEY_D)) focus.x+=distance*dt;
        cam.target=focus; cam.position=(Vector3){focus.x+sinf(angle)*cosf(elevation)*distance,
            focus.y+sinf(elevation)*distance,focus.z+cosf(angle)*cosf(elevation)*distance};
        RenderConfig cfg=RenderDefaults(); cfg.lighting=light; RenderConfigure(r,cfg);
        RenderSun(r,(SunSpec){{-0.5f,-1,-0.4f},{255,235,210,255},1.2f});
        RenderAmbient(r,(Color){180,205,240,255},0.45f);
        float radius=fmaxf(0.1f,fit*0.37f*scale);
        LocalLightSpec fill={{center.x+radius*2,center.y+radius*1.5f,center.z+radius*3},
            {0,-1,0},{190,215,255,255},light?radius*radius*1.2f:0,radius*12,0,0};
        RenderPoint(r,0,fill);
        SETransform t=TransformIdentity(); t.scale=(Vector3){scale,scale,scale};
        t.position=(Vector3){center.x*(1-scale),center.y*(1-scale),center.z*(1-scale)};
        BeginDrawing(); ClearBackground(bg); RenderBegin(r,cam); RenderDrawGLB(r,asset,t); RenderEnd(r);
        DrawRectangle(10,10,620,75,Fade(BLACK,0.75f));
        DrawText(TextFormat("%s | %d nodes | %d primitives | scale %.2f",RenderBackendName(),report.nodes,report.primitives,scale),20,18,18,WHITE);
        DrawText("RMB / arrows orbit   wheel zoom   WASD pan   +/- scale   O spin   L light   R reset",20,44,16,SKYBLUE);
        EndDrawing();
        if(capture && ++frames==10) { Capture(); break; }
    }
    RenderReleaseGLB(r,asset); RenderDestroy(r); CloseWindow(); return 0;
}
