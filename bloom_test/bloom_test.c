#include "se/engine.h"
#include <raymath.h>
#include <math.h>
#include <string.h>

static Entity AddEmissive(World *world,Renderer *renderer,Vector3 pos,Vector3 scale,Color color,float emission,bool sphere) {
    ObjectSpec object=ObjectDefaults();
    object.transform.position=pos; object.transform.scale=scale; object.color=color;
    Entity entity=sphere?create.sphere(world,object):create.cube(world,object);
    MaterialSpec material=MaterialMetal(color); material.roughness=0.24f; material.emission=emission;
    RenderBindMaterial(renderer,world,entity,material);
    return entity;
}

static void Apply(Renderer *renderer,RenderSettings settings) {
    if(!RenderSetSettings(renderer,settings)) TraceLog(LOG_WARNING,"Bloom test settings were rejected");
}

int main(int argc, char **argv) {
    bool smokeBloom = argc > 1 && strcmp(argv[1], "--smoke-bloom") == 0;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(1280,720,"SE 5.15 | Bloom Test"); SetTargetFPS(60);
    Renderer *renderer=RenderCreate(RenderDefaults()); World *world=WorldCreate();
    if(!renderer||!world) { WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 1; }

    RenderSettings settings=RenderSettingsDefaults();
    settings.lighting=true; settings.tonemap=RENDER_TONEMAP_ACES; settings.exposure=1.0f;
    settings.bloom=smokeBloom; settings.bloomMode=RENDER_BLOOM_MIX;
    settings.bloomThreshold=1.0f; settings.bloomSoftThreshold=0.5f;
    settings.bloomIntensity=0.20f; settings.bloomLevels=0.5f; settings.bloomFilterRadius=1.0f;
    Apply(renderer,settings);
    RenderAmbient(renderer,(Color){90,105,130,255},0.22f);
    RenderSun(renderer,(SunSpec){{-0.45f,-1.0f,-0.35f},(Color){210,225,255,255},1.3f});

    ObjectSpec floor=ObjectDefaults(); floor.transform.position=(Vector3){0,-0.2f,0};
    floor.transform.scale=(Vector3){18,0.4f,12}; floor.color=(Color){48,55,69,255}; create.cube(world,floor);
    AddEmissive(world,renderer,(Vector3){0,2.1f,0},(Vector3){1.25f,1.25f,1.25f},(Color){255,230,170,255},7.0f,true);
    AddEmissive(world,renderer,(Vector3){-3.1f,1.5f,0},(Vector3){1.1f,1.1f,1.1f},(Color){255,45,30,255},5.5f,true);
    AddEmissive(world,renderer,(Vector3){0,1.5f,-2.4f},(Vector3){1.1f,1.1f,1.1f},(Color){35,125,255,255},5.5f,true);
    AddEmissive(world,renderer,(Vector3){3.1f,1.5f,0},(Vector3){1.1f,1.1f,1.1f},(Color){35,255,125,255},5.5f,true);
    AddEmissive(world,renderer,(Vector3){-3.0f,0.5f,-4.0f},(Vector3){2.6f,0.16f,0.3f},(Color){255,45,30,255},4.0f,false);
    AddEmissive(world,renderer,(Vector3){0.0f,0.5f,-4.0f},(Vector3){2.6f,0.16f,0.3f},(Color){40,135,255,255},4.0f,false);
    AddEmissive(world,renderer,(Vector3){3.0f,0.5f,-4.0f},(Vector3){2.6f,0.16f,0.3f},(Color){35,255,125,255},4.0f,false);

    Camera3D camera={.position={8,5,10},.target={0,1,0},.up={0,1,0},.fovy=52,.projection=CAMERA_PERSPECTIVE};
    bool automatic=false;
    int smokeFrames = 0;
    while(!WindowShouldClose()) {
        float dt=GetFrameTime();
        float orbit=(IsKeyDown(KEY_LEFT)?1.0f:0.0f)-(IsKeyDown(KEY_RIGHT)?1.0f:0.0f);
        if(orbit!=0.0f) {
            Vector3 offset=Vector3Subtract(camera.position,camera.target);
            float angle=orbit*dt*0.65f,c=cosf(angle),s=sinf(angle);
            camera.position=(Vector3){camera.target.x+offset.x*c+offset.z*s, camera.position.y,
                                      camera.target.z-offset.x*s+offset.z*c};
        }
        if(IsKeyPressed(KEY_B))settings.bloom=!settings.bloom;
        if(IsKeyPressed(KEY_T))settings.bloomMode=(RenderBloomMode)((settings.bloomMode+1)%3);
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD))settings.bloomIntensity=fminf(1.0f,settings.bloomIntensity+0.02f);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT))settings.bloomIntensity=fmaxf(0.0f,settings.bloomIntensity-0.02f);
        if(IsKeyPressed(KEY_RIGHT_BRACKET))settings.bloomThreshold=fminf(4.0f,settings.bloomThreshold+0.1f);
        if(IsKeyPressed(KEY_LEFT_BRACKET))settings.bloomThreshold=fmaxf(0.0f,settings.bloomThreshold-0.1f);
        if(IsKeyPressed(KEY_E))settings.bloomLevels=fminf(1.0f,settings.bloomLevels+0.05f);
        if(IsKeyPressed(KEY_Q))settings.bloomLevels=fmaxf(0.1f,settings.bloomLevels-0.05f);
        if(IsKeyPressed(KEY_A))automatic=!automatic;
        if(IsKeyPressed(KEY_R)) {
            settings=RenderSettingsDefaults(); settings.tonemap=RENDER_TONEMAP_ACES;
            settings.bloomMode=RENDER_BLOOM_MIX; settings.bloomThreshold=1.0f;
            settings.bloomSoftThreshold=0.5f; settings.bloomIntensity=0.20f;
            settings.bloomLevels=0.5f; settings.bloomFilterRadius=1.0f;
        }
        if(automatic) {
            settings.bloomIntensity=0.20f+0.16f*(0.5f+0.5f*sinf((float)GetTime()*0.65f));
            settings.bloomThreshold=0.65f+1.4f*(0.5f+0.5f*sinf((float)GetTime()*0.37f));
        }
        Apply(renderer,settings);

        BeginDrawing(); ClearBackground((Color){15,20,30,255});
        RenderBegin(renderer,camera); RenderWorld(renderer,world,camera); RenderEnd(renderer);
        DrawRectangle(16,14,765,150,(Color){8,12,20,220});
        DrawText("BLOOM TEST — SAME SCENE, LIVE SETTINGS",28,24,20,RAYWHITE);
        DrawText(TextFormat("Bloom: %s   mode: %s   strength: %.2f   threshold: %.2f   spread: %.2f",
            settings.bloom?"ON":"OFF",settings.bloomMode==RENDER_BLOOM_MIX?"MIX":settings.bloomMode==RENDER_BLOOM_ADDITIVE?"ADDITIVE":"SCREEN",
            settings.bloomIntensity,settings.bloomThreshold,settings.bloomLevels),28,54,17,(Color){170,220,255,255});
        DrawText("B toggle | T mode | +/- strength | [ ] threshold | Q/E spread | arrows orbit | A animate settings | R reset",28,84,14,LIGHTGRAY);
        DrawText("Start with bloom OFF. Turn it on to check for tile seams; disable it again to confirm.",28,109,14,(Color){155,235,175,255});
        if(IsKeyPressed(KEY_P))SEAgentCaptureScreenshot("bloom_test_capture.png");
        EndDrawing();
        if(smokeBloom && ++smokeFrames >= 3) {
            SEAgentCaptureScreenshot("bloom_test/bloom_smoke_capture.png");
            break;
        }
    }
    WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
}
