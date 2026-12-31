#include "se/asset.h"
#include <stdio.h>

int main(void) {
    InitWindow(1000,650,"SE 3.9 - Quickstart");
    SetTargetFPS(60);
    Renderer *r=RenderCreate(RenderDefaults());
    World *w=WorldCreate();
    if(!r || !w) { WorldDestroy(w); RenderDestroy(r); CloseWindow(); return 1; }

    ObjectSpec floor=ObjectDefaults();
    floor.transform.position=(Vector3){0,-0.5f,0};
    floor.transform.scale=(Vector3){16,1,12};
    floor.color=(Color){105,125,140,255}; floor.body=StaticBody(SE_CUBE);
    create.cube(w,floor);

    ObjectSpec ball=ObjectDefaults();
    ball.transform.position=(Vector3){-3,4,0}; ball.color=ORANGE;
    ball.body=DynamicBody(SE_SPHERE,1); ball.body.restitution=0.75f;
    Entity body=create.sphere(w,ball);

    GLBReport report;
    GLBAssetID asset=RenderLoadGLB(r,"assets/sample.glb",&report);
    if(!asset) fprintf(stderr,"Asset: %s\n",report.message);
    SETransform pose=TransformIdentity(); pose.position=(Vector3){2,1,0};
    Camera3D camera={0}; camera.position=(Vector3){9,7,11};
    camera.target=(Vector3){0,1,0}; camera.up=(Vector3){0,1,0};
    camera.fovy=50; camera.projection=CAMERA_PERSPECTIVE;
    while(!WindowShouldClose()) {
        if(IsKeyPressed(KEY_SPACE)) physics.impulse(w,body,(Vector3){0,5,0});
        WorldStep(w,GetFrameTime());
        RenderBackground(r,(Color){164,207,229,255});
        BeginDrawing(); ClearBackground((Color){164,207,229,255});
        RenderBegin(r,camera);
        RenderWorld(r,w,camera);
        if(asset) RenderDrawGLB(r,asset,pose);
        RenderEnd(r);
        DrawText("Space adds an upward impulse",16,16,20,WHITE);
        EndDrawing();
    }
    RenderReleaseGLB(r,asset); WorldDestroy(w); RenderDestroy(r); CloseWindow(); return 0;
}
