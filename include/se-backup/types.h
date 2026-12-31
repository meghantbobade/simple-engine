#ifndef SE_TYPES_H
#define SE_TYPES_H
#include "raylib.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define SE_VERSION "3.9-preview"
typedef uint32_t Entity;
typedef uint32_t JointID;
typedef uint32_t JointID;
typedef struct World World;
typedef enum { SE_CUBE, SE_SPHERE, SE_CYLINDER, SE_CAPSULE } Shape;
typedef enum { BODY_NONE, BODY_STATIC, BODY_DYNAMIC, BODY_KINEMATIC } BodyType;
typedef struct { Vector3 position, rotation, scale; } SETransform;
typedef struct {
    BodyType type;
    Shape shape;
    float mass, friction, restitution;
    uint32_t layer, mask;
    bool trigger;
} BodySpec;
typedef struct {
    const char *name;
    SETransform transform;
    Color color;
    BodySpec body;
} ObjectSpec;
#endif
