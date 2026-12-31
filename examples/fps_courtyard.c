#include "se/engine.h"
#include "raymath.h"
#include <math.h>
#include <stdio.h>

#define BALLS 12
static const char *vs=
"#version 330\n"
"in vec3 vertexPosition; in vec4 vertexColor; uniform mat4 mvp;"
"out vec3 pos; out vec4 color;"
"void main(){pos=vertexPosition;color=vertexColor;gl_Position=mvp*vec4(vertexPosition,1.0);}";
static const char *fs=
"#version 330\n"
"in vec3 pos; in vec4 color; out vec4 finalColor;"
"uniform vec3 eye; uniform float lightOn;"
"void main(){vec3 n=normalize(cross(dFdx(pos),dFdy(pos)));"
"vec3 sun=normalize(vec3(-0.5,1.0,0.35));"
"float d=max(dot(n,sun),0.0);"
"vec3 l1=vec3(-9,5,-7)-pos; vec3 l2=vec3(9,4,-9)-pos;"
"float a1=max(0.0,1.0-length(l1)/11.0); float a2=max(0.0,1.0-length(l2)/10.0);"
"vec3 lighting=vec3(0.30,0.36,0.44)+vec3(1.0,0.88,0.70)*d*0.8"
"+vec3(0.25,0.65,1.0)*max(dot(n,normalize(l1)),0.0)*a1*a1*2.5"
"+vec3(1.0,0.36,0.12)*max(dot(n,normalize(l2)),0.0)*a2*a2*2.5;"
"vec3 c=color.rgb*mix(vec3(1),lighting,lightOn);"
"float fog=clamp((length(eye-pos)-40.0)/65.0,0.0,1.0);"
"finalColor=vec4(mix(c,vec3(0.64,0.80,0.88),fog),color.a);}";
static World *world;
static Entity player,balls[BALLS],crate,rig;
static bool active[BALLS],lit=true,debug=false,captured=true,gravity=true;
static int nextBall,triggerCount,contactCount;
static float yaw,pitch,elapsed;
static char status[96]="Explore the courtyard";

