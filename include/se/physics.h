#ifndef SE_PHYSICS_H
#define SE_PHYSICS_H
#include "se/types.h"

typedef struct { int iterations; bool sleeping; float sleepSeconds; } PhysicsConfig;
typedef struct { int candidates, contacts, sleepingBodies, ccdHits; } PhysicsMetrics;
typedef struct { Vector3 point, normal; float depth; } PhysicsContact;
typedef struct { Entity a,b; Vector3 point,normal; float depth,normalImpulse,normalVelocity; } PhysicsImpact;
typedef struct { int candidates, contacts; } PhysicsStats;
/* Latest completed physics step. Times are milliseconds, counts are pairs/bodies. */
typedef struct {
    float stepMs, collisionMs, solverMs, transformMs;
    int bodyCount, shapeCount, contactPairs, joints, sleepingBodies, islands;
    int substeps, workers;
} PhysicsDiagnostics;
typedef struct { Entity entity; Vector3 point, normal; float distance; } RayHit;
typedef struct { uint32_t layerMask; bool includeTriggers; Entity ignoreEntity; } PhysicsQueryFilter;
typedef uint32_t ColliderID;
typedef enum { CONTACT_BEGIN, CONTACT_END, TRIGGER_BEGIN, TRIGGER_END } EventType;
typedef struct { EventType type; Entity a,b; } ContactEvent;
typedef void (*ContactCallback)(World *, ContactEvent, void *);
typedef enum { PHYSICS_JOINT_DISTANCE,PHYSICS_JOINT_HINGE,PHYSICS_JOINT_SLIDER,PHYSICS_JOINT_FIXED } PhysicsJointType;
typedef struct {
    JointID id; PhysicsJointType type; Entity a,b;
    Vector3 anchorA,anchorB,axis;
    float length,stiffness,damping;
    bool limitEnabled,motorEnabled;
    float lower,upper,motorSpeed,maxMotorForce;
} PhysicsJointInfo;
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
bool PhysicsSetMass(World *,Entity,float kilograms); /* dynamic body exact total mass */
float PhysicsGetMass(World *,Entity);
bool PhysicsIsKinematic(World *,Entity);
/* World-space anchors at creation. Zero stiffness creates a rigid length constraint. */
JointID PhysicsDistanceJoint(World *,Entity,Entity,Vector3,Vector3,float,float,float);
void PhysicsRemoveJoint(World *,JointID);
int PhysicsGetContacts(World *,PhysicsContact *out,int capacity);
int PhysicsGetImpacts(World *,PhysicsImpact *out,int capacity);
void PhysicsDebugDraw(World *); /* call inside BeginMode3D */
/* Backend information and Box3D solver settings. Legacy reports one substep. */
const char *PhysicsBackendName(void);
bool PhysicsSetSubsteps(World *,int count);
int PhysicsGetSubsteps(World *);
int PhysicsGetWorkerCount(World *);
PhysicsDiagnostics PhysicsGetDiagnostics(World *);
/* Call inside a raylib BeginMode3D/EndMode3D block. */
void PhysicsDebugDrawColliders(World *);
void PhysicsDebugDrawJoints(World *);
void PhysicsDebugDrawBounds(World *);
/* Extended features require Box3D. Legacy returns false, 0 or no hit. */
bool PhysicsSupportsExtended(void);
typedef struct {
    bool limitEnabled, motorEnabled;
    float lower, upper, motorSpeed, maxMotorForce;
} JointDrive;
int PhysicsGetJointCount(World *);
bool PhysicsGetJoint(World *,int index,PhysicsJointInfo *out);
JointID PhysicsAddJointInfo(World *,const PhysicsJointInfo *);
/* Hinge angles and speeds use radians. Slider limits use world units. */
JointID PhysicsHingeJoint(World *,Entity,Entity,Vector3 anchor,Vector3 axis,JointDrive);
JointID PhysicsSliderJoint(World *,Entity,Entity,Vector3 anchor,Vector3 axis,JointDrive);
JointID PhysicsFixedJoint(World *,Entity,Entity,Vector3 anchor);
/* Results are world-local entities. Overlap order is unspecified. */
int PhysicsOverlapSphere(World *,Vector3 center,float radius,uint32_t mask,Entity *out,int capacity);
bool PhysicsCastSphere(World *,Vector3 center,float radius,Vector3 translation,uint32_t mask,RayHit *out);
bool PhysicsCastSphereFiltered(World *,Vector3 center,float radius,Vector3 translation,PhysicsQueryFilter,RayHit *out);
typedef enum { PHYSICS_COLLIDER_BOX, PHYSICS_COLLIDER_SPHERE, PHYSICS_COLLIDER_CAPSULE, PHYSICS_COLLIDER_CONVEX } PhysicsColliderType;
typedef struct {
    ColliderID id;
    PhysicsColliderType type;
    Vector3 localOffset, localRotation, halfExtents;
    float radius, halfSegment;
    int vertexCount;
    Vector3 vertices[64];
    bool materialOverride, densityOverride, trigger;
    float friction, restitution, density;
    uint32_t layer, mask;
} PhysicsColliderInfo;
int PhysicsOverlapSphereFiltered(World *,Vector3 center,float radius,PhysicsQueryFilter,Entity *out,int capacity);
int PhysicsOverlapBox(World *,Vector3 center,Vector3 halfExtents,Vector3 rotation,PhysicsQueryFilter,Entity *out,int capacity);
int PhysicsOverlapCapsule(World *,Vector3 center,float radius,float halfSegment,Vector3 axis,PhysicsQueryFilter,Entity *out,int capacity);
bool PhysicsCastBox(World *,Vector3 center,Vector3 halfExtents,Vector3 rotation,Vector3 translation,PhysicsQueryFilter,RayHit *out);
bool PhysicsCastCapsule(World *,Vector3 center,float radius,float halfSegment,Vector3 axis,Vector3 translation,PhysicsQueryFilter,RayHit *out);
/* Adds a convex collider to an existing body. Vertex coordinates are local to its entity. */
bool PhysicsAddConvexHull(World *,Entity,const Vector3 *vertices,int count,Vector3 localOffset);
/* Convenience compound colliders inherit their body's material/filter. Extents are half sizes. */
ColliderID PhysicsAddBoxCollider(World *,Entity,Vector3 halfExtents,Vector3 localOffset,Vector3 localRotation);
ColliderID PhysicsAddSphereCollider(World *,Entity,float radius,Vector3 localOffset);
ColliderID PhysicsAddCapsuleCollider(World *,Entity,float radius,float halfSegment,Vector3 localOffset,Vector3 localRotation);
ColliderID PhysicsAddConvexCollider(World *,Entity,const Vector3 *vertices,int count,Vector3 localOffset,Vector3 localRotation);
bool PhysicsRemoveCollider(World *,Entity,ColliderID);
int PhysicsGetCompoundColliderCount(World *,Entity);
bool PhysicsGetCompoundCollider(World *,Entity,int index,PhysicsColliderInfo *out);
ColliderID PhysicsAddColliderInfo(World *,Entity,const PhysicsColliderInfo *);
/* Static-only collision geometry. Indices are triples; height samples are row-major. */
ColliderID PhysicsAddTriangleMeshCollider(World *,Entity,const Vector3 *vertices,int vertexCount,
                                          const uint32_t *indices,int indexCount,Vector3 scale);
ColliderID PhysicsAddHeightFieldCollider(World *,Entity,const float *heights,int rows,int columns,Vector3 scale);
#endif
