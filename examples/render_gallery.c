#include "se/asset.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const Color ink={15,23,34,255};
static const Color gold={245,174,77,255}, cyan={71,201,218,255};
static const Color sky={31,46,63,255};
static World *world;
static Renderer *renderer;
static void CaptureGallery(void) {
    int w=GetScreenWidth(),h=GetScreenHeight();
    unsigned char *pixels=rlReadScreenPixels(w,h);
    if(pixels) {
        Image image={pixels,w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        ExportImage(image,"render_gallery.png");
        UnloadImage(image);
    }
}

static Entity ShapeAt(bool round,Vector3 p,Vector3 size,MaterialSpec material) {
    ObjectSpec s=ObjectDefaults();
    s.transform.position=p; s.transform.scale=size; s.color=WHITE;
    Entity e=round?create.sphere(world,s):create.cube(world,s);
    RenderBindMaterial(renderer,world,e,material);
    return e;
}
static void Block(Vector3 p,Vector3 size,Color c,float rough,float metal,float emission) {
    MaterialSpec m=MaterialDefault(c);
    m.roughness=rough; m.metallic=metal; m.emission=emission;
    ShapeAt(false,p,size,m);
}
/* The gallery uses base positions while engine cylinders are centered. */
static void Drum(Vector3 p,Vector3 size,Color c,float rough,float metal,float emission) {
    p.y+=size.y*0.5f;
    ObjectSpec s=ObjectDefaults(); s.transform.position=p; s.transform.scale=size;
    Entity e=create.cylinder(world,s);
    MaterialSpec m=MaterialDefault(c); m.roughness=rough; m.metallic=metal; m.emission=emission;
    RenderBindMaterial(renderer,world,e,m);
}
static void BuildGallery(void) {
    Block((Vector3){0,-0.30f,0},(Vector3){32,0.5f,20},(Color){34,43,56,255},0.85f,0.1f,0);
    for(int x=0;x<8;x++) for(int z=0;z<5;z++) {
        Color c=(x+z)%2?(Color){53,67,82,255}:(Color){47,59,74,255};
        Block((Vector3){-14+4*x,-0.035f,-8+4*z},(Vector3){3.98f,0.07f,3.98f},c,0.48f,0.18f,0);
    }
    Block((Vector3){0,3.2f,-9.85f},(Vector3){32,6.4f,0.3f},(Color){37,50,66,255},0.8f,0,0);
    for(int i=0;i<8;i++) {
        float x=-13.65f+3.9f*i;
        Color c=i%2?(Color){44,60,78,255}:(Color){40,55,72,255};
        Block((Vector3){x,3.15f,-9.66f},(Vector3){3.72f,5.0f,0.08f},c,0.68f,0.15f,0);
        Block((Vector3){x,5.28f,-9.59f},(Vector3){2.7f,0.035f,0.04f},(Color){70,98,117,255},0.5f,0.2f,0.4f);
    }
    for(int i=0;i<9;i++) {
        float x=-15.6f+3.9f*i;
        Block((Vector3){x,3.2f,-9.62f},(Vector3){0.065f,6.2f,0.08f},(Color){55,79,96,255},0.5f,0.3f,0);
    }
    Block((Vector3){0,0.42f,-9.58f},(Vector3){31,0.045f,0.07f},cyan,0.5f,0.1f,1.5f);
    Block((Vector3){0,5.85f,-9.58f},(Vector3){31,0.045f,0.07f},gold,0.5f,0.1f,1.5f);

    Drum((Vector3){0,0.01f,0},(Vector3){5.7f,0.17f,5.7f},(Color){43,53,66,255},0.3f,0.6f,0);
    Drum((Vector3){0,0.18f,0},(Vector3){5.45f,0.045f,5.45f},gold,0.35f,0.35f,1.2f);
    Drum((Vector3){0,0.225f,0},(Vector3){5.2f,0.45f,5.2f},(Color){64,78,95,255},0.23f,0.7f,0);
    Drum((Vector3){0,0.675f,0},(Vector3){5.35f,0.07f,5.35f},(Color){100,114,129,255},0.36f,0.4f,0);
    for(int i=0;i<7;i++) {
        Block((Vector3){-6+2*i,0.012f,4.1f},(Vector3){0.85f,0.018f,0.045f},cyan,0.5f,0.1f,1.3f);
    }

    /* Three stepped shelves keep all nine material samples visible. */
    for(int row=0;row<3;row++) {
        float h=(2-row)*0.85f+0.08f,z=-3.0f+row*2.0f;
        Block((Vector3){8,h/2,z},(Vector3){6.1f,h,1.8f},(Color){58,71,88,255},0.45f,0.4f,0);
    }
    /* Roughness increases along X, metallic response increases along Z. */
    for(int row=0;row<3;row++) for(int col=0;col<3;col++) {
        float x=6.0f+col*2.0f,z=-3.0f+row*2.0f,h=(2-row)*0.85f+0.08f;
        Drum((Vector3){x,h,z},(Vector3){1.65f,0.16f,1.65f},(Color){67,80,94,255},0.42f,0.45f,0);
        MaterialSpec m=MaterialDefault((Color){216,133,67,255});
        m.roughness=0.12f+0.4f*col; m.metallic=0.5f*row;
        ShapeAt(true,(Vector3){x,h+0.91f,z},(Vector3){1.5f,1.5f,1.5f},m);
    }
    SETexture tile=RenderLoadTexture(renderer,"assets/tile.png");
    SETexture normal=RenderLoadTexture(renderer,"assets/tile_normal.png");
    for(int i=0;i<2;i++) {
        float x=-11.2f+3.1f*i;
        Block((Vector3){x,0.12f,-0.8f},(Vector3){2.6f,0.24f,1.5f},(Color){53,65,79,255},0.5f,0.3f,0);
        Block((Vector3){x,1.75f,-1.0f},(Vector3){2.7f,3.1f,0.35f},(Color){75,88,105,255},0.45f,0.4f,0);
        MaterialSpec m=MaterialDefault(WHITE); m.texture=tile; m.normalTexture=i?normal:0; m.roughness=0.65f;
        ShapeAt(false,(Vector3){x,1.8f,-0.79f},(Vector3){2.45f,2.8f,0.10f},m);
    }
}
static void Label(Vector3 p,Camera3D camera,const char *text,Color accent) {
    if(Vector3DotProduct(Vector3Subtract(p,camera.position),Vector3Subtract(camera.target,camera.position))<=0) return;
    Vector2 s=GetWorldToScreen(p,camera);
    int width=MeasureText(text,16)+18;
    if(s.x<0 || s.y<85 || s.x+width>GetScreenWidth() || s.y>GetScreenHeight()-65) return;
    DrawRectangleRounded((Rectangle){s.x-width/2.0f,s.y,width,27},0.22f,8,Fade(ink,0.92f));
    DrawText(text,(int)(s.x-width/2.0f+9),(int)s.y+5,16,accent);
}
int main(int argc,char **argv) {
    bool capture=argc>1 && !strcmp(argv[1],"--capture");
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1280,760,"SE 3.9 - Rendering Gallery"); SetTargetFPS(60);
    renderer=RenderCreate(RenderDefaults()); world=WorldCreate();
    if(!renderer || !world) { fprintf(stderr,"Renderer or world unavailable.\n"); WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 1; }
    GLBReport report;
    GLBAssetID bottle=RenderLoadGLB(renderer,"assets/water_bottle.glb",&report);
    if(!bottle) { fprintf(stderr,"Water Bottle: %s\n",report.message); WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 1; }
    BuildGallery();
    SETransform model=TransformIdentity();
    model.position=(Vector3){0,0.745f+0.130220339f*19.0f,0};
    model.scale=(Vector3){19.0f,19.0f,19.0f};
    float angle=0.38f, elevation=0.34f, distance=23.5f, time=0;
    Vector3 focus={0,1.5f,0};
    bool points=true,spot=true,fog=false,lighting=true,autoSun=false,labels=true,lowRes=false,instances=true;
    int frames=0,view=1;
    Camera3D cam={0}; cam.up=(Vector3){0,1,0}; cam.fovy=48; cam.projection=CAMERA_PERSPECTIVE;
    while(!WindowShouldClose()) {
        float dt=fminf(GetFrameTime(),0.05f);
        if(IsKeyPressed(KEY_P)) points=!points;
        if(IsKeyPressed(KEY_K)) spot=!spot;
        if(IsKeyPressed(KEY_F)) fog=!fog;
        if(IsKeyPressed(KEY_L)) lighting=!lighting;
        if(IsKeyPressed(KEY_T)) autoSun=!autoSun;
        if(IsKeyPressed(KEY_H)) labels=!labels;
        if(IsKeyPressed(KEY_I)) instances=!instances;
        RenderSetInstancing(renderer,instances);
        if(IsKeyPressed(KEY_Q)) { lowRes=!lowRes; SetWindowSize(lowRes?960:1280,lowRes?570:760); }
        if(IsKeyPressed(KEY_ONE)) { view=1; focus=(Vector3){0,1.5f,0}; angle=0.38f; elevation=0.34f; distance=23.5f; }
        if(IsKeyPressed(KEY_TWO)) { view=2; focus=(Vector3){0,2.4f,0}; angle=0.30f; elevation=0.25f; distance=8.5f; }
        if(IsKeyPressed(KEY_THREE)) { view=3; focus=(Vector3){8,0.8f,-1}; angle=0.25f; elevation=0.65f; distance=10; }
        if(IsKeyPressed(KEY_FOUR)) { view=4; focus=(Vector3){-9.6f,1.6f,-0.8f}; angle=0; elevation=0.18f; distance=8; }
        if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            Vector2 d=GetMouseDelta(); angle-=d.x*0.006f; elevation+=d.y*0.006f;
        }
        if(IsKeyDown(KEY_LEFT)) angle+=dt;
        if(IsKeyDown(KEY_RIGHT)) angle-=dt;
        elevation=fmaxf(0.08f,fminf(1.35f,elevation));
        distance=fmaxf(3.5f,fminf(40,distance-GetMouseWheelMove()*2));
        Vector3 forward={-sinf(angle),0,-cosf(angle)},right={cosf(angle),0,-sinf(angle)};
        float pan=dt*6;
        if(IsKeyDown(KEY_W)) { focus.x+=forward.x*pan; focus.z+=forward.z*pan; }
        if(IsKeyDown(KEY_S)) { focus.x-=forward.x*pan; focus.z-=forward.z*pan; }
        if(IsKeyDown(KEY_A)) { focus.x-=right.x*pan; focus.z-=right.z*pan; }
        if(IsKeyDown(KEY_D)) { focus.x+=right.x*pan; focus.z+=right.z*pan; }
        cam.target=focus;
        cam.position=(Vector3){focus.x+sinf(angle)*cosf(elevation)*distance,
            focus.y+sinf(elevation)*distance,focus.z+cosf(angle)*cosf(elevation)*distance};
        if(autoSun) time+=dt*0.35f;
        RenderConfig cfg=RenderDefaults(); cfg.maxDistance=70; cfg.lighting=lighting; RenderConfigure(renderer,cfg);
        RenderSun(renderer,(SunSpec){{-0.55f+sinf(time)*0.7f,-1,-0.45f},(Color){255,226,186,255},2.4f});
        RenderAmbient(renderer,(Color){160,191,226,255},0.48f);
        RenderPoint(renderer,0,(LocalLightSpec){{-4,3,2},{0,-1,0},cyan,points?24:0,10,0,0});
        RenderPoint(renderer,1,(LocalLightSpec){{4,3,1},{0,-1,0},gold,points?26:0,10,0,0});
        RenderSpot(renderer,2,(LocalLightSpec){{0,7,2},{0,-1,-0.28f},WHITE,spot?42:0,12,12,32});
        if(fog) RenderFog(renderer,sky,18,48); else RenderFogOff(renderer);
        RenderBackground(renderer,sky);
        BeginDrawing(); ClearBackground(sky); RenderBegin(renderer,cam);
        RenderWorld(renderer,world,cam); RenderDrawGLB(renderer,bottle,model);
        RenderEnd(renderer);
        if(labels && view==1) {
            Label((Vector3){-9.6f,0.15f,2},cam,"03  NORMAL MAPS",cyan);
            Label((Vector3){0,0.15f,3.5f},cam,"01  GLB / PBR",gold);
            Label((Vector3){8,0.15f,2},cam,"02  MATERIALS",gold);
        }
        int width=GetScreenWidth(),height=GetScreenHeight();
        DrawRectangle(0,0,width,76,Fade(ink,0.96f));
        DrawRectangle(0,74,width,2,gold);
        DrawText("RENDER GALLERY",20,11,29,WHITE);
        DrawText(TextFormat("SE 3.9  /  %s",RenderBackendName()),21,45,16,cyan);
        RenderStats stats=RenderGetStats(renderer);
        const char *perf=TextFormat("%d FPS  |  %d submits  |  %d culled",GetFPS(),stats.drawCalls,stats.culled);
        DrawText(perf,width-MeasureText(perf,19)-20,15,19,WHITE);
        const char *state=TextFormat("Sun  %s  /  Points  %s  /  Spot  %s  /  Fog  %s",
            autoSun?"moving":"fixed",points?"on":"off",spot?"on":"off",fog?"on":"off");
        DrawText(state,width-MeasureText(state,15)-20,46,15,gold);
        if(labels) {
            DrawRectangle(0,height-52,width,52,Fade(ink,0.96f));
            DrawText("1 Overview  2 Bottle  3 Materials  4 Maps   |   RMB / arrows Orbit   Wheel Zoom   WASD Pan",16,height-45,16,WHITE);
            DrawText("P Points   K Spot   F Fog   L Lighting   T Sun   Q Resolution   I Instances   H Labels",16,height-23,16,cyan);
        }
        EndDrawing();
        if(capture && ++frames==30) { CaptureGallery(); break; }
    }
    RenderReleaseGLB(renderer,bottle); WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
}