static ObjectSpec Spec(const char *name,Vector3 p,Vector3 size,Color color,BodySpec body) {
    ObjectSpec s=ObjectDefaults(); s.name=name; s.transform.position=p;
    s.transform.scale=size; s.color=color; s.body=body; return s;
}
static Entity Box(const char *name,Vector3 p,Vector3 size,Color color) {
    return create.cube(world,Spec(name,p,size,color,StaticBody(SE_CUBE)));
}
static void Event(World *w,ContactEvent e,void *u) {
    (void)w; (void)u;
    if(e.type==TRIGGER_BEGIN) { triggerCount++; snprintf(status,sizeof(status),"Entered trigger zone"); }
    if(e.type==CONTACT_BEGIN) contactCount++;
}
static void Park(int i) {
    active[i]=false;
    SETransform t=TransformIdentity(); t.position=(Vector3){1000+i*3,-1000,0};
    transform.set(world,balls[i],t); physics.velocity(world,balls[i],(Vector3){0});
    EntitySetVisible(world,balls[i],false);
}
static void Setup(void) {
    if(world) WorldDestroy(world);
    world=WorldCreate(); if(!world) return;
    WorldEvents(world,Event,NULL);
    WorldGravity(world,(Vector3){0,gravity?-9.81f:0,0});
    Color stone={180,160,128,255}, wall={150,113,86,255}, teal={62,135,142,255};
    Box("ground",(Vector3){0,-0.5f,0},(Vector3){48,1,42},(Color){92,132,97,255});
    Box("north",(Vector3){0,1.5f,-20.5f},(Vector3){48,3,1},wall);
    Box("south",(Vector3){0,1.5f,20.5f},(Vector3){48,3,1},wall);
    Box("west",(Vector3){-23.5f,1.5f,0},(Vector3){1,3,40},wall);
    Box("east",(Vector3){23.5f,1.5f,0},(Vector3){1,3,40},wall);
    for(int z=-17;z<=17;z+=2) {
        ObjectSpec tile=Spec("tile",(Vector3){0,0.008f,(float)z},(Vector3){3.8f,0.012f,1.92f},
            (z%4==1 || z%4==-3)?stone:(Color){198,181,145,255},ObjectDefaults().body);
        create.cube(world,tile);
    }
    /* Stair test on the east side. */
    for(int i=0;i<6;i++) {
        float h=(i+1)*0.24f;
        Box("step",(Vector3){10,h/2,8-i*1.25f},(Vector3){4,h,1.25f},stone);
    }
    Box("landing",(Vector3){10,0.72f,-2},(Vector3){4,1.44f,6},stone);
    /* Collision lanes and columns. */
    for(int i=0;i<4;i++) {
        Box("barrier",(Vector3){-11,0.45f+i*0.22f,8-i*4.0f},(Vector3){4,0.9f+i*0.44f,1.1f},teal);
        create.cylinder(world,Spec("pillar",(Vector3){-18,1.8f,12-i*8.0f},
            (Vector3){1.4f,3.6f,1.4f},stone,StaticBody(SE_CYLINDER)));
    }
    BodySpec dynamic=DynamicBody(SE_CUBE,4); dynamic.restitution=0.15f;
    for(int i=0;i<3;i++) create.cube(world,Spec("crate",(Vector3){5,0.6f+i*1.22f,-12},
        (Vector3){1.2f,1.2f,1.2f},(Color){173,100,61,255},dynamic));
    crate=entity.find(world,"crate"); (void)crate;
    BodySpec zone=StaticBody(SE_CUBE); zone.trigger=true; zone.layer=2;
    create.cube(world,Spec("trigger",(Vector3){-5,1.2f,-10},(Vector3){3,2.4f,3},
        (Color){52,190,206,65},zone));
    rig=create.cube(world,Spec("rig",(Vector3){0,2,-16},(Vector3){1.2f,1.2f,1.2f},GOLD,ObjectDefaults().body));
    Entity child=create.cylinder(world,Spec("arm",(Vector3){0,1.4f,0},(Vector3){0.4f,1.5f,0.4f},SKYBLUE,ObjectDefaults().body));
    entity.parent(world,child,rig);
    for(int i=0;i<BALLS;i++) {
        BodySpec b=DynamicBody(SE_SPHERE,1); b.restitution=0.7f; b.friction=0.35f;
        balls[i]=create.sphere(world,Spec("ball",(Vector3){1000+i*3,-1000,0},
            (Vector3){0.42f,0.42f,0.42f},ORANGE,b));
        Park(i);
    }
    player=character.create(world,(Vector3){0,0.91f,16},(CharacterSpec){0.32f,1.8f,5,5.5f,0.3f,0});
    EntitySetVisible(world,player,false);
    yaw=0; pitch=0; nextBall=0; triggerCount=contactCount=0;
}
static Vector3 Forward(void) {
    return (Vector3){sinf(yaw)*cosf(pitch),sinf(pitch),-cosf(yaw)*cosf(pitch)};
}
static void Toss(Vector3 eye,Vector3 dir) {
    int i=nextBall; nextBall=(nextBall+1)%BALLS;
    SETransform t=TransformIdentity();
    t.scale=(Vector3){0.42f,0.42f,0.42f};
    t.position=Vector3Add(eye,Vector3Scale(dir,0.85f));
    transform.set(world,balls[i],t);
    physics.velocity(world,balls[i],Vector3Scale(dir,13));
    EntitySetVisible(world,balls[i],true); active[i]=true;
    snprintf(status,sizeof(status),"Ball tossed");
}
static void Hud(bool grounded) {
    DrawRectangle(12,12,440,150,Fade((Color){22,32,40,255},0.88f));
    DrawText("SE 3.9 / PHYSICS COURTYARD",24,22,22,WHITE);
    DrawText("WASD move | Mouse look | Space jump",24,53,17,RAYWHITE);
    DrawText("Left click toss ball | E raycast impulse",24,75,17,RAYWHITE);
    DrawText("L lighting | G gravity | B contacts",24,97,17,RAYWHITE);
    DrawText("R reset | Tab cursor | Esc quit",24,119,17,RAYWHITE);
    DrawText(TextFormat("Ground %s | Contacts %d | Triggers %d",grounded?"yes":"no",contactCount,triggerCount),
             24,140,15,SKYBLUE);
    int x=GetScreenWidth()/2,y=GetScreenHeight()/2;
    DrawCircle(x,y,3,BLACK); DrawCircle(x,y,2,WHITE);
    DrawRectangle(12,GetScreenHeight()-38,480,26,Fade(BLACK,0.65f));
    DrawText(status,22,GetScreenHeight()-33,16,WHITE);
}
int main(void) {
    InitWindow(1280,760,"Simple Engine 3.9 - FPS Physics Courtyard");
    SetTargetFPS(60);
    Shader shader=LoadShaderFromMemory(vs,fs);
    int eyeLoc=GetShaderLocation(shader,"eye"), lightLoc=GetShaderLocation(shader,"lightOn");
    Setup();
    if(!world) { UnloadShader(shader); CloseWindow(); return 1; }
    DisableCursor();
    while(!WindowShouldClose() && world) {
        float dt=fminf(GetFrameTime(),0.05f); elapsed+=dt;
        if(IsKeyPressed(KEY_TAB)) { captured=!captured; if(captured) DisableCursor(); else EnableCursor(); }
        if(IsKeyPressed(KEY_R)) { Setup(); snprintf(status,sizeof(status),"World reset"); if(!world) break; }
        if(IsKeyPressed(KEY_L)) lit=!lit;
        if(IsKeyPressed(KEY_B)) debug=!debug;
        if(IsKeyPressed(KEY_G)) { gravity=!gravity; WorldGravity(world,(Vector3){0,gravity?-9.81f:0,0}); }
        if(captured) {
            Vector2 m=GetMouseDelta(); yaw+=m.x*0.0025f; pitch=Clamp(pitch-m.y*0.0025f,-1.45f,1.45f);
        }
        Vector3 forward=Forward(), flat={sinf(yaw),0,-cosf(yaw)}, right={cosf(yaw),0,sinf(yaw)};
        float f=(float)IsKeyDown(KEY_W)-(float)IsKeyDown(KEY_S);
        float r=(float)IsKeyDown(KEY_D)-(float)IsKeyDown(KEY_A);
        Vector3 move=Vector3Add(Vector3Scale(flat,f),Vector3Scale(right,r));
        WorldStep(world,dt);
        character.move(world,player,move,IsKeyPressed(KEY_SPACE),dt);
        Vector3 center=transform.position(world,player), eye=Vector3Add(center,(Vector3){0,0.65f,0});
        if(captured && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) Toss(eye,forward);
        if(IsKeyPressed(KEY_E)) {
            RayHit hit;
            if(physics.raycast(world,Vector3Add(eye,Vector3Scale(forward,0.5f)),forward,30,~0u,&hit) && hit.entity!=player) {
                physics.impulse(world,hit.entity,Vector3Scale(forward,7));
                snprintf(status,sizeof(status),"Ray hit collider at %.1f units",hit.distance);
            } else snprintf(status,sizeof(status),"Ray missed");
        }
        for(int i=0;i<BALLS;i++) if(active[i] && transform.position(world,balls[i]).y < -12) Park(i);
        SETransform rt=transform.local(world,rig); rt.rotation.y+=25*dt; transform.set(world,rig,rt);
        Camera3D cam={0}; cam.position=eye; cam.target=Vector3Add(eye,forward);
        cam.up=(Vector3){0,1,0}; cam.fovy=65; cam.projection=CAMERA_PERSPECTIVE;
        float on=lit?1.0f:0.0f;
        SetShaderValue(shader,eyeLoc,&eye,SHADER_UNIFORM_VEC3);
        SetShaderValue(shader,lightLoc,&on,SHADER_UNIFORM_FLOAT);
        BeginDrawing(); ClearBackground((Color){164,207,224,255});
        BeginMode3D(cam);
        BeginShaderMode(shader); WorldDraw(world); EndShaderMode();
        if(debug) PhysicsDebugDraw(world);
        /* Predicted free-flight arc, before collisions. */
        for(int i=1;i<=18;i++) {
            float t=i*0.045f;
            Vector3 p=Vector3Add(Vector3Add(eye,Vector3Scale(forward,0.85f+13*t)),
                                  (Vector3){0,gravity?-4.905f*t*t:0,0});
            DrawSphere(p,0.025f,YELLOW);
        }
        EndMode3D();
        Hud(character.grounded(world,player));
        EndDrawing();
    }
    WorldDestroy(world); UnloadShader(shader); EnableCursor(); CloseWindow(); return 0;
}

