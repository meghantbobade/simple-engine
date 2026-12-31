#include "se/engine.h"
#include <r3d/r3d.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { A_PLAYBACK, A_RETARGET, A_GRAPH, A_ADDITIVE, A_IK, A_ROOT, A_COUNT };
typedef struct {
    SEHumanRuntime *human;
    SEHumanGraph *graph;
    int additiveLayer, ikChain;
    unsigned idle, walk, run, punch;
    Vector3 ikBase, ikPole;
    const char *label;
} DemoActor;

static const char *casual="assets/animation/showcase/quaternius_casual.glb";
static const char *suit="assets/animation/showcase/quaternius_suit.glb";
static const char *sleeves="assets/animation/showcase/quaternius_longsleeve.glb";
static const char *fileFor(int actor) {
    return actor==A_RETARGET || actor==A_IK ? suit :
           actor==A_GRAPH || actor==A_ROOT ? sleeves : casual;
}
static const char *clipFor(int actor) {
    return actor==A_RETARGET ? casual : fileFor(actor);
}
static unsigned FindClip(SEHumanRuntime *human,const char *wanted) {
    for(unsigned i=0;i<se_human_runtime_clip_count(human);i++)
        if(strcmp(se_human_runtime_clip_name(human,i),wanted)==0) return i;
    return UINT32_MAX;
}
static int FindJoint(SEHumanRuntime *human,const char *wanted) {
    for(unsigned i=0;i<se_human_runtime_joint_count(human);i++)
        if(strcmp(se_human_runtime_joint_name(human,i),wanted)==0) return (int)i;
    return -1;
}
static bool LoadActor(DemoActor *actor,int id,const char *label) {
    SEHumanReport report={0};
    actor->human=se_human_runtime_load_retargeted(fileFor(id),clipFor(id),NULL,0,&report);
    if(!actor->human) {
        fprintf(stderr,"%s load failed: %s\n",label,report.message);
        return false;
    }
    actor->label=label;
    actor->idle=FindClip(actor->human,"Man_Idle");
    actor->walk=FindClip(actor->human,"Man_Walk");
    actor->run=FindClip(actor->human,"Man_Run");
    actor->punch=FindClip(actor->human,"Man_Punch");
    if(actor->idle==UINT32_MAX || actor->walk==UINT32_MAX ||
       actor->run==UINT32_MAX || actor->punch==UINT32_MAX) {
        fprintf(stderr,"%s is missing a showcase clip\n",label);
        return false;
    }
    printf("%s: joints=%u mapped=%u unmapped=%u clips=%u\n",label,
        se_human_runtime_joint_count(actor->human),report.mappedJoints,
        report.unmappedJoints,report.clips);
    return true;
}
static void ReleaseActors(DemoActor *actors) {
    for(int i=0;i<A_COUNT;i++) {
        se_human_graph_release(actors[i].graph);
        se_human_runtime_release(actors[i].human);
    }
}
static bool SetupActors(DemoActor *a) {
    static const char *labels[A_COUNT]={"Clip playback","Separate-file retarget",
        "State graph + blend","Additive layer","Two-bone IK","Root motion"};
    for(int i=0;i<A_COUNT;i++) if(!LoadActor(&a[i],i,labels[i])) return false;

    if(!se_human_runtime_play(a[A_PLAYBACK].human,a[A_PLAYBACK].walk,true,1.0f)) { fprintf(stderr,"Showcase: clip playback setup failed\n"); return false; }
    if(!se_human_runtime_play(a[A_RETARGET].human,a[A_RETARGET].run,true,1.0f)) { fprintf(stderr,"Showcase: retarget playback setup failed\n"); return false; }

    DemoActor *g=&a[A_GRAPH];
    g->graph=se_human_graph_create(g->human);
    SEBlendPoint2D moves[3]={{g->idle,{0.0f,0.0f}},{g->walk,{0.0f,1.0f}},{g->run,{1.0f,1.0f}}};
    SEBlendTriangle2D moveTri={0,1,2};
    if(!g->graph || se_human_graph_add_clip_state(g->graph,"idle",g->idle,true,1.0f)<0 ||
       se_human_graph_add_blend2d_state(g->graph,"locomotion","strafe","forward",moves,3,&moveTri,1,true,1.0f)<0 ||
       !se_human_graph_add_transition(g->graph,"idle","locomotion","forward",SE_ANIM_PARAM_GREATER_EQUAL,0.05f,0.2f) ||
       !se_human_graph_add_transition(g->graph,"locomotion","idle","forward",SE_ANIM_PARAM_LESS,0.05f,0.2f) ||
       !se_human_graph_start(g->graph,"idle",0.0f)) { fprintf(stderr,"Showcase: 2D graph setup failed\n"); return false; }

    DemoActor *add=&a[A_ADDITIVE];
    if(!se_human_runtime_play(add->human,add->idle,true,1.0f)) return false;
    const char *upperBody[]={"Torso","Neck","Head","Shoulder.L","UpperArm.L","LowerArm.L","Palm.L",
        "Shoulder.R","UpperArm.R","LowerArm.R","Palm.R"};
    add->additiveLayer=se_human_runtime_additive_layer(add->human,add->punch,0.55f,0.0f,upperBody,
        (unsigned)(sizeof(upperBody)/sizeof(upperBody[0])));
    if(add->additiveLayer<0) { fprintf(stderr,"Showcase: additive layer setup failed\n"); return false; }

    DemoActor *ik=&a[A_IK];
    if(!se_human_runtime_play(ik->human,ik->idle,true,1.0f)) return false;
    int upper=FindJoint(ik->human,"UpperArm.L"),lower=FindJoint(ik->human,"LowerArm.L"),hand=FindJoint(ik->human,"Palm.L");
    if(upper<0||lower<0||hand<0 || se_human_runtime_joint_parent(ik->human,(unsigned)lower)!=upper ||
       se_human_runtime_joint_parent(ik->human,(unsigned)hand)!=lower) { fprintf(stderr,"Showcase: arm chain lookup failed\n"); return false; }
    se_human_runtime_update(ik->human,0.0f);
    if(!se_human_runtime_get_joint_model_position(ik->human,(unsigned)hand,&ik->ikBase) ||
       !se_human_runtime_get_joint_model_position(ik->human,(unsigned)upper,&ik->ikPole)) return false;
    ik->ikPole=Vector3Add(ik->ikPole,(Vector3){0.0f,0.0f,1.0f});
    ik->ikChain=se_human_runtime_add_two_bone_ik(ik->human,"UpperArm.L","LowerArm.L","Palm.L",
        Vector3Add(ik->ikBase,(Vector3){0.12f,0.04f,0.0f}),ik->ikPole,0.75f);
    if(ik->ikChain<0) { fprintf(stderr,"Showcase: arm IK chain creation failed\n"); return false; }
    DemoActor *root=&a[A_ROOT];
    if(!se_human_runtime_play(root->human,root->run,true,0.45f)) { fprintf(stderr,"Showcase: root motion clip setup failed\n"); return false; }
    if(!se_human_runtime_set_root_motion(root->human,"Bone")) { fprintf(stderr,"Showcase: root motion joint setup failed\n"); return false; }
    return true;
}

