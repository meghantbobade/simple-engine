#include "se/render.h"
#include "raymath.h"
#include <math.h>
#include <stdio.h>

#define ROWS 4
#define COLS 7
static World *world;
static Renderer *renderer;
static Entity balls[8];
static float angle=0.65f,timeValue;
static bool orbit=true,lighting=true,spots=true,points=true,fog=true,debug=false;
static int quality=0;
static ObjectSpec Spec(Vector3 p,Vector3 scale,Color color,BodySpec body) {
    ObjectSpec s=ObjectDefaults(); s.transform.position=p; s.transform.scale=scale;
    s.color=color; s.body=body; return s;
}
static void Scene(void) {
    world=WorldCreate(); if(!world) return;
    BodySpec none=ObjectDefaults().body;
    Entity floor=create.cube(world,Spec((Vector3){0,-0.5f,0},(Vector3){38,1,30},
        (Color){130,142,151,255},StaticBody(SE_CUBE)));
    MaterialSpec floorMat=MaterialMatte(WHITE);
    floorMat.texture=RenderLoadTexture(renderer,"assets/tile.png");
    floorMat.normalTexture=RenderLoadTexture(renderer,"assets/tile_normal.png");
    RenderBindMaterial(renderer,world,floor,floorMat);
    for(int row=0;row<ROWS;row++) for(int col=0;col<COLS;col++) {
        Entity e=create.sphere(world,Spec((Vector3){(col-3)*2.6f,0.85f,-7+row*2.8f},
            (Vector3){1.6f,1.6f,1.6f},GOLD,none));
        MaterialSpec m=MaterialDefault((Color){195,113,57,255});
        m.roughness=(col+1)/8.0f; m.metallic=row/(float)(ROWS-1);
        RenderBindMaterial(renderer,world,e,m);
    }
    for(int i=0;i<8;i++) {
        BodySpec b=DynamicBody(SE_SPHERE,1); b.restitution=0.7f;
        balls[i]=create.sphere(world,Spec((Vector3){-10+i*2.8f,3+i*0.5f,8},
            (Vector3){0.85f,0.85f,0.85f},ORANGE,b));
        PhysicsSetCCD(world,balls[i],true);
        MaterialSpec m=MaterialMetal((Color){80,150,230,255});
        m.roughness=0.22f; RenderBindMaterial(renderer,world,balls[i],m);
    }
    for(int i=0;i<6;i++) {
        Entity e=create.cube(world,Spec((Vector3){-12+i*4.8f,1.5f,-12},
            (Vector3){1.3f,3,1.3f},BEIGE,StaticBody(SE_CUBE)));
        MaterialSpec m=MaterialDefault((Color){75,165,160,255}); m.roughness=0.35f;
        RenderBindMaterial(renderer,world,e,m);
    }
}
int main(void) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1100,700,"SE 3.9 - UHD Rendering Lab");
    SetTargetFPS(60);
    RenderConfig cfg=RenderDefaults(); cfg.maxDistance=80;
    renderer=RenderCreate(cfg);
    if(!renderer) { fprintf(stderr,"OpenGL 3.3 renderer unavailable.\n"); CloseWindow(); return 1; }
    Scene();
    if(!world) { RenderDestroy(renderer); CloseWindow(); return 1; }
    RenderFog(renderer,(Color){164,207,229,255},32,75);
    Camera3D cam={0}; cam.target=(Vector3){0,1,-1}; cam.up=(Vector3){0,1,0};
    cam.fovy=52; cam.projection=CAMERA_PERSPECTIVE;
    while(!WindowShouldClose()) {
        float dt=GetFrameTime(); timeValue+=dt;
        if(IsKeyPressed(KEY_O)) orbit=!orbit;
        if(IsKeyPressed(KEY_L)) lighting=!lighting;
        if(IsKeyPressed(KEY_P)) points=!points;
        if(IsKeyPressed(KEY_S)) spots=!spots;
        if(IsKeyPressed(KEY_F)) { fog=!fog; if(fog) RenderFog(renderer,(Color){164,207,229,255},32,75); else RenderFogOff(renderer); }
        if(IsKeyPressed(KEY_B)) debug=!debug;
        if(IsKeyPressed(KEY_ONE)) quality=0;
        if(IsKeyPressed(KEY_TWO)) quality=1;
        if(IsKeyPressed(KEY_THREE)) quality=2;
        if(IsKeyPressed(KEY_R)) {
            WorldDestroy(world); world=NULL; Scene(); if(!world) break;
        }
        if(IsKeyPressed(KEY_SPACE)) for(int i=0;i<8;i++) physics.impulse(world,balls[i],(Vector3){0,6,0});
        if(orbit) angle+=dt*0.18f;
        if(IsKeyDown(KEY_LEFT)) angle-=dt;
        if(IsKeyDown(KEY_RIGHT)) angle+=dt;
        cam.position=(Vector3){sinf(angle)*25,12,cosf(angle)*25};
        cfg.lighting=lighting;
        cfg.maxDistance=quality==0?80:quality==1?45:25;
        RenderConfigure(renderer,cfg);
        RenderSun(renderer,(SunSpec){{sinf(timeValue*0.12f)*0.7f,-1,-0.4f},
            (Color){255,232,197,255},2.2f});
        RenderAmbient(renderer,(Color){178,205,240,255},0.38f);
        RenderPoint(renderer,0,(LocalLightSpec){{-7,4,4},{0,-1,0},(Color){70,145,255,255},points?25.0f:0,9,0,0});
        RenderPoint(renderer,1,(LocalLightSpec){{7,4,4},{0,-1,0},(Color){255,102,45,255},points?25.0f:0,9,0,0});
        RenderSpot(renderer,2,(LocalLightSpec){{0,8,-8},{0,-1,0.4f},GOLD,spots?45.0f:0,16,15,32});
        WorldStep(world,dt);
        RenderBackground(renderer,(Color){164,207,229,255});
        BeginDrawing(); ClearBackground((Color){164,207,229,255});
        RenderBegin(renderer,cam);
        RenderWorld(renderer,world,cam);
        RenderEnd(renderer);
        if(debug) { BeginMode3D(cam); PhysicsDebugDraw(world); EndMode3D(); }
        RenderStats stats=RenderGetStats(renderer);
        DrawRectangle(10,10,510,155,Fade((Color){20,32,43,255},0.88f));
        DrawText("SE 3.9 / UHD RENDER LAB",22,20,22,WHITE);
        DrawText("O orbit | arrows rotate | Space bounce | R reset",22,49,17,WHITE);
        DrawText("L lighting | P points | S spot | F fog | B contacts",22,71,17,WHITE);
        DrawText("1 / 2 / 3 distance budget",22,92,16,SKYBLUE);
        DrawText("Material rows: metal 0 to 1 | columns: roughness",22,110,16,SKYBLUE);
        DrawText(TextFormat("Draws %d  Culled %d  FPS %d",stats.drawCalls,stats.culled,GetFPS()),22,128,16,SKYBLUE);
        EndDrawing();
    }
    WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
}
