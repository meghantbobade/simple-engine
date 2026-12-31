#ifndef SE_WORLD_H
#define SE_WORLD_H
#include "se/physics.h"

void EntitySetVisible(World *,Entity,bool);
World *WorldCreate(void);
/* Box3D supports 1–8 workers. Legacy supports one. Default is one. */
World *WorldCreateWithPhysicsWorkers(int workers);
void WorldDestroy(World *w);
void WorldStep(World *w, float dt);
void WorldDraw(World *w);
void WorldGravity(World *w, Vector3 gravity);
void WorldEvents(World *w, ContactCallback callback, void *user);
SETransform TransformIdentity(void);
ObjectSpec ObjectDefaults(void);
BodySpec DynamicBody(Shape shape, float mass);
BodySpec StaticBody(Shape shape);
BodySpec KinematicBody(Shape shape);

typedef struct {
    Entity (*cube)(World *,ObjectSpec);
    Entity (*sphere)(World *,ObjectSpec);
    Entity (*cylinder)(World *,ObjectSpec);
    Entity (*capsule)(World *,ObjectSpec);
} CreateModule;
extern const CreateModule create;
typedef struct {
    bool (*alive)(World *,Entity);
    void (*destroy)(World *,Entity);
    bool (*parent)(World *,Entity,Entity); /* keeps local SETransform */
    Entity (*find)(World *,const char *);
    Entity (*duplicate)(World *,Entity);
} EntityModule;
extern const EntityModule entity;
typedef struct {
    bool (*set)(World *,Entity,SETransform);
    SETransform (*local)(World *,Entity);
    Vector3 (*position)(World *,Entity);
} TransformModule;
extern const TransformModule transform;
#endif