int main(int argc,char **argv) {
    bool testMode=argc>1 && strcmp(argv[1],"--test")==0;
    SetConfigFlags(testMode?FLAG_WINDOW_HIDDEN:(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT));
    InitWindow(testMode?64:1440,testMode?64:850,"Simple Engine animation feature showcase");
    SetTargetFPS(60);
    Renderer *renderer=RenderCreate(RenderDefaults());
    if(!renderer) { CloseWindow(); return 1; }
    RenderAmbient(renderer,(Color){210,220,235,255},0.85f);
    RenderSun(renderer,(SunSpec){{-0.4f,-1.0f,-0.5f},(Color){255,244,225,255},2.2f});

    DemoActor actors[A_COUNT]={0};
    if(!SetupActors(actors)) {
        fprintf(stderr,"Could not initialize every animation feature actor.\n");
        ReleaseActors(actors); RenderDestroy(renderer); CloseWindow(); return 1;
    }
    World *world=WorldCreate();
    ObjectSpec floorSpec=ObjectDefaults(); floorSpec.name="Showcase floor";
    floorSpec.transform=(SETransform){{0.0f,-0.08f,0.0f},{0,0,0},{13.5f,0.16f,4.2f}};
    floorSpec.color=(Color){68,78,92,255};
    Entity floor=create.cube(world,floorSpec);
    ObjectSpec rootSpec=ObjectDefaults(); rootSpec.name="Root motion driver";
    rootSpec.transform=(SETransform){{5.5f,0.0f,0.0f},{0,0,0},{0.40f,0.40f,0.40f}};
    rootSpec.body=KinematicBody(SE_CAPSULE);
    Entity rootEntity=create.capsule(world,rootSpec);
    EntitySetVisible(world,rootEntity,false);
    if(!world || !floor || !rootEntity) {
        fprintf(stderr,"Could not create showcase world.\n");
        WorldDestroy(world); ReleaseActors(actors); RenderDestroy(renderer); CloseWindow(); return 1;
    }
    if(testMode) {
        se_human_graph_set_float(actors[A_GRAPH].graph,"forward",0.8f);
        se_human_graph_set_float(actors[A_GRAPH].graph,"strafe",0.3f);
        se_human_graph_update(actors[A_GRAPH].graph);
        if(strcmp(se_human_graph_active_state(actors[A_GRAPH].graph),"locomotion")!=0) {
            fprintf(stderr,"Graph transition test failed.\n"); WorldDestroy(world); ReleaseActors(actors); RenderDestroy(renderer); CloseWindow(); return 1;
        }
        for(int i=0;i<A_COUNT;i++) se_human_runtime_update(actors[i].human,1.0f/60.0f);
        if(!se_human_runtime_apply_root_motion(actors[A_ROOT].human,world,rootEntity)) {
            fprintf(stderr,"Root motion kinematic application test failed.\n"); WorldDestroy(world); ReleaseActors(actors); RenderDestroy(renderer); CloseWindow(); return 1;
        }
        WorldStep(world,1.0f/60.0f);
        printf("animation showcase setup passed: six actors, graph, layer, IK, retarget, root motion\n");
        WorldDestroy(world); ReleaseActors(actors); RenderDestroy(renderer); CloseWindow(); return 0;
    }

    Camera3D camera={0}; camera.position=(Vector3){0.0f,3.2f,14.5f}; camera.target=(Vector3){0.0f,1.1f,0.0f};
    camera.up=(Vector3){0,1,0}; camera.fovy=42.0f; camera.projection=CAMERA_PERSPECTIVE;
    float graphSpeed=0.72f, additiveWeight=0.55f, ikOffset=0.12f, elapsed=0.0f;
    while(!WindowShouldClose()) {
        float dt=fminf(GetFrameTime(),0.05f); elapsed+=dt;
        if(IsKeyPressed(KEY_UP)) graphSpeed=fminf(1.0f,graphSpeed+0.1f);
        if(IsKeyPressed(KEY_DOWN)) graphSpeed=fmaxf(0.0f,graphSpeed-0.1f);
        if(IsKeyPressed(KEY_RIGHT)) ikOffset=fminf(0.3f,ikOffset+0.03f);
        if(IsKeyPressed(KEY_LEFT)) ikOffset=fmaxf(-0.1f,ikOffset-0.03f);
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD)) additiveWeight=fminf(1.0f,additiveWeight+0.1f);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT)) additiveWeight=fmaxf(0.0f,additiveWeight-0.1f);

        se_human_graph_set_float(actors[A_GRAPH].graph,"forward",graphSpeed);
        se_human_graph_set_float(actors[A_GRAPH].graph,"strafe",0.45f*sinf(elapsed*0.7f));
        se_human_graph_update(actors[A_GRAPH].graph);
        se_human_runtime_set_additive_layer_weight(actors[A_ADDITIVE].human,
            (unsigned)actors[A_ADDITIVE].additiveLayer,additiveWeight);
        se_human_runtime_set_two_bone_ik_target(actors[A_IK].human,(unsigned)actors[A_IK].ikChain,
            Vector3Add(actors[A_IK].ikBase,(Vector3){ikOffset,0.04f+0.06f*sinf(elapsed*2.0f),0.0f}),actors[A_IK].ikPole,0.75f);
        for(int i=0;i<A_COUNT;i++) se_human_runtime_update(actors[i].human,dt);
        se_human_runtime_apply_root_motion(actors[A_ROOT].human,world,rootEntity);
        WorldStep(world,dt);

        BeginDrawing(); ClearBackground((Color){24,31,42,255});
        RenderBegin(renderer,camera); RenderWorld(renderer,world,camera);
        for(int i=0;i<A_COUNT;i++) {
            SETransform t={{-5.5f+2.2f*i,0.0f,0.0f},{0,0,0},{0.40f,0.40f,0.40f}};
            if(i==A_ROOT) t=transform.local(world,rootEntity);
            se_human_runtime_draw(actors[i].human,t);
        }
        RenderEnd(renderer);
        DrawText("SIMPLE ENGINE  |  HUMAN ANIMATION FEATURE TEST",22,16,22,RAYWHITE);
        const char *labels[A_COUNT]={"1 CLIP PLAYBACK","2 RETARGET","3 GRAPH + BLEND","4 ADDITIVE","5 TWO-BONE IK","6 ROOT MOTION"};
        for(int i=0;i<A_COUNT;i++) {
            int x=22+i*235;
            DrawText(labels[i],x,745,16,(Color){255,207,124,255});
            DrawText(i==A_RETARGET?"separate GLBs, shared rig":i==A_GRAPH?"2D strafe/forward blend":
                i==A_ADDITIVE?"punch layer over idle":i==A_IK?"hand two-bone IK":
                i==A_ROOT?"kinematic entity follows clip":"looping walk clip",x,768,13,GRAY);
        }
        DrawText("UP/DOWN graph speed   +/- additive weight   LEFT/RIGHT IK target   ESC quit",22,806,16,RAYWHITE);
        EndDrawing();
    }
    WorldDestroy(world); ReleaseActors(actors); RenderDestroy(renderer); CloseWindow(); return 0;
}
