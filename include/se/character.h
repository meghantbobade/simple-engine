#ifndef SE_CHARACTER_H
#define SE_CHARACTER_H
#include "se/types.h"

/* maxSlopeDegrees=0 selects the default 50 degree walkable slope. */
typedef struct { float radius, height, speed, jumpSpeed, stepHeight, maxSlopeDegrees; } CharacterSpec;

typedef struct {
    Entity (*create)(World *,Vector3,CharacterSpec);
    /* Creates a character whose capsule bottom is at the supplied position. */
    Entity (*create_at_feet)(World *,Vector3,CharacterSpec);
    void (*move)(World *,Entity,Vector3,bool,float);
    bool (*grounded)(World *,Entity);
    /* Returns the world-space bottom-center of the character capsule. */
    bool (*feet_position)(World *,Entity,Vector3 *out);
} CharacterModule;
extern const CharacterModule character;
#endif
