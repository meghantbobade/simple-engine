#include "se/render.h"
#include "se/asset.h"
#include <raymath.h>
#include <stdio.h>
#include <math.h>

enum { FX_TOON, FX_RIM, FX_DISSOLVE, FX_WIND, FX_PALETTE, FX_COUNT };
static const char *shaderPaths[FX_COUNT]={
    "assets/shaders/stylized/toon_bands.glsl",
    "assets/shaders/stylized/rim_fresnel.glsl",
    "assets/shaders/stylized/dissolve_dither.glsl",
    "assets/shaders/stylized/wind_wobble.glsl",
    "assets/shaders/stylized/palette_surface.glsl"
};
static const char *names[FX_COUNT]={"Toon bands","Rim / Fresnel","Dither dissolve","Vertex wind","Palette surface"};

int main(void) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(1280,800,"Simple Engine 5.20 - Stylized Shader Kit");SetTargetFPS(60);
    Renderer *renderer=RenderCreate(RenderDefaults());if(!renderer){CloseWindow();return 1;}
    World *world=WorldCreate();if(!world){RenderDestroy(renderer);CloseWindow();return 1;}
    RenderReport report;SESurfaceShader shaders[FX_COUNT]={0};SEMaterial materials[FX_COUNT]={0};Entity props[FX_COUNT]={0};
    SEScreenShader lutPass=0,outlinePass=0;SETexture lutTexture=0;GLBAssetID demoAsset=0;SEMaterial glbVariant=0;
    Color colors[FX_COUNT]={{220,135,90,255},{45,105,180,255},{235,190,90,255},{60,155,105,255},{170,80,135,255}};
    for(int i=0;i<FX_COUNT;i++) {
        shaders[i]=RenderLoadSurfaceShader(renderer,shaderPaths[i],&report);
        if(!shaders[i]){TraceLog(LOG_ERROR,"%s: %s",shaderPaths[i],report.message);goto cleanup;}
        MaterialSpec spec=MaterialDefault(colors[i]);spec.roughness=0.85f;
        materials[i]=RenderMaterialCreate(renderer,spec);
        if(!materials[i]||!RenderMaterialSetShader(renderer,materials[i],shaders[i]))goto cleanup;
        props[i]=create.sphere(world,(ObjectSpec){.name=names[i],.transform={{(float)(i-2)*3.0f,1.1f,0},{0,0,0},{1.8f,1.8f,1.8f}},.color=colors[i],.body={.type=BODY_NONE}});
        if(!props[i])goto cleanup;
        RenderBindMaterialInstance(renderer,world,props[i],materials[i]);
    }
    lutPass=RenderLoadScreenShader(renderer,"assets/shaders/stylized/lut_grade.glsl",RENDER_SCREEN_STAGE_OUTPUT,20,&report);
    if(!lutPass){TraceLog(LOG_ERROR,"LUT pass: %s",report.message);goto cleanup;}
    outlinePass=RenderLoadScreenShader(renderer,"assets/shaders/stylized/depth_normal_outline.glsl",RENDER_SCREEN_STAGE_OUTPUT,30,&report);
    if(!outlinePass){TraceLog(LOG_ERROR,"Outline pass: %s",report.message);goto cleanup;}
    lutTexture=RenderLoadTexture(renderer,"assets/shaders/stylized/teal_warm_lut.png");
    if(!lutTexture||!RenderScreenShaderSetTexture(renderer,lutPass,"u_lut",lutTexture))goto cleanup;
    RenderScreenShaderSetEnabled(renderer,lutPass,false);RenderScreenShaderSetEnabled(renderer,outlinePass,false);
    GLBReport glbReport;demoAsset=RenderLoadGLB(renderer,"assets/water_bottle.glb",&glbReport);
    BoundingBox demoBounds={0};bool demoBoundsValid=false;
    if(demoAsset){demoBoundsValid=GLBGetBounds("assets/water_bottle.glb",&demoBounds);MaterialSpec variant=MaterialMatte((Color){80,190,255,255});variant.emission=0.18f;glbVariant=RenderMaterialCreate(renderer,variant);}
    else TraceLog(LOG_WARNING,"GLB override demo unavailable: %s",glbReport.message);
    {
        ObjectSpec floor=ObjectDefaults();floor.name="floor";floor.transform.position=(Vector3){0,-0.1f,0};floor.transform.scale=(Vector3){20,0.2f,18};floor.color=(Color){50,57,75,255};
        Entity e=create.cube(world,floor);if(!e)goto cleanup;
        MaterialSpec fm=MaterialMatte(floor.color);SEMaterial fmat=RenderMaterialCreate(renderer,fm);if(!fmat)goto cleanup;
        RenderBindMaterialInstance(renderer,world,e,fmat);
    }
    Camera3D camera={.position={0,4,12},.target={0,1,0},.up={0,1,0},.fovy=52,.projection=CAMERA_PERSPECTIVE};
    int selected=0;float values[FX_COUNT]={4,1.25f,0,0.12f,1.15f};bool lutEnabled=false,outlineEnabled=false;
    RenderSun(renderer,(SunSpec){{-0.4f,-1,-0.25f},{255,244,223,255},1.9f});
    RenderAmbient(renderer,(Color){158,174,210,255},0.42f);
    RenderSettings renderSettings=RenderSettingsDefaults();renderSettings.shadows=true;renderSettings.shadowCascadeCount=2;renderSettings.shadowCascadeSplit=0.25f;
    if(!RenderSetSettings(renderer,renderSettings))TraceLog(LOG_WARNING,"Could not enable two-cascade sun shadows");
    while(!WindowShouldClose()) {
        float dt=GetFrameTime();
        if(IsKeyPressed(KEY_LEFT))selected=(selected+FX_COUNT-1)%FX_COUNT;
        if(IsKeyPressed(KEY_RIGHT))selected=(selected+1)%FX_COUNT;
        float step=IsKeyDown(KEY_LEFT_SHIFT)?0.25f:0.05f;
        if(IsKeyDown(KEY_UP))values[selected]+=step*dt*5.0f;
        if(IsKeyDown(KEY_DOWN))values[selected]-=step*dt*5.0f;
        if(IsKeyPressed(KEY_R)&&!RenderReloadSurfaceShader(renderer,shaders[selected],&report))TraceLog(LOG_WARNING,"Reload: %s",report.message);
        if(IsKeyPressed(KEY_G)){lutEnabled=!lutEnabled;RenderScreenShaderSetEnabled(renderer,lutPass,lutEnabled);}
        if(IsKeyPressed(KEY_O)){outlineEnabled=!outlineEnabled;RenderScreenShaderSetEnabled(renderer,outlinePass,outlineEnabled);}
        if(IsKeyPressed(KEY_P)){outlineEnabled=false;RenderScreenShaderSetEnabled(renderer,outlinePass,false);}
        if(IsKeyPressed(KEY_B)){RenderSettings settings=RenderGetSettings(renderer);settings.ssr=!settings.ssr;if(!RenderSetSettings(renderer,settings))TraceLog(LOG_WARNING,"SSR setting is unsupported by this renderer");}
        if(IsKeyPressed(KEY_T)){RenderSettings settings=RenderGetSettings(renderer);settings.shadows=!settings.shadows;if(!RenderSetSettings(renderer,settings))TraceLog(LOG_WARNING,"Shadow setting failed");}
        if(selected==FX_TOON)RenderMaterialSetFloat(renderer,materials[selected],"u_steps",fmaxf(2,fminf(8,values[selected])));
        if(selected==FX_RIM)RenderMaterialSetFloat(renderer,materials[selected],"u_rim_strength",fmaxf(0,fminf(5,values[selected])));
        if(selected==FX_DISSOLVE)RenderMaterialSetFloat(renderer,materials[selected],"u_cutoff",fmaxf(0,fminf(0.98f,values[selected])));
        if(selected==FX_WIND)RenderMaterialSetFloat(renderer,materials[selected],"u_amplitude",fmaxf(0,fminf(0.5f,values[selected])));
        if(selected==FX_PALETTE)RenderMaterialSetFloat(renderer,materials[selected],"u_saturation",fmaxf(0,fminf(2,values[selected])));
        RenderMaterialSetVector3(renderer,materials[FX_RIM],"u_view_position",camera.position);
        UpdateCamera(&camera,CAMERA_FIRST_PERSON);
        RenderBackground(renderer,(Color){30,35,49,255});BeginDrawing();ClearBackground((Color){30,35,49,255});
        RenderBegin(renderer,camera);RenderWorld(renderer,world,camera);
        if(demoAsset&&demoBoundsValid){
            Vector3 size=Vector3Subtract(demoBounds.max,demoBounds.min);float maxAxis=fmaxf(size.x,fmaxf(size.y,size.z));float scale=maxAxis>0?2.0f/maxAxis:1.0f;
            float centerX=(demoBounds.min.x+demoBounds.max.x)*0.5f,centerZ=(demoBounds.min.z+demoBounds.max.z)*0.5f;
            SETransform normal=TransformIdentity();normal.scale=(Vector3){scale,scale,scale};normal.position=(Vector3){-1.2f-centerX*scale,-demoBounds.min.y*scale,-4.0f-centerZ*scale};
            SETransform override=normal;override.position.x=1.2f-centerX*scale;
            RenderDrawGLB(renderer,demoAsset,normal);
            if(glbVariant)RenderDrawGLBWithMaterialSlotOverride(renderer,demoAsset,0,override,glbVariant);else RenderDrawGLB(renderer,demoAsset,override);
        }
        RenderEnd(renderer);
        DrawRectangle(14,14,500,124,(Color){16,20,30,230});DrawText("STYLIZED SHADER KIT",28,24,24,RAYWHITE);
        DrawText("Left/Right select | Up/Down tune | R reload | G LUT | O/P outlines | B SSR | T shadows",28,57,17,(Color){175,205,230,255});
        DrawText(TextFormat("Selected: %s   Value: %.2f",names[selected],values[selected]),28,88,20,(Color){255,207,126,255});
        DrawText("Shaders + .seprops are in assets/shaders/stylized | GLB pair: original / material slot override",28,112,15,GRAY);EndDrawing();
    }
cleanup:
    if(lutPass)RenderScreenShaderRelease(renderer,lutPass);
    if(outlinePass)RenderScreenShaderRelease(renderer,outlinePass);
    if(glbVariant)RenderMaterialRelease(renderer,glbVariant);
    if(demoAsset)RenderReleaseGLB(renderer,demoAsset);
    for(int i=0;i<FX_COUNT;i++){if(materials[i])RenderMaterialRelease(renderer,materials[i]);if(shaders[i])RenderReleaseSurfaceShader(renderer,shaders[i]);}
    WorldDestroy(world);RenderDestroy(renderer);CloseWindow();return 0;
}
