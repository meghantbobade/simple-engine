#ifndef SE_COMPONENT_H
#define SE_COMPONENT_H
#include "se/types.h"

typedef int ComponentType;
typedef size_t (*ComponentSerializeFn)(const void *data,char *out,size_t capacity,void *user);
typedef bool (*ComponentDeserializeFn)(void *data,const char *payload,size_t length,unsigned version,void *user);
/* Components are fixed-size, byte-copyable data. Type IDs belong to a world. */
typedef struct {
    ComponentType (*registerType)(World *,const char *,size_t);
    ComponentType (*registerSerializableType)(World *,const char *,size_t,unsigned,ComponentSerializeFn,ComponentDeserializeFn,void *);
    void *(*add)(World *,Entity,ComponentType);
    void *(*get)(World *,Entity,ComponentType);
    void (*remove)(World *,Entity,ComponentType);
    Entity (*next)(World *,ComponentType,Entity); /* 0 starts iteration */
} ComponentModule;
extern const ComponentModule component;
#endif
