#include "se/engine.h"
#include "raymath.h"
#include <math.h>
#include <stdio.h>

static World *w;
static Entity projectile, chainEnd;
static int mode=1;
static bool debug=true,colliders=true,joints=true,bounds=false,ccd=true,paused=false;
static float orbit=0.7f;
static ObjectSpec Spec(const char *name,Vector3 p,Vector3 scale,Color color,BodySpec body) {
    ObjectSpec s=ObjectDefaults(); s.name=name; s.transform.position=p;
    s.transform.scale=scale; s.color=color; s.body=body; return s;
}
static Entity Box(Vector3 p,Vector3 size,Color color,BodySpec body) {
    return create.cube(w,Spec("box",p,size,color,body));
}
static void Reset(void) {
    if(w) WorldDestroy(w);
    w=WorldCreate(); if(!w) return;
    Box((Vector3){0,-0.5f,0},(Vector3){36,1,30},(Color){98,135,110,255},StaticBody(SE_CUBE));
    projectile=0; chainEnd=0;
    if(mode==1) {
        for(int z=0;z<3;z++) for(int x=0;x<3;x++) for(int y=0;y<7;y++) {
            BodySpec b=DynamicBody(SE_CUBE,1); b.friction=0.65f;
            Box((Vector3){(x-1)*2.4f,(y+0.5f)*1.02f,(z-1)*2.4f},
                (Vector3){1,1,1},y%2?GOLD:ORANGE,b);
        }
    } else if(mode==2) {
        Box((Vector3){4,3,0},(Vector3){0.12f,6,12},BLUE,StaticBody(SE_CUBE));
        ObjectSpec s=Spec("fast ball",(Vector3){-8,2,0},(Vector3){0.5f,0.5f,0.5f},ORANGE,DynamicBody(SE_SPHERE,1));
        projectile=create.sphere(w,s); PhysicsSetCCD(w,projectile,ccd);
    } else if(mode==3) {
        Entity prev=Box((Vector3){0,8,0},(Vector3){0.7f,0.7f,0.7f},GOLD,StaticBody(SE_CUBE));
        for(int i=0;i<6;i++) {
            Vector3 a={i*0.6f,8-i*1.05f,0}, b={(i+1)*0.6f,8-(i+1)*1.05f,0};
            Entity next=create.sphere(w,Spec("bob",b,(Vector3){0.65f,0.65f,0.65f},ORANGE,DynamicBody(SE_SPHERE,1)));
            PhysicsDistanceJoint(w,prev,next,a,b,Vector3Length(Vector3Subtract(a,b)),0,0);
            prev=next;
        }
        chainEnd=prev;
    } else {
        for(int i=0;i<3;i++) {
            BodySpec floor=StaticBody(SE_CUBE); floor.friction=0.1f+i*0.4f;
            ObjectSpec ramp=Spec("incline",(Vector3){(i-1)*7,1,0},(Vector3){5,0.5f,10},BLUE,floor);
            ramp.transform.rotation.x=15;
            create.cube(w,ramp);
            BodySpec b=DynamicBody(SE_CUBE,1); b.friction=floor.friction;
            Box((Vector3){(i-1)*7,4,-2},(Vector3){1,1,1},ORANGE,b);
        }
    }
}
int main(void) {
    InitWindow(1280,760,"Simple Engine 3.9 - Physics Labs");
    SetTargetFPS(60); Reset();
    while(!WindowShouldClose() && w) {
        float dt=GetFrameTime();
        if(IsKeyPressed(KEY_ONE)) { mode=1; Reset(); }
        if(IsKeyPressed(KEY_TWO)) { mode=2; Reset(); }
        if(IsKeyPressed(KEY_THREE)) { mode=3; Reset(); }
        if(IsKeyPressed(KEY_FOUR)) { mode=4; Reset(); }
        if(IsKeyPressed(KEY_R)) Reset();
        if(!w) break;
        if(IsKeyPressed(KEY_B)) debug=!debug;
        if(IsKeyPressed(KEY_V)) colliders=!colliders;
        if(IsKeyPressed(KEY_J)) joints=!joints;
        if(IsKeyPressed(KEY_N)) bounds=!bounds;
        if(IsKeyPressed(KEY_P)) paused=!paused;
        if(IsKeyPressed(KEY_C)) { ccd=!ccd; if(projectile) PhysicsSetCCD(w,projectile,ccd); }
        if(IsKeyPressed(KEY_SPACE)) {
            if(mode==2) {
                SETransform t=transform.local(w,projectile); t.position=(Vector3){-8,2,0};
                transform.set(w,projectile,t); physics.velocity(w,projectile,(Vector3){900,0,0});
            } else if(mode==3) physics.impulse(w,chainEnd,(Vector3){5,0,0});
            else {
                Entity e=create.sphere(w,Spec("test ball",(Vector3){-12,3,0},(Vector3){1,1,1},RED,DynamicBody(SE_SPHERE,3)));
                PhysicsSetCCD(w,e,true); physics.velocity(w,e,(Vector3){18,2,0});
            }
        }
        orbit+=dt*0.12f;
        if(!paused) WorldStep(w,dt);
        Camera3D cam={0};
        cam.position=(Vector3){sinf(orbit)*24,15,cosf(orbit)*24};
        cam.target=(Vector3){0,2,0}; cam.up=(Vector3){0,1,0}; cam.fovy=55; cam.projection=CAMERA_PERSPECTIVE;
        BeginDrawing(); ClearBackground(SKYBLUE);
        BeginMode3D(cam); WorldDraw(w);
        if(debug) PhysicsDebugDraw(w);
        if(colliders) PhysicsDebugDrawColliders(w);
        if(joints) PhysicsDebugDrawJoints(w);
        if(bounds) PhysicsDebugDrawBounds(w);
        EndMode3D();
        PhysicsMetrics m=PhysicsGetMetrics(w);
        DrawRectangle(10,10,660,120,Fade(BLACK,0.78f));
        DrawText(TextFormat("SE 3.9 PHYSICS LAB %i",mode),22,20,22,WHITE);
        DrawText("1 Stack | 2 CCD | 3 Joints | 4 Friction",22,48,18,WHITE);
        DrawText("Space action | B contacts | V colliders | J joints | N bounds",22,72,16,WHITE);
        if(PhysicsSupportsExtended()) {
            DrawText(TextFormat("%s | pairs %i | sleeping %i | bullet %s",
                PhysicsBackendName(),m.contacts,m.sleepingBodies,ccd?"on":"off"),22,97,16,SKYBLUE);
        } else {
            DrawText(TextFormat("Candidates %i  Contacts %i  Sleeping %i  CCD hits %i",
                m.candidates,m.contacts,m.sleepingBodies,m.ccdHits),22,97,16,SKYBLUE);
        }
        EndDrawing();
    }
    if(w) WorldDestroy(w);
    CloseWindow();
    return 0;
}

