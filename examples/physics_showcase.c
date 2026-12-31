#include "se/engine.h"
#include "raymath.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Entity Box(World *w,Vector3 p,Vector3 size,Color color,BodySpec body) {
    ObjectSpec s=ObjectDefaults(); s.transform.position=p; s.transform.scale=size;
    s.color=color; s.body=body; return create.cube(w,s);
}
static World *Build(void) {
    World *w=WorldCreate(); if(!w) return NULL;
    Box(w,(Vector3){0,-0.5f,0},(Vector3){24,1,16},(Color){100,130,115,255},StaticBody(SE_CUBE));
    Entity support=Box(w,(Vector3){-6,4,0},(Vector3){0.7f,0.7f,0.7f},GOLD,StaticBody(SE_CUBE));
    Entity arm=Box(w,(Vector3){-5,2.5f,0},(Vector3){0.35f,3,0.5f},ORANGE,DynamicBody(SE_CUBE,2));
    JointDrive hinge={true,false,-1.2f,1.2f,0,0};
    PhysicsHingeJoint(w,support,arm,(Vector3){-6,4,0},(Vector3){0,0,1},hinge);
    Entity rail=Box(w,(Vector3){1,1,0},(Vector3){0.8f,2,0.8f},BLUE,StaticBody(SE_CUBE));
    Entity slider=Box(w,(Vector3){2,2,0},(Vector3){1,1,1},SKYBLUE,DynamicBody(SE_CUBE,2));
    JointDrive drive={true,true,-1,3,1.5f,100};
    PhysicsSliderJoint(w,rail,slider,(Vector3){2,2,0},(Vector3){1,0,0},drive);
    Entity base=Box(w,(Vector3){7,1,0},(Vector3){2,2,2},DARKGRAY,StaticBody(SE_CUBE));
    Entity top=Box(w,(Vector3){7,2.6f,0},(Vector3){1.2f,1.2f,1.2f},GREEN,DynamicBody(SE_CUBE,2));
    PhysicsFixedJoint(w,base,top,(Vector3){7,2,0});
    return w;
}
int main(int argc,char **argv) {
    if(!PhysicsSupportsExtended()) { puts("This showcase requires Box3D."); return 1; }
    InitWindow(1200,720,"SE 3.9 - Physics showcase");
    SetTargetFPS(60);
    World *w=Build(); if(!w) { CloseWindow(); return 1; }
    Camera3D cam={0}; cam.position=(Vector3){14,11,20}; cam.target=(Vector3){0,2,0};
    cam.up=(Vector3){0,1,0}; cam.fovy=50; cam.projection=CAMERA_PERSPECTIVE;
    bool paused=false,hasHit=false; RayHit hit={0}; Vector3 probe={0}; int overlap=0;
    int maxFrames=argc==3 && !strcmp(argv[1],"--frames")?atoi(argv[2]):0, frames=0;
    while(!WindowShouldClose() && (maxFrames<=0 || frames<maxFrames)) {
        if(IsKeyPressed(KEY_P)) paused=!paused;
        if(IsKeyPressed(KEY_R)) { WorldDestroy(w); w=Build(); hasHit=false; overlap=0; if(!w) break; }
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Ray ray=GetScreenToWorldRay(GetMousePosition(),cam);
            hasHit=PhysicsCastSphere(w,ray.position,0.25f,Vector3Scale(ray.direction,60),~0u,&hit);
            if(hasHit) {
                Entity nearby[32]; probe=hit.point;
                overlap=PhysicsOverlapSphere(w,probe,1.0f,~0u,nearby,32);
            }
        }
        if(!paused) WorldStep(w,GetFrameTime());
        BeginDrawing(); ClearBackground((Color){32,43,57,255});
        BeginMode3D(cam); WorldDraw(w);
        if(hasHit) { DrawSphereWires(probe,1,12,16,YELLOW); DrawSphere(hit.point,0.09f,RED); }
        EndMode3D();
        DrawRectangle(12,12,510,90,Fade(BLACK,0.75f));
        DrawText("V3.9 / Box3D joints and queries",24,22,22,WHITE);
        DrawText("Click to sphere-cast | P pause | R reset",24,51,17,WHITE);
        DrawText(TextFormat("Last hit: %s   Nearby shapes: %i",hasHit?"yes":"no",overlap),24,75,16,SKYBLUE);
        EndDrawing();
        frames++;
    }
    WorldDestroy(w); CloseWindow(); return 0;
}
