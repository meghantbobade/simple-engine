#ifndef SE_SCENE_H
#define SE_SCENE_H
#include "se/types.h"

typedef struct {
    bool (*save)(World *,const char *);
    World *(*load)(const char *);
    /* On failure, writes a short diagnostic when error/capacity are provided. */
    World *(*load_with_error)(const char *,char *error,size_t capacity);
} SceneModule;
extern const SceneModule scene;
typedef struct {
    bool (*save)(World *,Entity,const char *);
    Entity (*spawn)(World *,const char *,SETransform);
} PrefabModule;
extern const PrefabModule prefab;
#endif
