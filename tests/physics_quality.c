#include "se/engine.h"
#include "raymath.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"Physics quality failure at line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct { int begins,ends,triggers; uint64_t sequence; } EventCounts;
static void Events(World *w,ContactEvent e,void *user) {
    (void)w; EventCounts *c=user;
    c->sequence=(c->sequence*1099511628211ull)^(uint64_t)e.type;
    c->sequence=(c->sequence*1099511628211ull)^e.a;
    c->sequence=(c->sequence*1099511628211ull)^e.b;
    if(e.type==CONTACT_BEGIN) c->begins++;
    if(e.type==CONTACT_END) c->ends++;
    if(e.type==TRIGGER_BEGIN||e.type==TRIGGER_END) c->triggers++;
}
static Entity Make(World *w,Shape shape,BodySpec body,Vector3 p,Vector3 size) {
    ObjectSpec s=ObjectDefaults(); s.transform.position=p; s.transform.scale=size; s.body=body;
    if(shape==SE_SPHERE) return create.sphere(w,s);
    if(shape==SE_CAPSULE) return create.capsule(w,s);
    return create.cube(w,s);
}
static uint64_t HashStep(uint64_t h,uint32_t x) {
    for(int i=0;i<4;i++) { h^=(x>>(i*8))&255u; h*=1099511628211ull; }
    return h;
}
static uint32_t Quantize(float x) {
    if(!isfinite(x)) return UINT32_MAX;
    double scaled=nearbyint((double)x*100000.0);
    if(scaled>2147483647.0) scaled=2147483647.0;
    if(scaled< -2147483647.0) scaled=-2147483647.0;
    return (uint32_t)(int32_t)scaled;
}
static int DeterminismRun(int workers,uint64_t *hashOut,EventCounts *eventsOut) {
    World *w=WorldCreateWithPhysicsWorkers(workers); if(!w) return 0;
    WorldGravity(w,(Vector3){0,-9.81f,0}); EventCounts events={0}; WorldEvents(w,Events,&events);
    if(!Make(w,SE_CUBE,StaticBody(SE_CUBE),(Vector3){0,-0.5f,0},(Vector3){20,1,20})) { WorldDestroy(w); return 0; }
    Entity ids[32];
    for(int i=0;i<32;i++) {
        float x=(float)((i%8)-4)*0.9f, z=(float)((i/8)-2)*0.9f;
        ids[i]=Make(w,(i&1)?SE_SPHERE:SE_CUBE,DynamicBody((i&1)?SE_SPHERE:SE_CUBE,1.0f+(i%3)),
                    (Vector3){x,1.0f+(i/8)*1.1f,z},(Vector3){0.8f,0.8f,0.8f});
        if(!ids[i]) { WorldDestroy(w); return 0; }
    }
    for(int frame=0;frame<360;frame++) WorldStep(w,1.0f/60.0f);
    uint64_t h=1469598103934665603ull;
    for(int i=0;i<32;i++) {
        Vector3 p=transform.position(w,ids[i]),v=physics.getVelocity(w,ids[i]);
        if(!isfinite(p.x)||!isfinite(p.y)||!isfinite(p.z)||!isfinite(v.x)||!isfinite(v.y)||!isfinite(v.z)) { WorldDestroy(w); return 0; }
        h=HashStep(h,Quantize(p.x)); h=HashStep(h,Quantize(p.y)); h=HashStep(h,Quantize(p.z));
        h=HashStep(h,Quantize(v.x)); h=HashStep(h,Quantize(v.y)); h=HashStep(h,Quantize(v.z));
    }
    *hashOut=h; *eventsOut=events; WorldDestroy(w); return 1;
}
static int CharacterPlatformCheck(void) {
    World *w=WorldCreate(); if(!w) return 0;
    WorldGravity(w,(Vector3){0,-9.81f,0});
    Entity platform=Make(w,SE_CUBE,KinematicBody(SE_CUBE),(Vector3){0,0,0},(Vector3){8,0.5f,8});
    CharacterSpec spec={0.35f,1.8f,3.0f,5.0f,0.3f,50.0f};
    Entity player=character.create(w,(Vector3){0,1.15f,0},spec);
    if(!platform||!player) { WorldDestroy(w); return 0; }
    physics.velocity(w,platform,(Vector3){1.0f,0,0});
    for(int i=0;i<90;i++) {
        WorldStep(w,1.0f/60.0f);
        character.move(w,player,(Vector3){0},false,1.0f/60.0f);
    }
    Vector3 p=transform.position(w,player),base=transform.position(w,platform);
    bool carried=character.grounded(w,player)&&p.x>0.5f&&p.x<base.x+0.8f;
    CharacterSpec bad=spec; bad.maxSlopeDegrees=90;
    bool rejectsInvalid=!character.create(w,(Vector3){20,2,0},bad);
    WorldDestroy(w); return carried&&rejectsInvalid;
}
static int CharacterStepCheck(void) {
    World *w=WorldCreate(); if(!w) return 0;
    Entity ground=Make(w,SE_CUBE,StaticBody(SE_CUBE),(Vector3){0,-0.25f,0},(Vector3){12,0.5f,8});
    Entity step=Make(w,SE_CUBE,StaticBody(SE_CUBE),(Vector3){0.8f,0.15f,0},(Vector3){1.0f,0.3f,4});
    CharacterSpec spec={0.35f,1.8f,2.0f,5.0f,0.35f,50.0f};
    Entity player=character.create(w,(Vector3){-1.5f,0.9f,0},spec);
    if(!ground||!step||!player) { WorldDestroy(w); return 0; }
    for(int i=0;i<5;i++) character.move(w,player,(Vector3){0},false,1.0f/60.0f);
    for(int i=0;i<75;i++) character.move(w,player,(Vector3){1,0,0},false,1.0f/60.0f);
    Vector3 p=transform.position(w,player);
    bool crossed=p.x>0.9f&&p.y>1.0f&&character.grounded(w,player);
    WorldDestroy(w); return crossed;
}
static int JointAndEventLifecycleCheck(void) {
    World *w=WorldCreate(); if(!w) return 0;
    WorldGravity(w,(Vector3){0,0,0}); EventCounts events={0}; WorldEvents(w,Events,&events);
    Entity floor=Make(w,SE_CUBE,StaticBody(SE_CUBE),(Vector3){0,-1,0},(Vector3){12,1,12});
    BodySpec sensor=StaticBody(SE_CUBE); sensor.trigger=true; sensor.layer=2;
    Entity trigger=Make(w,SE_CUBE,sensor,(Vector3){0,1,0},(Vector3){2,2,2});
    Entity body=Make(w,SE_CUBE,DynamicBody(SE_CUBE,2),(Vector3){0,1,0},(Vector3){0.5f,0.5f,0.5f});
    Entity anchor=Make(w,SE_CUBE,StaticBody(SE_CUBE),(Vector3){4,1,0},(Vector3){0.5f,0.5f,0.5f});
    if(!floor||!trigger||!body||!anchor) { WorldDestroy(w); return 0; }
    for(int i=0;i<3;i++) WorldStep(w,1.0f/60.0f);
    bool began=events.triggers>0;
    if(!PhysicsSupportsExtended()) { WorldDestroy(w); return began; }
    JointDrive drive={true,true,-0.5f,0.5f,1.0f,20.0f};
    JointID hinge=PhysicsHingeJoint(w,anchor,body,(Vector3){2,1,0},(Vector3){0,0,1},drive);
    JointID spring=PhysicsDistanceJoint(w,anchor,body,(Vector3){4,1,0},(Vector3){0,1,0},2,40,4);
    bool valid=hinge&&spring&&PhysicsGetJointCount(w)==2;
    PhysicsRemoveJoint(w,hinge); valid=valid&&PhysicsGetJointCount(w)==1;
    entity.destroy(w,anchor); valid=valid&&PhysicsGetJointCount(w)==0;
    WorldDestroy(w); return began&&valid;
}
static int StressAndTiming(double *milliseconds,int *contacts) {
    World *w=WorldCreate(); if(!w) return 0;
    WorldGravity(w,(Vector3){0,-9.81f,0});
    if(!Make(w,SE_CUBE,StaticBody(SE_CUBE),(Vector3){0,-0.5f,0},(Vector3){30,1,30})) { WorldDestroy(w); return 0; }
    for(int i=0;i<128;i++) {
        float x=(float)((i%16)-8)*0.9f,z=(float)((i/16)-4)*0.9f;
        if(!Make(w,(i%3)?SE_CUBE:SE_SPHERE,DynamicBody((i%3)?SE_CUBE:SE_SPHERE,1.0f),
            (Vector3){x,1.0f+(i/16)*0.9f,z},(Vector3){0.7f,0.7f,0.7f})) { WorldDestroy(w); return 0; }
    }
    clock_t begin=clock();
    for(int i=0;i<600;i++) WorldStep(w,1.0f/60.0f);
    clock_t end=clock();
    *milliseconds=1000.0*(double)(end-begin)/(double)CLOCKS_PER_SEC;
    PhysicsDiagnostics d=PhysicsGetDiagnostics(w); *contacts=d.contactPairs;
    bool okay=!PhysicsSupportsExtended()||(d.bodyCount>=129&&d.shapeCount>=129);
    for(int i=0;i<128&&okay;i++) {
        Entity e=(Entity)(((uint32_t)1<<16)|(uint32_t)(i+2));
        Vector3 p=transform.position(w,e);
        if(!isfinite(p.x)||!isfinite(p.y)||!isfinite(p.z)||fabsf(p.x)>10000||fabsf(p.y)>10000||fabsf(p.z)>10000) okay=false;
    }
    WorldDestroy(w); return okay;
}
int main(void) {
    uint64_t first=0,second=0; EventCounts evA={0},evB={0};
    REQUIRE(DeterminismRun(1,&first,&evA)); REQUIRE(DeterminismRun(1,&second,&evB));
    REQUIRE(first==second);
    REQUIRE(evA.begins==evB.begins&&evA.ends==evB.ends&&evA.triggers==evB.triggers&&evA.sequence==evB.sequence);
    if(PhysicsSupportsExtended()) {
        uint64_t threaded=0; EventCounts threadedEvents={0};
        REQUIRE(DeterminismRun(2,&threaded,&threadedEvents)); REQUIRE(threaded==first);
        REQUIRE(threadedEvents.sequence==evA.sequence);
    }
    REQUIRE(JointAndEventLifecycleCheck());
    if(PhysicsSupportsExtended()) { REQUIRE(CharacterPlatformCheck()); REQUIRE(CharacterStepCheck()); }
    double ms=0; int contacts=0;
    REQUIRE(StressAndTiming(&ms,&contacts));
    printf("Physics quality suite passed: backend=%s deterministicHash=%016llx contacts=%d stress=128 bodies/600 steps cpuMs=%.3f\n",
        PhysicsBackendName(),(unsigned long long)first,contacts,ms);
    return 0;
}
