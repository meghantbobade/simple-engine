#include "se/engine.h"
#include <r3d/r3d.h>
#include <stdio.h>
#include <string.h>

static const char *target="assets/animation/external_cc0/KinemIQ_Mannequin.glb";
static const char *animationSource="assets/animation/external_cc0/Retarget_Validation.glb";
static const char *labels[]={"Walk forwards","Jog / run","Jump take-off"};
static SEHumanRuntime *human;
static SEHumanReport report;
static int selected=1;

static bool LoadSelected(void) {
    se_human_runtime_release(human); human=NULL;
    SERetargetProfile profile={0};
    /* Keep the profile explicit so projects can add joint maps and corrections here. */
    profile.rootTranslationScale=1.0f; profile.pelvisTranslationScale=1.0f;
    profile.rootOrientation=(Quaternion){0,0,0,1};
    human=se_human_runtime_load_with_profile(target,animationSource,&profile,&report);
    if(!human) { fprintf(stderr,"retarget preview load failed: %s\n",report.message); return false; }
    se_human_runtime_play(human,(unsigned)selected,true,1.0f);
    printf("%s: mapped=%u unmapped=%u duplicate=%u suspicious=%u\n",labels[selected-1],
        report.mappedJoints,report.unmappedJoints,report.duplicateTargetMappings,report.suspiciousMappings);
    return true;
}

