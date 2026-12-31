#ifndef SE_INSPECT_H
#define SE_INSPECT_H

#include "se/render.h"

#define SE_INSPECT_COMPONENTS_MAX 16
#define SE_INSPECT_COLLIDERS_MAX 9

typedef struct {
    Entity entity, parent;
    char name[64];
    bool visible, hasBody, hasCharacter, grounded, sleeping;
    Shape shape;
    BodySpec body;
    SETransform localTransform, worldTransform;
    Color color;
    Vector3 linearVelocity, angularVelocity;
    float mass;
    BoundingBox bounds;
    unsigned childCount;
    unsigned colliderCount;
    PhysicsColliderInfo colliders[SE_INSPECT_COLLIDERS_MAX];
    unsigned componentCount;
    char componentNames[SE_INSPECT_COMPONENTS_MAX][48];
} SEObjectInfo;

typedef struct {
    unsigned entityCount, visibleCount, bodyCount, characterCount;
    unsigned componentTypeCount, jointCount;
    Vector3 gravity;
    char physicsBackend[32];
    PhysicsDiagnostics physics;
} SESceneInfo;

/* Copies an entity snapshot. Returns false for invalid world/entity/output. */
bool SEInspectObject(World *world,Entity entity,SEObjectInfo *out);
/* Copies up to capacity snapshots and returns the total number of live entities. */
unsigned SEInspectScene(World *world,SEObjectInfo *out,unsigned capacity,SESceneInfo *summary);
/* Writes a JSON object snapshot. Returns characters required, excluding NUL. */
size_t SEInspectObjectJson(World *world,Entity entity,char *out,size_t capacity);
/* Writes a JSON scene summary and object list. Returns characters required, excluding NUL. */
size_t SEInspectSceneJson(World *world,char *out,size_t capacity);

#endif
