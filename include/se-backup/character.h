#ifndef SE_CHARACTER_H
#define SE_CHARACTER_H
#include "se/types.h"

typedef struct { float radius, height, speed, jumpSpeed, stepHeight; } CharacterSpec;

typedef struct {
    Entity (*create)(World *,Vector3,CharacterSpec);
    void (*move)(World *,Entity,Vector3,bool,float);
    bool (*grounded)(World *,Entity);
} CharacterModule;
extern const CharacterModule character;
#endif
