#ifndef SE_PHYSICS_H
#define SE_PHYSICS_H
#include "se/types.h"

typedef struct { int iterations; bool sleeping; float sleepSeconds; } PhysicsConfig;
typedef struct { int candidates, contacts, sleepingBodies, ccdHits; } PhysicsMetrics;
typedef struct { Vector3 point, normal; float depth; } PhysicsContact;
typedef struct { int candidates, contacts; } PhysicsStats;
typedef struct { Entity entity; Vector3 point, normal; float distance; } RayHit;
typedef enum { CONTACT_BEGIN, CONTACT_END, TRIGGER_BEGIN, TRIGGER_END } EventType;
typedef struct { EventType type; Entity a,b; } ContactEvent;
typedef void (*ContactCallback)(World *, ContactEvent, void *);
typedef struct {
    void (*force)(World *,Entity,Vector3);
    void (*impulse)(World *,Entity,Vector3);
    void (*torque)(World *,Entity,Vector3);
    void (*velocity)(World *,Entity,Vector3);
    Vector3 (*getVelocity)(World *,Entity);
    bool (*raycast)(World *,Vector3,Vector3,float,uint32_t,RayHit *);
} PhysicsModule;
extern const PhysicsModule physics;
PhysicsStats PhysicsGetStats(World *);
PhysicsConfig PhysicsDefaults(void);
void PhysicsConfigure(World *,PhysicsConfig);
PhysicsMetrics PhysicsGetMetrics(World *);
void PhysicsSetCCD(World *,Entity,bool);
void PhysicsWake(World *,Entity);
bool PhysicsIsSleeping(World *,Entity);
void PhysicsAngularVelocity(World *,Entity,Vector3);
Vector3 PhysicsGetAngularVelocity(World *,Entity);
/* World-space anchors at creation. Zero stiffness creates a rigid length constraint. */
JointID PhysicsDistanceJoint(World *,Entity,Entity,Vector3,Vector3,float,float,float);
void PhysicsRemoveJoint(World *,JointID);
int PhysicsGetContacts(World *,PhysicsContact *out,int capacity);
void PhysicsDebugDraw(World *); /* call inside BeginMode3D */
/* Backend information and Box3D solver settings. Legacy reports one substep. */
const char *PhysicsBackendName(void);
bool PhysicsSetSubsteps(World *,int count);
int PhysicsGetSubsteps(World *);
int PhysicsGetWorkerCount(World *);
/* Extended features require Box3D. Legacy returns false, 0 or no hit. */
bool PhysicsSupportsExtended(void);
typedef struct {
    bool limitEnabled, motorEnabled;
    float lower, upper, motorSpeed, maxMotorForce;
} JointDrive;
/* Hinge angles and speeds use radians. Slider limits use world units. */
JointID PhysicsHingeJoint(World *,Entity,Entity,Vector3 anchor,Vector3 axis,JointDrive);
JointID PhysicsSliderJoint(World *,Entity,Entity,Vector3 anchor,Vector3 axis,JointDrive);
JointID PhysicsFixedJoint(World *,Entity,Entity,Vector3 anchor);
/* Results are world-local entities. Overlap order is unspecified. */
int PhysicsOverlapSphere(World *,Vector3 center,float radius,uint32_t mask,Entity *out,int capacity);
bool PhysicsCastSphere(World *,Vector3 center,float radius,Vector3 translation,uint32_t mask,RayHit *out);
#endif
