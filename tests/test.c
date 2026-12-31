#include "se/engine.h"
#include "raymath.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"Failed line %d: %s\n",__LINE__,#x); return 1; } } while(0)
typedef struct { int value; float speed; } Health;
int main(void) {
    SEObjectAnimator objectAnimator={0}; (void)objectAnimator;
    World *w=WorldCreate(); CHECK(w);
    ObjectSpec s=ObjectDefaults(); s.name="root"; s.body.mass=0.0f; s.transform.position=(Vector3){3,0,0};
    Entity root=create.cube(w,s);
    s.name="child"; s.transform.position=(Vector3){2,0,0};
    Entity child=create.sphere(w,s);
    CHECK(entity.parent(w,child,root));
    CHECK(!entity.parent(w,root,child));
    CHECK(fabsf(transform.position(w,child).x-5)<0.001f);
    ComponentType hp=component.registerType(w,"Health",sizeof(Health)); CHECK(hp);
    Health *h=component.add(w,child,hp); CHECK(h); *h=(Health){90,2};
    CHECK(component.next(w,hp,0)==child);
    ObjectSpec compoundSpec=ObjectDefaults(); compoundSpec.name="compound";
    compoundSpec.body=DynamicBody(SE_CUBE,2); compoundSpec.transform.position=(Vector3){20,0,0};
    Entity compound=create.cube(w,compoundSpec); CHECK(compound);
    ColliderID extra=PhysicsAddSphereCollider(w,compound,0.4f,(Vector3){2,0,0});
    if(PhysicsSupportsExtended()) CHECK(extra); else CHECK(!extra);
    if(PhysicsSupportsExtended()) {
        PhysicsColliderInfo sensor={0}; sensor.type=PHYSICS_COLLIDER_SPHERE; sensor.radius=0.35f;
        sensor.localOffset=(Vector3){5,0,0}; sensor.materialOverride=true; sensor.trigger=true;
        sensor.layer=4; sensor.mask=~0u; sensor.friction=0.25f; sensor.restitution=0.15f;
        CHECK(PhysicsAddColliderInfo(w,compound,&sensor));
    }
    ObjectSpec endpointSpec=ObjectDefaults(); endpointSpec.name="joint-endpoint";
    endpointSpec.body=StaticBody(SE_CUBE); endpointSpec.transform.position=(Vector3){24,0,0};
    Entity endpoint=create.cube(w,endpointSpec); CHECK(endpoint);
    JointID savedJoint=PhysicsFixedJoint(w,compound,endpoint,(Vector3){22,0,0});
    if(PhysicsSupportsExtended()) {
        CHECK(savedJoint && PhysicsSetMass(w,compound,7.0f));
        JointDrive savedDrive={true,true,-0.6f,0.6f,1.25f,32.0f};
        CHECK(PhysicsHingeJoint(w,compound,endpoint,(Vector3){22,0,0},(Vector3){0,0,1},savedDrive));
        PhysicsAngularVelocity(w,compound,(Vector3){0.2f,0.4f,0.6f});
    } else CHECK(!savedJoint);
    CHECK(scene.save(w,"build/test.scene"));
    World *copy=scene.load("build/test.scene"); CHECK(copy);
    char loadError[128];
    CHECK(!scene.load_with_error("build/does-not-exist.scene",loadError,sizeof(loadError)));
    CHECK(strstr(loadError,"Cannot open")!=NULL);
    int hp2=component.registerType(copy,"Health",sizeof(Health)); CHECK(hp2);
    Entity c2=entity.find(copy,"child"); CHECK(c2);
    CHECK(((Health *)component.get(copy,c2,hp2))->value==90);
    Entity loadedCompound=entity.find(copy,"compound"); CHECK(loadedCompound);
    if(PhysicsSupportsExtended()) {
        CHECK(PhysicsGetCompoundColliderCount(copy,loadedCompound)==2);
        CHECK(fabsf(PhysicsGetMass(copy,loadedCompound)-7.0f)<0.01f);
        Vector3 angular=PhysicsGetAngularVelocity(copy,loadedCompound);
        CHECK(Vector3Distance(angular,(Vector3){0.2f,0.4f,0.6f})<0.001f);
        CHECK(PhysicsGetJointCount(copy)==2);
        bool hingeRestored=false;
        for(int ji=0;ji<PhysicsGetJointCount(copy);ji++) {
            PhysicsJointInfo jointInfo; CHECK(PhysicsGetJoint(copy,ji,&jointInfo));
            CHECK(entity.alive(copy,jointInfo.a)&&entity.alive(copy,jointInfo.b));
            if(jointInfo.type==PHYSICS_JOINT_HINGE) {
                hingeRestored=jointInfo.motorEnabled&&jointInfo.limitEnabled&&fabsf(jointInfo.motorSpeed-1.25f)<0.001f&&
                    fabsf(jointInfo.maxMotorForce-32.0f)<0.001f;
            }
        }
        CHECK(hingeRestored);
        Entity found[4]; PhysicsQueryFilter filter={~0u,true};
        CHECK(PhysicsOverlapSphereFiltered(copy,(Vector3){22,0,0},0.2f,filter,found,4)==1 && found[0]==loadedCompound);
        PhysicsQueryFilter solidsOnly={~0u,false};
        CHECK(PhysicsOverlapSphereFiltered(copy,(Vector3){25,0,0},0.2f,solidsOnly,found,4)==0);
        CHECK(PhysicsOverlapSphereFiltered(copy,(Vector3){25,0,0},0.2f,filter,found,4)==1 && found[0]==loadedCompound);
    }
    CHECK(prefab.save(w,root,"build/tree.prefab"));
    SETransform t=TransformIdentity(); t.position=(Vector3){10,0,0};
    Entity r2=prefab.spawn(copy,"build/tree.prefab",t); CHECK(r2);
    CHECK(component.next(copy,hp2,c2)!=0);
    CHECK(prefab.save(w,compound,"build/compound.prefab"));
    SETransform compoundPose=TransformIdentity(); compoundPose.position=(Vector3){40,0,0};
    Entity spawnedCompound=prefab.spawn(copy,"build/compound.prefab",compoundPose); CHECK(spawnedCompound);
    if(PhysicsSupportsExtended()) {
        CHECK(PhysicsGetCompoundColliderCount(copy,spawnedCompound)==2);
        CHECK(fabsf(PhysicsGetMass(copy,spawnedCompound)-7.0f)<0.01f);
        CHECK(Vector3Distance(PhysicsGetAngularVelocity(copy,spawnedCompound),(Vector3){0.2f,0.4f,0.6f})<0.001f);
        Entity found[4]; PhysicsQueryFilter filter={~0u,true};
        CHECK(PhysicsOverlapSphereFiltered(copy,(Vector3){42,0,0},0.2f,filter,found,4)==1 && found[0]==spawnedCompound);
        CHECK(PhysicsOverlapSphereFiltered(copy,(Vector3){45,0,0},0.2f,filter,found,4)==1 && found[0]==spawnedCompound);
    }
    Entity dup=entity.duplicate(w,child); CHECK(component.get(w,dup,hp));
    entity.destroy(w,root); CHECK(!entity.alive(w,child));
    s=ObjectDefaults(); s.name="sphere"; s.body=DynamicBody(SE_SPHERE,2);
    s.transform.position=(Vector3){0,2,0};
    Entity ball=create.sphere(w,s);
    s=ObjectDefaults(); s.body=StaticBody(SE_CUBE);
    s.transform.position=(Vector3){0,-0.5f,0}; s.transform.scale=(Vector3){20,1,20};
    create.cube(w,s);
    physics.impulse(w,ball,(Vector3){2,0,0});
    CHECK(physics.getVelocity(w,ball).x>0.99f);
    for(int i=0;i<120;i++) WorldStep(w,1.0f/60);
    CHECK(PhysicsGetStats(w).contacts>0);
    PhysicsContact contacts[8]; CHECK(PhysicsGetContacts(w,contacts,8)>0);
    RayHit hit; CHECK(physics.raycast(w,(Vector3){0,8,0},(Vector3){0,-1,0},20,~0u,&hit));
    WorldDestroy(copy); WorldDestroy(w);
    w=WorldCreate(); CHECK(w);
    WorldGravity(w,(Vector3){0,0,0});
    s=ObjectDefaults(); s.body=StaticBody(SE_CUBE);
    s.transform.scale=(Vector3){0.2f,8,8};
    s.transform.rotation=(Vector3){0,25,0};
    Entity wall=create.cube(w,s); CHECK(wall);
    s=ObjectDefaults(); s.body=DynamicBody(SE_SPHERE,1);
    s.transform.position=(Vector3){-5,0,0};
    s.transform.scale=(Vector3){0.5f,0.5f,0.5f};
    Entity fast=create.sphere(w,s); CHECK(fast);
    PhysicsSetCCD(w,fast,true);
    physics.velocity(w,fast,(Vector3){700,0,0});
    WorldStep(w,1.0f/60);
    if(!strcmp(PhysicsBackendName(),"Legacy V3.8")) CHECK(PhysicsGetMetrics(w).ccdHits>0);
    CHECK(transform.position(w,fast).x<1);
    WorldDestroy(w);
    w=WorldCreate(); CHECK(w);
    WorldGravity(w,(Vector3){0,0,0});
    s=ObjectDefaults(); s.body=StaticBody(SE_CUBE);
    s.transform.position=(Vector3){0,5,0};
    Entity anchor=create.cube(w,s);
    s=ObjectDefaults(); s.body=DynamicBody(SE_SPHERE,1);
    s.transform.position=(Vector3){3,5,0};
    Entity bob=create.sphere(w,s);
    JointID joint=PhysicsDistanceJoint(w,anchor,bob,(Vector3){0,5,0},(Vector3){3,5,0},2,0,0);
    CHECK(joint);
    for(int i=0;i<90;i++) WorldStep(w,1.0f/60);
    CHECK(fabsf(transform.position(w,bob).x-2)<0.15f);
    PhysicsRemoveJoint(w,joint);
    WorldDestroy(w);
    w=WorldCreate(); CHECK(w);
    s=ObjectDefaults(); s.body=StaticBody(SE_CUBE);
    s.transform.position=(Vector3){0,-0.5f,0}; s.transform.scale=(Vector3){10,1,10};
    create.cube(w,s);
    s=ObjectDefaults(); s.body=DynamicBody(SE_SPHERE,1);
    s.transform.position=(Vector3){0,2,0};
    Entity resting=create.sphere(w,s);
    for(int i=0;i<300;i++) WorldStep(w,1.0f/60);
    CHECK(PhysicsIsSleeping(w,resting));
    physics.impulse(w,resting,(Vector3){0,3,0});
    CHECK(!PhysicsIsSleeping(w,resting));
    WorldDestroy(w);
    printf("V3.9 engine tests passed (%s).\n",PhysicsBackendName()); return 0;
}
