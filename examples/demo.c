#include "se/engine.h"
#include <stdio.h>
static int count;
static void Contact(World *w,ContactEvent e,void *u) {
    (void)w; (void)u;
    if(e.type==CONTACT_BEGIN || e.type==TRIGGER_BEGIN) count++;
}
int main(void) {
    InitWindow(1100,700,"Simple Engine 3.1 Preview");
    SetTargetFPS(60);
    World *w=WorldCreate();
    if(!w) { CloseWindow(); return 1; }
    WorldEvents(w,Contact,NULL);
    ObjectSpec floor=ObjectDefaults();
    floor.name="Floor"; floor.transform.position=(Vector3){0,-0.5f,0};
    floor.transform.scale=(Vector3){30,1,30}; floor.color=GREEN;
    floor.body=StaticBody(SE_CUBE); create.cube(w,floor);
    ObjectSpec ball=ObjectDefaults();
    ball.name="Ball"; ball.transform.position=(Vector3){0,6,0};
    ball.color=ORANGE; ball.body=DynamicBody(SE_SPHERE,2);
    ball.body.restitution=0.75f;
    Entity b=create.sphere(w,ball);
    ObjectSpec marker=ObjectDefaults();
    marker.color=GOLD; marker.transform.position=(Vector3){-4,1,0};
    Entity parent=create.cube(w,marker);
    marker.transform.position=(Vector3){0,1,0}; marker.color=SKYBLUE;
    Entity child=create.sphere(w,marker);
    entity.parent(w,child,parent);
    CharacterSpec cs={0.35f,1.8f,4,5,0.25f,0};
    Entity player=character.create(w,(Vector3){4,1,4},cs);
    Camera3D cam={0}; cam.position=(Vector3){14,11,18}; cam.target=(Vector3){0,1,0};
    cam.up=(Vector3){0,1,0}; cam.fovy=60; cam.projection=CAMERA_PERSPECTIVE;
    while(!WindowShouldClose()) {
        float dt=GetFrameTime();
        WorldStep(w,dt);
        if(IsKeyPressed(KEY_SPACE)) {
            SETransform t=transform.local(w,b); t.position=(Vector3){0,6,0}; transform.set(w,b,t);
            physics.velocity(w,b,(Vector3){2,0,0});
        }
        Vector3 input={(float)IsKeyDown(KEY_D)-(float)IsKeyDown(KEY_A),0,
                       (float)IsKeyDown(KEY_S)-(float)IsKeyDown(KEY_W)};
        character.move(w,player,input,IsKeyPressed(KEY_J),dt);
        BeginDrawing(); ClearBackground(SKYBLUE);
        BeginMode3D(cam); WorldDraw(w); DrawGrid(30,1); EndMode3D();
        DrawText("SE 3.1 PREVIEW | SPACE reset ball | WASD move | J jump",15,15,20,DARKBLUE);
        DrawText(TextFormat("Contact events: %i",count),15,43,18,DARKBLUE);
        EndDrawing();
    }
    WorldDestroy(w); CloseWindow(); return 0;
}




