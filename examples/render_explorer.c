#include "se/engine.h"
#include "raymath.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static World *world;
static Renderer *renderer;
static Entity player;
static GLBAssetID bottle;
static bool cursorCaptured=true,showHud=true,flashlight=false;
static float yaw=0.0f,pitch=0.0f;

static ObjectSpec Object(const char *name,Vector3 position,Vector3 scale,Color color,BodySpec body) {
    ObjectSpec spec=ObjectDefaults();
    spec.name=name; spec.transform.position=position; spec.transform.scale=scale;
    spec.color=color; spec.body=body; return spec;
}
static Entity Box(const char *name,Vector3 p,Vector3 s,Color c) {
    return create.cube(world,Object(name,p,s,c,StaticBody(SE_CUBE)));
}
static Entity Cylinder(const char *name,Vector3 p,Vector3 s,Color c) {
    return create.cylinder(world,Object(name,p,s,c,StaticBody(SE_CYLINDER)));
}
static void AddLamp(const char *name,Vector3 p,Color c) {
    Cylinder(name,(Vector3){p.x,p.y-0.8f,p.z},(Vector3){0.18f,1.6f,0.18f},(Color){65,70,78,255});
    create.sphere(world,Object("lamp-glow",p,(Vector3){0.28f,0.28f,0.28f},c,ObjectDefaults().body));
}
static bool BuildWorld(void) {
    world=WorldCreate(); if(!world) return false;
    WorldGravity(world,(Vector3){0,-9.81f,0});
    Color slate={91,112,126,255}, stone={132,148,155,255}, gold={190,133,62,255};
    Box("courtyard-floor",(Vector3){0,-0.5f,0},(Vector3){52,1,52},(Color){126,145,133,255});
    /* Walkable perimeter and gateways. */
    Box("back-wall-left",(Vector3){-14,3,-25},(Vector3){24,6,1},slate);
    Box("back-wall-right",(Vector3){17,3,-25},(Vector3){18,6,1},slate);
    Box("back-wall-lintel",(Vector3){3,5.2f,-25},(Vector3){4,1.6f,1},slate);
    Box("left-wall",(Vector3){-25,3,0},(Vector3){1,6,50},slate);
    Box("right-wall",(Vector3){25,3,0},(Vector3){1,6,50},slate);
    Box("front-wall-left",(Vector3){-17,3,25},(Vector3){18,6,1},slate);
    Box("front-wall-right",(Vector3){17,3,25},(Vector3){18,6,1},slate);
    /* Main sculpture platform with columns that make shadow edges easy to see. */
    Box("display-plinth",(Vector3){0,0.4f,-11},(Vector3){12,0.8f,9},(Color){162,151,128,255});
    Box("upper-plinth",(Vector3){0,0.92f,-11},(Vector3){9,0.24f,6},(Color){202,186,151,255});
    for(int i=0;i<5;i++) {
        float x=-9.0f+i*4.5f;
        Cylinder("stone-column",(Vector3){x,2.2f,-19},(Vector3){1.25f,4.4f,1.25f},stone);
        Cylinder("column-cap",(Vector3){x,4.55f,-19},(Vector3){1.8f,0.36f,1.8f},gold);
        Box("walkway-paver",(Vector3){x,0.04f,4},(Vector3){3.9f,0.08f,3.9f},
            (i%2)?(Color){174,166,143,255}:(Color){201,190,160,255});
    }
    /* Stepped side route and a small obstacle course. */
    for(int i=0;i<7;i++) {
        float h=0.22f*(float)(i+1);
        Box("climb-step",(Vector3){14,h*0.5f,-3.0f-(float)i*1.6f},(Vector3){5,h,1.6f},stone);
    }
    for(int i=0;i<4;i++) {
        Box("low-barrier",(Vector3){-13,0.45f,-2+(float)i*5},(Vector3){5,0.9f,0.8f},
            (Color){74,132,143,255});
    }
    /* Small geometric human sentinel gives the explorer a clear scale target. */
    Color coat={42,112,133,255},pants={48,57,71,255},skin={214,167,124,255};
    create.cylinder(world,Object("sentinel-torso",(Vector3){0,2.12f,-11},(Vector3){0.68f,1.12f,0.42f},coat,ObjectDefaults().body));
    create.sphere(world,Object("sentinel-head",(Vector3){0,2.95f,-11},(Vector3){0.42f,0.5f,0.4f},skin,ObjectDefaults().body));
    create.cylinder(world,Object("sentinel-left-leg",(Vector3){-0.2f,1.27f,-11},(Vector3){0.25f,0.88f,0.28f},pants,ObjectDefaults().body));
    create.cylinder(world,Object("sentinel-right-leg",(Vector3){0.2f,1.27f,-11},(Vector3){0.25f,0.88f,0.28f},pants,ObjectDefaults().body));
    create.cylinder(world,Object("sentinel-left-arm",(Vector3){-0.52f,2.16f,-11},(Vector3){0.22f,0.95f,0.24f},coat,ObjectDefaults().body));
    create.cylinder(world,Object("sentinel-right-arm",(Vector3){0.52f,2.16f,-11},(Vector3){0.22f,0.95f,0.24f},coat,ObjectDefaults().body));
    /* Crates are dynamic so the explorer can bump and push them. */
    BodySpec crateBody=DynamicBody(SE_CUBE,5.0f); crateBody.friction=0.8f; crateBody.restitution=0.12f;
    for(int i=0;i<4;i++) {
        ObjectSpec crate=Object("pushable-crate",(Vector3){-4.0f+(float)(i%2)*1.5f,0.65f+(float)(i/2)*1.35f,-5},
            (Vector3){1.2f,1.2f,1.2f},(i%2)?(Color){170,105,61,255}:(Color){119,82,57,255},crateBody);
        create.cube(world,crate);
    }
    AddLamp("warm-lamp",(Vector3){-18,2.9f,-9},(Color){255,184,94,255});
    AddLamp("cool-lamp",(Vector3){18,2.9f,-9},(Color){101,192,255,255});
    AddLamp("warm-lamp",(Vector3){-18,2.9f,12},(Color){255,184,94,255});
    AddLamp("cool-lamp",(Vector3){18,2.9f,12},(Color){101,192,255,255});
    player=character.create(world,(Vector3){0,0.91f,17},(CharacterSpec){0.34f,1.8f,4.8f,7.0f,0.3f,0});
    if(!player) return false;
    EntitySetVisible(world,player,false);
    return true;
}
static void DrawHud(bool grounded,RenderSettings settings) {
    int w=GetScreenWidth(),h=GetScreenHeight();
    if(showHud) {
        DrawRectangle(18,18,575,180,Fade((Color){16,23,31,255},0.88f));
        DrawText("SE 5.13  |  R3D EXPLORATION TEST",34,30,23,WHITE);
        DrawText("WASD move   Mouse look   Space jump   Shift sprint",34,64,17,RAYWHITE);
        DrawText("1 sun shadows   2 SSAO   F flashlight   Tab cursor",34,89,17,RAYWHITE);
        DrawText("F12 capture screenshot   Esc quit",34,114,17,RAYWHITE);
        DrawText(TextFormat("Grounded: %s   Sun shadows: %s (%u)   SSAO: %s (%d samples)",
            grounded?"yes":"no",settings.shadows?"on":"off",settings.shadowResolution,
            settings.ssao?"on":"off",settings.ssaoSampleCount),34,149,16,SKYBLUE);
        DrawText(TextFormat("Renderer: %s   Objects: %d   Draws: %d",RenderBackendName(),
            RenderGetStats(renderer).submitted,RenderGetStats(renderer).drawCalls),34,173,15,LIGHTGRAY);
    }
    DrawCircle(w/2,h/2,3,BLACK); DrawCircle(w/2,h/2,1.5f,WHITE);
    if(!cursorCaptured) DrawText("Cursor released: press Tab to recapture",w/2-180,h-42,18,YELLOW);
}
int main(int argc,char **argv) {
    bool captureMode=argc>1 && !strcmp(argv[1],"--capture");
    int captureFrame=0;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_WINDOW_MAXIMIZED|FLAG_MSAA_4X_HINT);
    InitWindow(1440,900,"SE 5.13 - R3D Shadow and SSAO Explorer");
    SetTargetFPS(120);
    renderer=RenderCreate(RenderDefaults());
    if(!renderer) { CloseWindow(); return 1; }
    RenderBackground(renderer,(Color){94,139,168,255});
    RenderSun(renderer,(SunSpec){{-0.55f,-1.0f,-0.45f},{255,239,211,255},2.0f});
    RenderAmbient(renderer,(Color){160,187,209,255},0.42f);
    RenderSettings settings=RenderSettingsDefaults();
    settings.shadows=true; settings.shadowResolution=1024; settings.shadowDistance=80;
    settings.shadowDepthBias=0.0008f; settings.shadowSlopeBias=0.002f;
    settings.shadowSoftness=2.0f; settings.shadowOpacity=0.9f;
    settings.ssao=true; settings.ssaoSampleCount=8; settings.ssaoRadius=0.75f;
    settings.ssaoBias=0.035f; settings.ssaoIntensity=1.0f; settings.ssaoPower=1.1f;
    if(!RenderSetSettings(renderer,settings) || !BuildWorld()) {
        fprintf(stderr,"Could not initialize renderer settings or exploration scene.\n");
        if(world) WorldDestroy(world);
        RenderDestroy(renderer); CloseWindow(); return 1;
    }
    GLBReport glbReport={0};
    bottle=RenderLoadGLB(renderer,"assets/water_bottle.glb",&glbReport);
    if(!bottle) fprintf(stderr,"Optional GLB prop failed: %s\n",glbReport.message);
    DisableCursor();
    float yawLocal=yaw,pitchLocal=pitch;
    while(!WindowShouldClose()) {
        float dt=fminf(GetFrameTime(),0.05f);
        if(IsKeyPressed(KEY_TAB)) { cursorCaptured=!cursorCaptured; if(cursorCaptured)DisableCursor();else EnableCursor(); }
        if(cursorCaptured) {
            Vector2 delta=GetMouseDelta(); yawLocal+=delta.x*0.0025f;
            pitchLocal=Clamp(pitchLocal-delta.y*0.0025f,-1.48f,1.48f);
        }
        Vector3 flatForward={sinf(yawLocal),0,-cosf(yawLocal)};
        Vector3 right={cosf(yawLocal),0,sinf(yawLocal)};
        Vector3 move=Vector3Add(Vector3Scale(flatForward,(float)IsKeyDown(KEY_W)-(float)IsKeyDown(KEY_S)),
                                Vector3Scale(right,(float)IsKeyDown(KEY_D)-(float)IsKeyDown(KEY_A)));
        float moveSpeed=IsKeyDown(KEY_LEFT_SHIFT)?1.5f:1.0f;
        move=Vector3Scale(move,moveSpeed);
        WorldStep(world,dt);
        character.move(world,player,move,IsKeyPressed(KEY_SPACE),dt);
        if(IsKeyPressed(KEY_ONE)) { settings.shadows=!settings.shadows; if(!RenderSetSettings(renderer,settings))settings.shadows=!settings.shadows; }
        if(IsKeyPressed(KEY_TWO)) { settings.ssao=!settings.ssao; if(!RenderSetSettings(renderer,settings))settings.ssao=!settings.ssao; }
        if(IsKeyPressed(KEY_H)) showHud=!showHud;
        if(IsKeyPressed(KEY_F)) flashlight=!flashlight;
        if(IsKeyPressed(KEY_F12)) SEAgentCaptureScreenshot("build/render_explorer_capture.png");
        Vector3 center=transform.position(world,player);
        Vector3 eye=Vector3Add(center,(Vector3){0,0.63f,0});
        Vector3 forward={sinf(yawLocal)*cosf(pitchLocal),sinf(pitchLocal),-cosf(yawLocal)*cosf(pitchLocal)};
        RenderSpot(renderer,0,(LocalLightSpec){eye,forward,(Color){255,225,180,255},flashlight?9.0f:0.0f,flashlight?18.0f:0.01f,22,38});
        Camera3D camera={0}; camera.position=eye; camera.target=Vector3Add(eye,forward);
        camera.up=(Vector3){0,1,0}; camera.fovy=68; camera.projection=CAMERA_PERSPECTIVE;
        BeginDrawing(); ClearBackground((Color){94,139,168,255});
        RenderBegin(renderer,camera); RenderWorld(renderer,world,camera);
        if(bottle) {
            SETransform model=TransformIdentity(); model.position=(Vector3){0,1.08f,-11}; model.scale=(Vector3){1.4f,1.4f,1.4f};
            RenderDrawGLB(renderer,bottle,model);
            model.position=(Vector3){-3,1.08f,-11}; model.rotation.y=90; RenderDrawGLB(renderer,bottle,model);
            model.position=(Vector3){3,1.08f,-11}; model.rotation.y=-90; RenderDrawGLB(renderer,bottle,model);
        }
        RenderEnd(renderer);
        DrawHud(character.grounded(world,player),settings);
        EndDrawing();
        if(captureMode && ++captureFrame==3) {
            if(!SEAgentCaptureScreenshot("build/render_explorer_capture.png")) {
                fprintf(stderr,"Could not save render_explorer_capture.png\n");
                break;
            }
            break;
        }
    }
    if(bottle) RenderReleaseGLB(renderer,bottle);
    WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
}
