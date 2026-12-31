#include "se/engine.h"
#include <math.h>
#include <stdio.h>

static int contacts,triggers,ends;
static Entity ball,rig,player,platform,extra;
static World *w;
static bool gravity=true,orbit=false,debug=false;
typedef struct { float temperature; } Sensor;
static float elapsed;
static char status[128]="Ready";
static void Contact(World *world,ContactEvent e,void *u) {
    (void)world; (void)u;
    if(e.type==CONTACT_BEGIN) contacts++;
    if(e.type==TRIGGER_BEGIN) triggers++;
    if(e.type==CONTACT_END || e.type==TRIGGER_END) ends++;
}
static ObjectSpec Spec(const char *name,Vector3 p,Vector3 size,Color color,BodySpec body) {
    ObjectSpec s=ObjectDefaults(); s.name=name; s.transform.position=p;
    s.transform.scale=size; s.color=color; s.body=body; return s;
}
static BodySpec NoBody(void) { return ObjectDefaults().body; }
static void Setup(void) {
    WorldEvents(w,Contact,NULL);
    create.cube(w,Spec("floor",(Vector3){0,-0.5f,0},(Vector3){36,1,28},(Color){89,133,105,255},StaticBody(SE_CUBE)));
    create.cube(w,Spec("wall",(Vector3){0,1,-13.5f},(Vector3){36,2,1},BEIGE,StaticBody(SE_CUBE)));
    create.cube(w,Spec("step",(Vector3){7,0.15f,5},(Vector3){4,0.3f,3},GOLD,StaticBody(SE_CUBE)));
    create.cube(w,Spec("step2",(Vector3){7,0.4f,2.5f},(Vector3){4,0.8f,2},ORANGE,StaticBody(SE_CUBE)));
    ball=create.sphere(w,Spec("ball",(Vector3){-8,5,0},(Vector3){1,1,1},ORANGE,DynamicBody(SE_SPHERE,2)));
    rig=create.cube(w,Spec("rig",(Vector3){-8,1,-7},(Vector3){1.5f,1.5f,1.5f},GOLD,NoBody()));
    Entity child=create.cylinder(w,Spec("child",(Vector3){0,1.4f,0},(Vector3){0.6f,1.3f,0.6f},SKYBLUE,NoBody()));
    entity.parent(w,child,rig);
    Entity tip=create.capsule(w,Spec("tip",(Vector3){0,1,0},(Vector3){0.5f,1,0.5f},PURPLE,NoBody()));
    entity.parent(w,tip,child);
    BodySpec trigger=StaticBody(SE_CUBE); trigger.trigger=true; trigger.layer=2;
    create.cube(w,Spec("trigger",(Vector3){-3,1,0},(Vector3){1,2,4},(Color){60,200,220,90},trigger));
    platform=create.cube(w,Spec("platform",(Vector3){1,1,-8},(Vector3){3,0.4f,3},BLUE,KinematicBody(SE_CUBE)));
    BodySpec crate=DynamicBody(SE_CUBE,3); crate.friction=0.7f; crate.restitution=0.2f;
    create.cube(w,Spec("crate",(Vector3){-12,1,5},(Vector3){1.5f,1.5f,1.5f},MAROON,crate));
    create.cube(w,Spec("crate",(Vector3){-12,1,5},(Vector3){1.5f,1.5f,1.5f},MAROON,crate));
    player=character.create(w,(Vector3){7,1,8},(CharacterSpec){0.35f,1.8f,4,5,0.35f,0});
    extra=0;
    int sensor=component.registerType(w,"Sensor",sizeof(Sensor));
    Sensor *data=component.add(w,rig,sensor);
    if(data) data->temperature=21;
    prefab.save(w,rig,"build/rig.prefab");
}
static void Reset(void) {
    if(w) WorldDestroy(w);
    w=WorldCreate(); if(w) Setup();
    contacts=triggers=ends=0; elapsed=0; gravity=true;
}
static void Label(Camera3D cam,Vector3 p,const char *label) {
    Vector2 s=GetWorldToScreen(p,cam);
    int width=MeasureText(label,15);
    DrawRectangle((int)s.x-width/2-4,(int)s.y-2,width+8,20,Fade(BLACK,0.7f));
    DrawText(label,(int)s.x-width/2,(int)s.y,15,WHITE);
}
int main(void) {
    InitWindow(1280,760,"SE 3.9 - Systems Showcase");
    SetTargetFPS(60);
    Reset();
    if(!w) { CloseWindow(); return 1; }
    Camera3D cam={0}; cam.position=(Vector3){25,23,30}; cam.target=(Vector3){0,0,-1};
    cam.up=(Vector3){0,1,0}; cam.fovy=55; cam.projection=CAMERA_PERSPECTIVE;
    RayHit hit={0}; bool hasHit=false;
    while(!WindowShouldClose() && w) {
        float dt=GetFrameTime(); elapsed+=dt;
        if(IsKeyPressed(KEY_R)) { Reset(); snprintf(status,sizeof(status),"World reset"); if(!w) break; }
        if(IsKeyPressed(KEY_G)) { gravity=!gravity; WorldGravity(w,(Vector3){0,gravity?-9.81f:0,0}); }
        if(IsKeyPressed(KEY_SPACE)) {
            SETransform t=transform.local(w,ball); t.position=(Vector3){-8,4,0}; transform.set(w,ball,t);
            physics.velocity(w,ball,(Vector3){5,3,0});
            snprintf(status,sizeof(status),"Ball launched with initial velocity");
        }
        if(IsKeyDown(KEY_T)) physics.torque(w,entity.find(w,"crate"),(Vector3){0,15,0});
        if(IsKeyDown(KEY_F)) physics.force(w,ball,(Vector3){12,0,0});
        if(IsKeyDown(KEY_T)) physics.torque(w,entity.find(w,"crate"),(Vector3){0,15,0});
        if(IsKeyPressed(KEY_I)) physics.impulse(w,ball,(Vector3){0,8,0});
        if(IsKeyPressed(KEY_O)) orbit=!orbit;
        if(IsKeyPressed(KEY_B)) debug=!debug;
        if(IsKeyPressed(KEY_P)) {
            extra=prefab.spawn(w,"build/rig.prefab",TransformIdentity());
            SETransform t=transform.local(w,extra); t.position=(Vector3){-12,1,-9}; transform.set(w,extra,t);
            snprintf(status,sizeof(status),"Prefab spawned");
        }
        if(IsKeyPressed(KEY_D)) { extra=entity.duplicate(w,rig); snprintf(status,sizeof(status),"Entity duplicated"); }
        if(IsKeyPressed(KEY_DELETE) && extra) { entity.destroy(w,extra); extra=0; }
        if(IsKeyPressed(KEY_F5)) snprintf(status,sizeof(status),"%s",scene.save(w,"build/showcase.scene")?"Scene saved":"Save failed");
        if(IsKeyPressed(KEY_F9)) {
            World *loaded=scene.load("build/showcase.scene");
            if(loaded) {
                /* Controller runtime state is not serialized in this preview. */
                WorldDestroy(w); w=loaded; WorldEvents(w,Contact,NULL);
                ball=entity.find(w,"ball"); rig=entity.find(w,"rig"); platform=entity.find(w,"platform");
                player=character.create(w,(Vector3){7,1,8},(CharacterSpec){0.35f,1.8f,4,5,0.35f,0});
                extra=0; snprintf(status,sizeof(status),"Scene loaded; controller recreated");
            } else snprintf(status,sizeof(status),"Save a scene first");
        }
        SETransform r=transform.local(w,rig); r.rotation.y+=40*dt; transform.set(w,rig,r);
        platform=entity.find(w,"platform");
        SETransform p=transform.local(w,platform); p.position.x=1+sinf(elapsed)*2; transform.set(w,platform,p);
        WorldStep(w,dt);
        Vector3 input={(float)IsKeyDown(KEY_RIGHT)-(float)IsKeyDown(KEY_LEFT),0,
                       (float)IsKeyDown(KEY_DOWN)-(float)IsKeyDown(KEY_UP)};
        character.move(w,player,input,IsKeyPressed(KEY_J),dt);
        if(orbit) cam.position=(Vector3){39*sinf(elapsed*0.2f),24,39*cosf(elapsed*0.2f)};
        Vector3 dir={cam.target.x-cam.position.x,cam.target.y-cam.position.y,cam.target.z-cam.position.z};
        hasHit=physics.raycast(w,cam.position,dir,100,~0u,&hit);
        BeginDrawing(); ClearBackground((Color){164,207,229,255});
        BeginMode3D(cam); WorldDraw(w);
        if(debug) PhysicsDebugDraw(w);
        if(hasHit) DrawSphere(hit.point,0.12f,RED);
        EndMode3D();
        Label(cam,(Vector3){-8,7,0},"Dynamic ball");
        Label(cam,(Vector3){-8,4,-7},"Hierarchy");
        Label(cam,(Vector3){-3,3,0},"Trigger");
        Label(cam,(Vector3){1,3,-8},"Kinematic");
        Label(cam,(Vector3){7,3,8},"Character");
        DrawRectangle(10,10,465,170,Fade((Color){22,34,43,255},0.9f));
        DrawText("SE 3.1 / SYSTEMS SHOWCASE",22,19,21,WHITE);
        DrawText("SPACE launch | F hold force | I impulse | T torque",22,48,16,WHITE);
        DrawText("Arrows move character | J jump | G gravity",22,69,16,WHITE);
        DrawText("O orbit | P prefab | D duplicate | Delete remove",22,90,16,WHITE);
        DrawText("F5 save | F9 load | R reset | ESC quit",22,111,16,WHITE);
        DrawText(TextFormat("Contacts %i  Triggers %i  Ends %i",contacts,triggers,ends),22,132,16,SKYBLUE);
        DrawText(TextFormat("Ray %s | Grounded %s",hasHit?"hit":"miss",character.grounded(w,player)?"yes":"no"),22,153,16,SKYBLUE);
        PhysicsStats stats=PhysicsGetStats(w);
        DrawText(TextFormat("B debug contacts | candidates %i | contacts %i",stats.candidates,stats.contacts),
                 16,GetScreenHeight()-48,17,DARKBLUE);
        DrawText(status,16,GetScreenHeight()-26,17,DARKBLUE);
        EndDrawing();
    }
    WorldDestroy(w); CloseWindow(); return 0;
}


