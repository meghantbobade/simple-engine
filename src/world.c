#include "internal.h"
#include "rlgl.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

Slot *GetSlot(World *w,Entity e) {
    unsigned i=(e&65535u);
    if(!w || !i || i>CAP) return NULL;
    Slot *s=&w->slots[i-1];
    return s->used && s->generation==(e>>16) ? s : NULL;
}
Entity MakeId(World *w,int i) { return ((Entity)w->slots[i].generation<<16)|(unsigned)(i+1); }
World *WorldCreateWithPhysicsWorkers(int workers) {
    if(workers<1 || workers>8) return NULL;
#ifndef SE_PHYSICS_BOX3D
    if(workers!=1) return NULL;
#endif
    World *w=calloc(1,sizeof(*w));
    if(w) { w->physicsWorkers=workers; w->config=PhysicsDefaults(); w->nextJoint=1; w->gravity=(Vector3){0,-9.81f,0}; for(int i=0;i<CAP;i++) w->slots[i].generation=1;
#ifdef SE_PHYSICS_BOX3D
        if(!BoxWorldInit(w)) { free(w); return NULL; }
#endif
    }
    return w;
}
World *WorldCreate(void) { return WorldCreateWithPhysicsWorkers(1); }
void WorldDestroy(World *w) {
    if(!w) return;
#ifdef SE_PHYSICS_BOX3D
    BoxWorldDestroy(w);
#endif
    for(int i=0;i<COMPONENT_CAP;i++) { free(w->components[i].data); free(w->components[i].present); }
    free(w);
}
void EntitySetVisible(World *w,Entity e,bool visible) { Slot *s=GetSlot(w,e); if(s) s->hidden=!visible; }
void WorldGravity(World *w,Vector3 g) { if(w) w->gravity=g; }
void WorldEvents(World *w,ContactCallback cb,void *u) { if(w) { w->callback=cb; w->user=u; } }
SETransform TransformIdentity(void) { return (SETransform){{0,0,0},{0,0,0},{1,1,1}}; }
ObjectSpec ObjectDefaults(void) {
    return (ObjectSpec){NULL,TransformIdentity(),WHITE,{BODY_NONE,SE_CUBE,1,0.5f,0,1,~0u,false}};
}
BodySpec DynamicBody(Shape s,float mass) { return (BodySpec){BODY_DYNAMIC,s,mass,0.5f,0,1,~0u,false}; }
BodySpec StaticBody(Shape s) { return (BodySpec){BODY_STATIC,s,1,0.5f,0,1,~0u,false}; }
BodySpec KinematicBody(Shape s) { BodySpec b=StaticBody(s); b.type=BODY_KINEMATIC; return b; }
Entity Spawn(World *w,Shape shape,ObjectSpec spec) {
    if(!w || shape>SE_CAPSULE || spec.transform.scale.x<=0 || spec.transform.scale.y<=0 || spec.transform.scale.z<=0 ||
       (spec.body.type==BODY_DYNAMIC && spec.body.mass<=0)) return 0;
    for(int i=0;i<CAP;i++) if(!w->slots[i].used && w->slots[i].generation) {
        Slot *s=&w->slots[i]; uint16_t gen=s->generation;
        memset(s,0,sizeof(*s)); s->generation=gen; s->used=true;
        s->shape=shape; s->local=spec.transform; s->color=spec.color; s->body=spec.body;
        if(spec.name) { strncpy(s->name,spec.name,63); }
        return MakeId(w,i);
    }
    return 0;
}
static Entity Cube(World *w,ObjectSpec s) { return Spawn(w,SE_CUBE,s); }
static Entity Sphere(World *w,ObjectSpec s) { return Spawn(w,SE_SPHERE,s); }
static Entity Cylinder(World *w,ObjectSpec s) { return Spawn(w,SE_CYLINDER,s); }
static Entity Capsule(World *w,ObjectSpec s) { return Spawn(w,SE_CAPSULE,s); }
const CreateModule create={Cube,Sphere,Cylinder,Capsule};
Matrix WorldMatrix(World *w,Entity e) {
    Slot *s=GetSlot(w,e);
    if(!s) return MatrixIdentity();
    SETransform t=s->local;
    Matrix m=MatrixMultiply(MatrixMultiply(MatrixScale(t.scale.x,t.scale.y,t.scale.z),
        MatrixRotateXYZ(Vector3Scale(t.rotation,DEG2RAD))),MatrixTranslate(t.position.x,t.position.y,t.position.z));
    return s->parent ? MatrixMultiply(m,WorldMatrix(w,s->parent)) : m;
}
static bool Alive(World *w,Entity e) { return GetSlot(w,e)!=NULL; }
static void Destroy(World *w,Entity e) {
    Slot *s=GetSlot(w,e); if(!s) return;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && w->slots[i].parent==e) Destroy(w,MakeId(w,i));
