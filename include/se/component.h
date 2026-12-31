#ifndef SE_COMPONENT_H
#define SE_COMPONENT_H
#include "se/types.h"

typedef int ComponentType;
/* Components are fixed-size, byte-copyable data. Type IDs belong to a world. */
typedef struct {
    ComponentType (*registerType)(World *,const char *,size_t);
    void *(*add)(World *,Entity,ComponentType);
    void *(*get)(World *,Entity,ComponentType);
    void (*remove)(World *,Entity,ComponentType);
    Entity (*next)(World *,ComponentType,Entity); /* 0 starts iteration */
} ComponentModule;
extern const ComponentModule component;
#endif
