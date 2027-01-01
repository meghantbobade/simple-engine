#ifndef SE_INTERNAL_H
#define SE_INTERNAL_H
#include "se/engine.h"
#include "raymath.h"
#include <stdbool.h>
#define CAP 1024
#define COMPONENT_CAP 16
typedef struct { char name[48]; size_t size; unsigned char *data,*present; unsigned schemaVersion; ComponentSerializeFn serialize; ComponentDeserializeFn deserialize; void *serializerUser; } ComponentStore;
typedef struct {
    uint16_t generation;
    bool used, hasCharacter, grounded, hidden, sleeping, ccd, massOverride;
    char name[64];
    Shape shape;
    SETransform local;
    Color color;
    BodySpec body;
    Entity parent;
    Vector3 velocity, angular, force, torque;
    CharacterSpec character; float charVelocity, sleepTime, targetMass;
} Slot;
typedef struct {
    bool used; uint32_t id; Entity a,b;
    Vector3 localA,localB;
    float length,stiffness,damping;
} DistanceJoint;
typedef struct {
    bool (*initialize)(World *,int workers);
    void (*shutdown)(World *);
    void (*step)(World *,float dt);
    const char *name;
    bool extended;
} SEPhysicsBackend;
struct World {
    Slot slots[CAP];
    Vector3 gravity;
    float accumulator;
    ContactCallback callback;
    void *user;
    unsigned char contacts[CAP][CAP/8];
    ComponentStore components[COMPONENT_CAP];
    PhysicsContact debug[256];
    int contactCount, pairCount;
    PhysicsConfig config;
    PhysicsMetrics metrics;
    DistanceJoint joints[128];
    uint32_t nextJoint;
    void *physicsState;
    int physicsWorkers;
};
#ifdef __cplusplus
extern "C" {
#endif
bool WorldInitialize(World *,int workers);
void WorldShutdown(World *);
const SEPhysicsBackend *SEPhysicsBackendGet(void);
#ifdef __cplusplus
}
#endif
#ifdef SE_PHYSICS_BOX3D
bool BoxWorldInit(World *);
void BoxWorldDestroy(World *);
void BoxForget(World *,Entity);
bool BoxCharacterMove(World *,Entity,Vector3,Vector3 *,Vector3 *);
bool BoxCharacterGrounded(World *,Entity);
bool BoxCharacterSupport(World *,Entity,Entity *,Vector3 *);
#endif
void ComponentsCopy(World *,Entity,Entity);
ComponentType ComponentRegisterSerializedByName(World *,const char *,size_t,unsigned);
Slot *GetSlot(World *,Entity);
Entity MakeId(World *,int);
Matrix WorldMatrix(World *,Entity);
Entity Spawn(World *,Shape,ObjectSpec);
void PhysicsStep(World *,float);
BoundingBox BodyBounds(World *,Entity);
#endif





