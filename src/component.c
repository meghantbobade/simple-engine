#include "internal.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static ComponentType Register(World *w,const char *name,size_t size) {
    if(!w || !name || !*name || strlen(name)>=48 || !size || size>4096) return 0;
    for(const char *p=name;*p;p++) if(!isalnum((unsigned char)*p) && *p!='_') return 0;
    for(int i=0;i<COMPONENT_CAP;i++) if(w->components[i].size && !strcmp(w->components[i].name,name))
        return w->components[i].size==size?i+1:0;
    for(int i=0;i<COMPONENT_CAP;i++) if(!w->components[i].size) {
        ComponentStore *c=&w->components[i];
        c->data=calloc(CAP,size); c->present=calloc(CAP,1);
        if(!c->data || !c->present) { free(c->data); free(c->present); *c=(ComponentStore){0}; return 0; }
        strcpy(c->name,name); c->size=size; return i+1;
    }
    return 0;
}
static ComponentStore *Store(World *w,int t) {
    return w && t>0 && t<=COMPONENT_CAP && w->components[t-1].size ? &w->components[t-1]:NULL;
}
static void *Get(World *w,Entity e,int t) {
    ComponentStore *c=Store(w,t);
    if(!c || !GetSlot(w,e)) return NULL;
    int i=(int)(e&65535u)-1;
    return c->present[i]?c->data+i*c->size:NULL;
}
static void *Add(World *w,Entity e,int t) {
    ComponentStore *c=Store(w,t);
    if(!c || !GetSlot(w,e)) return NULL;
    int i=(int)(e&65535u)-1;
    if(!c->present[i]) { memset(c->data+i*c->size,0,c->size); c->present[i]=1; }
    return c->data+i*c->size;
}
static void Remove(World *w,Entity e,int t) {
    ComponentStore *c=Store(w,t);
    if(c && GetSlot(w,e)) c->present[(e&65535u)-1]=0;
}
static Entity Next(World *w,int t,Entity previous) {
    ComponentStore *c=Store(w,t); if(!c) return 0;
    int start=previous?(int)(previous&65535u):0;
    if(start>CAP) return 0;
    for(int i=start;i<CAP;i++) if(c->present[i] && w->slots[i].used) return MakeId(w,i);
    return 0;
}
void ComponentsCopy(World *w,Entity from,Entity to) {
    for(int k=1;k<=COMPONENT_CAP;k++) {
        void *a=Get(w,from,k);
        if(a) { void *b=Add(w,to,k); if(b) memcpy(b,a,w->components[k-1].size); }
    }
}
const ComponentModule component={Register,Add,Get,Remove,Next};
