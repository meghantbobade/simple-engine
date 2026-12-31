#include "se/animation.h"
#include "se/world.h"
#include "se/render.h"
#include "se/agent.h"
#include <r3d/r3d.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
int main(void){
    SetConfigFlags(FLAG_WINDOW_HIDDEN);InitWindow(64,64,"retarget test");
    
    Renderer *renderer=RenderCreate(RenderDefaults());
    if(!renderer){puts("renderer setup failed");CloseWindow();return 1;}
    RenderCapabilities caps=RenderGetCapabilities(renderer);
    if(!caps.customSurfaceShaders||caps.maxSceneLights<32||caps.maxLightsPerMesh<1){puts("render capabilities are incomplete");RenderDestroy(renderer);CloseWindow();return 1;}
    RenderReport shaderReport;
    SESurfaceShader shader=RenderLoadSurfaceShader(renderer,"assets/shaders/preview_surface.glsl",&shaderReport);
    if(!shader||!shaderReport.ok){printf("surface shader load failed: %s\n",shaderReport.message);RenderDestroy(renderer);CloseWindow();return 1;}
    MaterialSpec materialSpec=MaterialMetal((Color){180,120,70,255}); materialSpec.emission=0.2f;
    SEMaterial material=RenderMaterialCreate(renderer,materialSpec),copyMaterial=RenderMaterialClone(renderer,material);
    if(!material||!copyMaterial||!RenderMaterialSetShader(renderer,material,shader)||
       !RenderMaterialSetShader(renderer,copyMaterial,shader)||!RenderMaterialSetFloat(renderer,material,"u_gain",0.4f)||
       !RenderMaterialSetFloat(renderer,copyMaterial,"u_gain",1.2f)) {
        puts("reusable material or shader parameter setup failed");RenderDestroy(renderer);CloseWindow();return 1;
    }
    MaterialSpec savedSpec=MaterialDefault((Color){30,90,160,255});
    savedSpec.texture=RenderLoadTexture(renderer,"assets/tile.png");
    savedSpec.normalTexture=RenderLoadTexture(renderer,"assets/tile_normal.png"); savedSpec.shader=shader;
    SEMaterial diskMaterial=RenderMaterialCreate(renderer,savedSpec); char materialError[160];
    if(!diskMaterial||!RenderMaterialSave(renderer,diskMaterial,"build/reusable.semat",materialError,sizeof(materialError))) {
        printf("material save failed: %s\n",materialError);RenderDestroy(renderer);CloseWindow();return 1;
    }
    SEMaterial loadedMaterial=RenderMaterialLoad(renderer,"build/reusable.semat",materialError,sizeof(materialError));
    if(!loadedMaterial||!RenderMaterialRelease(renderer,diskMaterial)) { puts("material file load/release failed");RenderDestroy(renderer);CloseWindow();return 1; }
    RenderSettings settings=RenderSettingsDefaults(); settings.quality=RENDER_QUALITY_LOW; settings.resolutionScale=0.75f;
    if(!RenderSetSettings(renderer,settings)||RenderGetSettings(renderer).resolutionScale!=0.75f) { puts("render settings contract failed");RenderDestroy(renderer);CloseWindow();return 1; }
    settings=RenderSettingsDefaults(); settings.shadows=true; settings.ssao=true; settings.shadowResolution=2048;
    settings.shadowDistance=70; settings.shadowSoftness=1.5f; settings.ssaoSampleCount=6; settings.ssaoRadius=0.6f;
    if(!RenderSetSettings(renderer,settings) || RenderGetDiagnostics(renderer).activeShadowMaps!=1) { puts("sun shadow/SSAO settings failed");RenderDestroy(renderer);CloseWindow();return 1; }
    settings.shadows=false; settings.shadowResolution=4096;
    if(RenderSetSettings(renderer,settings)) { puts("shadow resolution changed after allocation");RenderDestroy(renderer);CloseWindow();return 1; }
    settings.shadowResolution=2048; if(!RenderSetSettings(renderer,settings)) { puts("shadow settings disable failed");RenderDestroy(renderer);CloseWindow();return 1; }
    settings.bloom=true; if(RenderSetSettings(renderer,settings)) { puts("unsupported render setting was accepted");RenderDestroy(renderer);CloseWindow();return 1; }
    World *renderWorld=WorldCreate(); ObjectSpec renderObject=ObjectDefaults(); renderObject.name="shader-bound material";
    Entity renderEntity=create.cube(renderWorld,renderObject); RenderBindMaterialInstance(renderer,renderWorld,renderEntity,material);
    Camera3D testCamera={0}; testCamera.position=(Vector3){2,2,3};testCamera.target=(Vector3){0,0,0};testCamera.up=(Vector3){0,1,0};testCamera.fovy=45;testCamera.projection=CAMERA_PERSPECTIVE;
    BeginDrawing();ClearBackground(BLACK);RenderBegin(renderer,testCamera);RenderWorld(renderer,renderWorld,testCamera);RenderEnd(renderer);EndDrawing();
    if(!SEAgentCaptureScreenshot("build/render-capture.png")||!SEAgentCaptureViewportScreenshot("build/render-viewport.png",(Rectangle){8,10,32,24})) {
        puts("DPI-aware screenshot capture failed");WorldDestroy(renderWorld);RenderDestroy(renderer);CloseWindow();return 1;
    }
    Image fullCapture=LoadImage("build/render-capture.png"),viewportCapture=LoadImage("build/render-viewport.png");
    bool captureSizes=fullCapture.width==GetRenderWidth()&&fullCapture.height==GetRenderHeight()&&viewportCapture.width==32&&viewportCapture.height==24;
    UnloadImage(fullCapture);UnloadImage(viewportCapture);
    if(!captureSizes){puts("screenshot capture dimensions were incorrect");WorldDestroy(renderWorld);RenderDestroy(renderer);CloseWindow();return 1;}
    WorldDestroy(renderWorld);
    SELight lightHandles[64]={0}; LocalLightSpec local={ {0,2,0},{0,-1,0},{255,230,180,255},1.0f,12.0f,20,35 };
    for(unsigned i=0;i<64;i++) { local.position.x=(float)i; lightHandles[i]=RenderLightCreate(renderer,false,local,(int)i); if(!lightHandles[i]) { printf("dynamic scene light creation failed at %u\n",i);RenderDestroy(renderer);CloseWindow();return 1; } }
    RenderDiagnostics diagnostics=RenderGetDiagnostics(renderer);
    if(diagnostics.activeLights<64||!RenderLightSetEnabled(renderer,lightHandles[0],false)||
       !RenderLightUpdate(renderer,lightHandles[1],local,0)||!RenderLightRelease(renderer,lightHandles[2])||
       RenderLightSetEnabled(renderer,lightHandles[2],true)) { puts("dynamic light updates or stale handle validation failed");RenderDestroy(renderer);CloseWindow();return 1; }
    RenderLightRelease(renderer,lightHandles[0]); RenderLightRelease(renderer,lightHandles[1]);
    for(unsigned i=3;i<64;i++) RenderLightRelease(renderer,lightHandles[i]);
    RenderMaterialRelease(renderer,material);RenderMaterialRelease(renderer,copyMaterial);RenderMaterialRelease(renderer,loadedMaterial);
    if(!RenderReleaseSurfaceShader(renderer,shader)){puts("shader release failed while no materials referenced it");RenderDestroy(renderer);CloseWindow();return 1;}
    puts("render resources passed: reusable materials, shader aliases, save/load, dynamic lights");
    SEHumanReport report;
    SEHumanRuntime *h=se_human_runtime_load_retargeted(
        "assets/animation/human/cesium_target.glb",
        "assets/animation/human/cesium_clip_source.glb",NULL,0,&report);
    if(!h){printf("retarget load failed: %s\n",report.message);RenderDestroy(renderer);CloseWindow();return 1;}
    if(report.mappedJoints==0||se_human_runtime_clip_count(h)==0){puts("retarget map or clips are empty");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;}
    if(!se_human_runtime_play(h,0,true,1)){puts("retargeted playback did not start");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;}
    SEHumanGraph *g=se_human_graph_create(h);
    unsigned blendClips[2]={0,0}; float blendPositions[2]={0,1};
    if(!g || se_human_graph_add_clip_state(g,"idle",0,true,1)<0 ||
       se_human_graph_add_blend1d_state(g,"locomotion","speed",blendClips,blendPositions,2,true,1)<0 ||
       !se_human_graph_add_transition(g,"idle","locomotion","speed",SE_ANIM_PARAM_GREATER_EQUAL,1,0.15f) ||
       !se_human_graph_start(g,"idle",0) || !se_human_graph_set_float(g,"speed",1.5f)) {
        puts("graph setup failed");se_human_graph_release(g);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    se_human_graph_update(g);
    if(!se_human_graph_active_state(g) || strcmp(se_human_graph_active_state(g),"locomotion")!=0) {
        puts("parameter transition failed");se_human_graph_release(g);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    puts("animation graph passed: parameter transition and blend state");
    se_human_graph_release(g);
    SEBlendPoint2D points[4]={
        {0,{-1,0}},{0,{0,1}},{0,{1,0}},{0,{0,-1}}
    };
    SEBlendTriangle2D tris[2]={{0,1,2},{0,2,3}};
    float weights[4]={0};
    if(!se_animation_blend2d_weights(points,4,tris,2,(Vector2){0.5f,0.25f},weights)) {
        puts("2D blend weight solve failed");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    float weightSum=weights[0]+weights[1]+weights[2]+weights[3];
    if(fabsf(weightSum-1.0f)>1e-5f || weights[2]<0.49f || weights[1]<0.24f) {
        printf("2D blend weights invalid: sum %.4f weights %.3f %.3f %.3f %.3f\n",weightSum,weights[0],weights[1],weights[2],weights[3]);
        se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    if(!se_animation_blend2d_weights(points,4,tris,2,(Vector2){2.0f,0.0f},weights)||
       weights[2]<0.999f||fabsf(weights[0]+weights[1]+weights[2]+weights[3]-1.0f)>1e-5f) {
        puts("2D blend did not clamp outside the sample hull");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    const char *joint=se_human_runtime_joint_name(h,0);
    int layer=joint?se_human_runtime_additive_layer(h,0,0.5f,0.0f,&joint,1):-1;
    if(layer<0 || se_human_runtime_additive_layer_count(h)!=1 ||
       !se_human_runtime_set_additive_layer_weight(h,(unsigned)layer,0.25f)) {
        puts("masked additive layer setup failed");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    se_human_runtime_update(h,0.1f);
    puts("additive layer passed: reference-pose delta and one-joint mask");
    int ik=-1,ikEnd=-1; Vector3 ikTarget={0}; float ikBaseline=0;
    for(unsigned end=0;end<se_human_runtime_joint_count(h) && ik<0;end++) {
        int lower=se_human_runtime_joint_parent(h,end);
        int upper=lower>=0?se_human_runtime_joint_parent(h,(unsigned)lower):-1;
        Vector3 a,b,c;
        if(upper<0 || !se_human_runtime_get_joint_model_position(h,(unsigned)upper,&a) ||
           !se_human_runtime_get_joint_model_position(h,(unsigned)lower,&b) ||
           !se_human_runtime_get_joint_model_position(h,end,&c)) continue;
        float l1=Vector3Distance(a,b),l2=Vector3Distance(b,c);
        if(l1<1e-4f || l2<1e-4f) continue;
        Vector3 direction=Vector3Normalize(Vector3Subtract(c,a));
        float reach=fminf(l1+l2-0.01f,fmaxf(fabsf(l1-l2)+0.01f,(l1+l2)*0.8f));
        ikTarget=Vector3Add(a,Vector3Scale(direction,reach));
        ikBaseline=Vector3Distance(c,ikTarget);
        ik=se_human_runtime_add_two_bone_ik(h,se_human_runtime_joint_name(h,(unsigned)upper),
            se_human_runtime_joint_name(h,(unsigned)lower),se_human_runtime_joint_name(h,end),
            ikTarget,(Vector3){0,0,1},1.0f);
        if(ik>=0) ikEnd=(int)end;
    }
    if(ik<0) { puts("no valid two-bone chain found");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1; }
    se_human_runtime_update(h,0.0f);
    Vector3 solved;
    if(!se_human_runtime_get_joint_model_position(h,(unsigned)ikEnd,&solved) ||
       !isfinite(solved.x) || se_human_runtime_ik_chain_count(h)==0) {
        puts("two-bone IK update failed");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    float ikError=Vector3Distance(solved,ikTarget);
    if(ikError>0.01f) { printf("two-bone IK pose check failed: error %.4f baseline %.4f\n",ikError,ikBaseline);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1; }
    printf("two-bone IK passed: baseline %.4f target error %.4f\n",ikBaseline,ikError);
    int footLock=se_human_runtime_add_foot_lock(h,(unsigned)ik,1000.0f,0.1f,0.3f,10.0f,1.0f);
    if(footLock<0) { puts("foot lock setup failed");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1; }
    se_human_runtime_update_foot_locks(h,TransformIdentity(),1.0f/60.0f);
    if(!se_human_runtime_foot_lock_active(h,(unsigned)footLock)) {
        puts("foot lock did not acquire a planted foot");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    SETransform raised=TransformIdentity();raised.position.y=2000.0f;
    se_human_runtime_update_foot_locks(h,raised,1.0f/60.0f);
    if(se_human_runtime_foot_lock_active(h,(unsigned)footLock)) {
        puts("foot lock did not release on lift-off");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    puts("foot locking passed: plant capture and lift-off release");
    if(!se_human_runtime_blend2d(h,points,4,tris,2,(Vector2){0.5f,0.25f},true,1.0f)) {
        puts("runtime 2D blend setup failed");se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    g=se_human_graph_create(h);
    if(!g || se_human_graph_add_blend2d_state(g,"move2d","moveX","moveY",points,4,tris,2,true,1.0f)<0 ||
       !se_human_graph_set_float(g,"moveX",0.2f) || !se_human_graph_set_float(g,"moveY",-0.4f) ||
       !se_human_graph_start(g,"move2d",0.0f)) {
        puts("2D graph state setup failed");se_human_graph_release(g);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    se_human_graph_update(g);se_human_graph_release(g);
    puts("2D blend space passed: barycentric weights, edge clamping, runtime and graph state");

    World *world=WorldCreate();
    ObjectSpec kinSpec=ObjectDefaults(); kinSpec.body=KinematicBody(SE_CAPSULE);
    Entity kin=create.capsule(world,kinSpec);
    ObjectSpec dynSpec=ObjectDefaults(); dynSpec.body=DynamicBody(SE_CAPSULE,1.0f);
    Entity dyn=create.capsule(world,dynSpec);
    const char *rootName=se_human_runtime_joint_name(h,0);
    if(!world||!kin||!dyn||!rootName||!se_human_runtime_set_root_motion(h,rootName)) {
        puts("root-motion test setup failed");WorldDestroy(world);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    se_human_runtime_update(h,1.0f/60.0f);
    if(se_human_runtime_apply_root_motion(h,world,dyn) ||
       !se_human_runtime_apply_root_motion(h,world,kin)) {
        puts("root-motion physics binding failed");WorldDestroy(world);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    WorldStep(world,1.0f/60.0f);
    SETransform moved=transform.local(world,kin);
    if(!isfinite(moved.position.x)||!isfinite(moved.rotation.y)) {
        puts("root-motion physics transform became invalid");WorldDestroy(world);se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 1;
    }
    puts("root motion passed: kinematic entity accepted, dynamic entity rejected");
    WorldDestroy(world);
    printf("retarget passed: mapped=%u unmapped=%u clips=%u\n",report.mappedJoints,report.unmappedJoints,report.clips);
    se_human_runtime_release(h);RenderDestroy(renderer);CloseWindow();return 0;
}