#ifdef SE_PHYSICS_BOX3D
    BoxForget(w,e);
#endif
    int idx=(int)(e&65535u)-1;
    memset(w->contacts[idx],0,sizeof(w->contacts[idx]));
    for(int i=0;i<CAP;i++) w->contacts[i][idx/8]&=(unsigned char)~(1u<<(idx%8));
    for(int k=0;k<COMPONENT_CAP;k++) if(w->components[k].present) w->components[k].present[idx]=0;
    s->used=false; s->generation++; /* generation 0 retires the slot */
}
static bool Parent(World *w,Entity e,Entity p) {
    Slot *s=GetSlot(w,e);
    if(!s || (p && !GetSlot(w,p)) || (p && s->body.type!=BODY_NONE)) return false;
    for(Entity a=p;a;) { if(a==e) return false; Slot *v=GetSlot(w,a); if(!v) return false; a=v->parent; }
    s->parent=p; return true;
}
static Entity Find(World *w,const char *name) {
    if(!w || !name) return 0;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && !strcmp(w->slots[i].name,name)) return MakeId(w,i);
    return 0;
}
static Entity Duplicate(World *w,Entity e) {
    Slot *s=GetSlot(w,e); if(!s) return 0;
    Slot copy=*s;
    ObjectSpec spec={copy.name,copy.local,copy.color,copy.body};
    Entity n=Spawn(w,copy.shape,spec);
    if(n) { ComponentsCopy(w,e,n); Slot *d=GetSlot(w,n); d->parent=copy.parent; d->hasCharacter=copy.hasCharacter; d->character=copy.character; }
    return n;
}
const EntityModule entity={Alive,Destroy,Parent,Find,Duplicate};
static bool Set(World *w,Entity e,SETransform t) {
    Slot *s=GetSlot(w,e);
    if(!s || t.scale.x<=0 || t.scale.y<=0 || t.scale.z<=0) return false;
    s->local=t; s->sleeping=false; s->sleepTime=0; return true;
}
static SETransform Local(World *w,Entity e) { Slot *s=GetSlot(w,e); return s?s->local:TransformIdentity(); }
static Vector3 Position(World *w,Entity e) { return Vector3Transform((Vector3){0},WorldMatrix(w,e)); }
const TransformModule transform={Set,Local,Position};
void WorldStep(World *w,float dt) {
    if(!w || !isfinite(dt) || dt<=0) return;
    const float h=1.0f/60;
    w->accumulator+=fminf(dt,0.25f);
    while(w->accumulator>=h) { PhysicsStep(w,h); w->accumulator-=h; }
}
void WorldDraw(World *w) {
    if(!w) return;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && !w->slots[i].hidden) {
        Slot *s=&w->slots[i];
        Matrix m=WorldMatrix(w,MakeId(w,i));
        float16 f=MatrixToFloatV(m);
        rlPushMatrix(); rlMultMatrixf(f.v);
        switch(s->shape) {
            case SE_CUBE: DrawCube((Vector3){0},1,1,1,s->color); break;
            case SE_SPHERE: DrawSphere((Vector3){0},0.5f,s->color); break;
            case SE_CYLINDER: DrawCylinder((Vector3){0,-0.5f,0},0.5f,0.5f,1,24,s->color); break;
            case SE_CAPSULE: DrawCapsule((Vector3){0,-0.25f,0},(Vector3){0,0.25f,0},0.25f,12,16,s->color); break;
        }
        rlPopMatrix();
    }
}