int main(int argc,char **argv) {
    bool smoke=argc>1&&strcmp(argv[1],"--smoke")==0;
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(1280,720,"Simple Engine — retarget validation (CC0 animations)"); SetTargetFPS(60);
    if(!R3D_Init(GetScreenWidth(),GetScreenHeight())) { CloseWindow(); return 1; }
    R3D_GetEnvironment()->ambient.color=(Color){205,218,235,255}; R3D_GetEnvironment()->ambient.energy=0.7f;
    R3D_Light sun=R3D_CreateLight(R3D_LIGHT_DIR); R3D_SetLightDirection(sun,(Vector3){-0.4f,-1,-0.35f});
    R3D_SetLightColor(sun,(Color){255,239,218,255}); R3D_SetLightEnergy(sun,2.0f); R3D_SetLightActive(sun,true);
    R3D_DisableShadow(sun);
    Camera3D camera={0}; camera.position=(Vector3){0,1.35f,4.0f}; camera.target=(Vector3){0,0.9f,0};
    camera.up=(Vector3){0,1,0}; camera.fovy=42; camera.projection=CAMERA_PERSPECTIVE;
    if(!LoadSelected()) { R3D_Close(); CloseWindow(); return 1; }
    if(smoke) {
        bool ok=report.mappedJoints>0;
        SEHumanGraph *g=se_human_graph_create(human);
        unsigned clips2[2]={(unsigned)selected,(unsigned)selected}; float speeds[2]={0,1};
        ok=ok&&g&&se_human_graph_add_clip_state(g,"idle",(unsigned)selected,true,1.0f)>=0;
        ok=ok&&se_human_graph_add_blend1d_state(g,"move","speed",clips2,speeds,2,true,1.0f)>=0;
        ok=ok&&se_human_graph_set_state_phase_sync(g,"move",true,1.0f);
        ok=ok&&se_human_graph_add_transition(g,"idle","move","speed",SE_ANIM_PARAM_GREATER,0.1f,0.12f);
        ok=ok&&se_human_graph_add_transition(g,"move","idle","speed",SE_ANIM_PARAM_LESS,0.05f,0.12f);
        ok=ok&&se_human_graph_set_float(g,"speed",0.5f)&&se_human_graph_start(g,"idle",0.0f);
        ok=ok&&se_human_graph_save(g,"build/retarget_validation.graph");
        SEHumanGraph *loaded=se_human_graph_load(human,"build/retarget_validation.graph");
        ok=ok&&loaded&&se_human_graph_set_float(loaded,"speed",0.5f);
        if(loaded) { se_human_graph_update(loaded); se_human_runtime_update(human,1.0f/60.0f); }
        int upper=-1,lower=-1,end=-1;
        for(unsigned j=0;j<se_human_runtime_joint_count(human);j++) {
            int p=se_human_runtime_joint_parent(human,j); if(p<0) continue;
            int gp=se_human_runtime_joint_parent(human,(unsigned)p);
            if(gp>=0) { upper=gp; lower=p; end=(int)j; break; }
        }
        Vector3 endPos={0},upperPos={0}; int chain=-1;
        if(end>=0&&se_human_runtime_get_joint_model_position(human,(unsigned)end,&endPos)&&
           se_human_runtime_get_joint_model_position(human,(unsigned)upper,&upperPos)) {
            chain=se_human_runtime_add_two_bone_ik(human,se_human_runtime_joint_name(human,(unsigned)upper),
                se_human_runtime_joint_name(human,(unsigned)lower),se_human_runtime_joint_name(human,(unsigned)end),
                endPos,Vector3Add(upperPos,(Vector3){0,0,1}),1.0f);
        }
        ok=ok&&chain>=0&&se_human_runtime_set_two_bone_ik_end_orientation(human,(unsigned)chain,
            (Vector3){0,1,0},Vector3Normalize((Vector3){0.15f,0.98f,0.05f}),1.0f);
        World *world=WorldCreate();
        ObjectSpec floor=ObjectDefaults(); floor.name="test-floor"; floor.transform.position=(Vector3){0,-1,0};
        floor.transform.scale=(Vector3){20,0.2f,20}; floor.body=StaticBody(SE_CUBE);
        if(world) create.cube(world,floor);
        int lock=chain>=0?se_human_runtime_add_foot_lock(human,(unsigned)chain,0,10,11,100,1):-1;
        if(world&&lock>=0) se_human_runtime_update_foot_locks_world(human,world,0,
            (SETransform){{0,0,0},{0,0,0},{1,1,1}},1.0f/60.0f,0.5f,10.0f,~0u);
        Vector3 normal={0};
        ok=ok&&world&&lock>=0&&se_human_runtime_foot_lock_active(human,(unsigned)lock)&&
            se_human_runtime_foot_lock_surface_normal(human,(unsigned)lock,&normal);
        if(world) {
            ObjectSpec mover=ObjectDefaults(); mover.name="root-motion-body"; mover.transform.position=(Vector3){10,1,0};
            mover.transform.scale=(Vector3){0.6f,1.6f,0.6f}; mover.body=KinematicBody(SE_CAPSULE);
            Entity body=create.capsule(world,mover);
            bool rootSet=body&&se_human_runtime_set_root_motion(human,se_human_runtime_joint_name(human,0));
            se_human_runtime_update(human,1.0f/60.0f);
            ok=ok&&rootSet&&se_human_runtime_apply_root_motion_capsule(human,world,body,0.3f,0.5f,
                (Vector3){0,0.8f,0},(Vector3){0,1,0},~0u);
            WorldDestroy(world);
        } else ok=false;
        printf("retarget/profile/graph round-trip: %s (%u mapped, %u unmapped)\n",ok?"PASS":"FAIL",report.mappedJoints,report.unmappedJoints);
        se_human_graph_release(loaded); se_human_graph_release(g); se_human_runtime_release(human);
        R3D_Close(); CloseWindow(); return ok?0:2;
    }
    while(!WindowShouldClose()) {
        if(IsKeyPressed(KEY_ONE)) selected=1;
        if(IsKeyPressed(KEY_TWO)) selected=2;
        if(IsKeyPressed(KEY_THREE)) selected=3;
        static int previous=-1; if(previous!=selected) { if(!LoadSelected()) break; previous=selected; }
        float dt=GetFrameTime(); se_human_runtime_update(human,dt);
        BeginDrawing(); ClearBackground((Color){24,31,42,255});
        R3D_Begin(camera);
        se_human_runtime_draw(human,(SETransform){{0,0,0},{0,0,0},{1,1,1}}); R3D_End();
        DrawText("RETARGET PROFILE VALIDATION",22,20,22,RAYWHITE);
        DrawText(TextFormat("1 Walk   2 Jog/Run   3 Jump  |  Current: %s",labels[selected-1]),22,54,18,(Color){120,220,255,255});
        DrawText(TextFormat("mapped %u   unmapped %u   duplicate targets %u   suspicious %u",
            report.mappedJoints,report.unmappedJoints,report.duplicateTargetMappings,report.suspiciousMappings),22,82,16,RAYWHITE);
        DrawText("CC0 animation clips retargeted onto the mannequin. Inspect pose and axis differences.",22,108,15,(Color){190,195,205,255});
        EndDrawing();
    }
    se_human_runtime_release(human); R3D_Close(); CloseWindow(); return 0;
}
