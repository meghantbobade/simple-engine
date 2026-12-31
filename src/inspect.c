#include "internal.h"
#include "se/inspect.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static unsigned SafeCapacity(unsigned count) { return count<SE_INSPECT_COLLIDERS_MAX?count:SE_INSPECT_COLLIDERS_MAX; }

bool SEInspectObject(World *w,Entity e,SEObjectInfo *out) {
    Slot *s=GetSlot(w,e);
    if(!s || !out) return false;
    memset(out,0,sizeof(*out));
    out->entity=e; out->parent=s->parent;
    memcpy(out->name,s->name,sizeof(out->name)); out->name[sizeof(out->name)-1]=0;
    out->visible=!s->hidden; out->hasBody=s->body.type!=BODY_NONE;
    out->hasCharacter=s->hasCharacter; out->grounded=s->grounded; out->sleeping=PhysicsIsSleeping(w,e);
    out->shape=s->shape; out->body=s->body; out->localTransform=s->local; out->color=s->color;
    Matrix world=WorldMatrix(w,e); Vector3 scale; Quaternion rotation;
    MatrixDecompose(world,&out->worldTransform.position,&rotation,&scale);
    Vector3 angles=QuaternionToEuler(rotation);
    out->worldTransform.rotation=Vector3Scale(angles,RAD2DEG); out->worldTransform.scale=scale;
    out->linearVelocity=out->hasBody?physics.getVelocity(w,e):(Vector3){0};
    out->angularVelocity=out->hasBody?PhysicsGetAngularVelocity(w,e):(Vector3){0};
    out->mass=out->hasBody?PhysicsGetMass(w,e):0.0f;
    out->bounds=BodyBounds(w,e);
    for(int i=0;i<CAP;i++) if(w->slots[i].used && w->slots[i].parent==e) out->childCount++;

    out->colliderCount=out->hasBody?1u:0u;
    unsigned added=out->hasBody?SafeCapacity((unsigned)fmaxf(0,PhysicsGetCompoundColliderCount(w,e))):0;
    if(out->hasBody) {
        PhysicsColliderInfo *base=&out->colliders[0];
        base->id=0; base->localRotation=(Vector3){0};
        base->localOffset=(Vector3){0};
        base->type=s->body.shape==SE_SPHERE?PHYSICS_COLLIDER_SPHERE:
            s->body.shape==SE_CAPSULE?PHYSICS_COLLIDER_CAPSULE:
            s->body.shape==SE_CYLINDER?PHYSICS_COLLIDER_CONVEX:PHYSICS_COLLIDER_BOX;
        base->halfExtents=Vector3Scale(s->local.scale,0.5f);
        base->radius=fminf(s->local.scale.x,fminf(s->local.scale.y,s->local.scale.z))*0.5f;
        base->halfSegment=fmaxf(0.0f,s->local.scale.y*0.5f-base->radius);
        base->friction=s->body.friction; base->restitution=s->body.restitution;
        base->layer=s->body.layer; base->mask=s->body.mask; base->trigger=s->body.trigger;
        for(unsigned i=0;i<added;i++) {
            if(PhysicsGetCompoundCollider(w,e,(int)i,&out->colliders[i+1])) out->colliderCount++;
        }
    }
    int index=(int)(e&65535u)-1;
    for(int i=0;i<COMPONENT_CAP;i++) {
        ComponentStore *c=&w->components[i];
        if(c->present && c->present[index] && out->componentCount<SE_INSPECT_COMPONENTS_MAX) {
            strncpy(out->componentNames[out->componentCount],c->name,sizeof(out->componentNames[0])-1);
            out->componentCount++;
        }
    }
    return true;
}

unsigned SEInspectScene(World *w,SEObjectInfo *out,unsigned capacity,SESceneInfo *summary) {
    if(!w) return 0;
    SESceneInfo info={0}; info.gravity=w->gravity;
    snprintf(info.physicsBackend,sizeof(info.physicsBackend),"%s",PhysicsBackendName());
    info.physics=PhysicsGetDiagnostics(w); info.jointCount=(unsigned)PhysicsGetJointCount(w);
    unsigned total=0;
    for(int i=0;i<CAP;i++) if(w->slots[i].used) {
        Entity e=MakeId(w,i); Slot *s=&w->slots[i]; total++;
        if(!s->hidden) info.visibleCount++;
        if(s->body.type!=BODY_NONE) info.bodyCount++;
        if(s->hasCharacter) info.characterCount++;
        if(out && total<=capacity) SEInspectObject(w,e,&out[total-1]);
    }
    info.entityCount=total;
    for(int i=0;i<COMPONENT_CAP;i++) if(w->components[i].size) info.componentTypeCount++;
    if(summary) *summary=info;
    return total;
}

typedef struct { char *out; size_t capacity,used; } JsonBuffer;
static void Append(JsonBuffer *b,const char *format,...) {
    va_list args; va_start(args,format);
    int n=vsnprintf(b->out && b->used<b->capacity?b->out+b->used:NULL,
        b->used<b->capacity?b->capacity-b->used:0,format,args);
    va_end(args); if(n>0) b->used+=(size_t)n;
}
static void AppendString(JsonBuffer *b,const char *s) {
    Append(b,"\"");
    if(s) for(;*s;s++) {
        unsigned char c=(unsigned char)*s;
        if(c=='\"'||c=='\\') Append(b,"\\%c",c);
        else if(c<32) Append(b,"\\u%04x",(unsigned)c);
        else Append(b,"%c",c);
    }
    Append(b,"\"");
}
static const char *ShapeName(Shape s) {
    switch(s) { case SE_CUBE:return "cube";case SE_SPHERE:return "sphere";case SE_CYLINDER:return "cylinder";case SE_CAPSULE:return "capsule";default:return "unknown"; }
}
static const char *BodyName(BodyType t) {
    switch(t) { case BODY_STATIC:return "static";case BODY_DYNAMIC:return "dynamic";case BODY_KINEMATIC:return "kinematic";default:return "none"; }
}
static void AppendVector(JsonBuffer *b,Vector3 v) { Append(b,"[%.6g,%.6g,%.6g]",v.x,v.y,v.z); }
static void AppendTransform(JsonBuffer *b,SETransform t) {
    Append(b,"{\"position\":");AppendVector(b,t.position);Append(b,",\"rotationDegrees\":");AppendVector(b,t.rotation);
    Append(b,",\"scale\":");AppendVector(b,t.scale);Append(b,"}");
}
static void AppendObject(JsonBuffer *b,const SEObjectInfo *o) {
    Append(b,"{\"entity\":%u,\"name\":",o->entity);AppendString(b,o->name);
    Append(b,",\"parent\":%u,\"children\":%u,\"visible\":%s,\"shape\":",o->parent,o->childCount,o->visible?"true":"false");
    AppendString(b,ShapeName(o->shape)); Append(b,",\"localTransform\":");AppendTransform(b,o->localTransform);
    Append(b,",\"worldTransform\":");AppendTransform(b,o->worldTransform);
    Append(b,",\"colorRGBA\":[%u,%u,%u,%u],\"body\":{\"type\":",o->color.r,o->color.g,o->color.b,o->color.a);
    AppendString(b,BodyName(o->body.type));
    Append(b,",\"mass\":%.6g,\"friction\":%.6g,\"restitution\":%.6g,\"layer\":%u,\"mask\":%u,\"trigger\":%s,\"sleeping\":%s,\"velocity\":",
        o->mass,o->body.friction,o->body.restitution,o->body.layer,o->body.mask,o->body.trigger?"true":"false",o->sleeping?"true":"false");
    AppendVector(b,o->linearVelocity);Append(b,",\"angularVelocity\":");AppendVector(b,o->angularVelocity);
    Append(b,"},\"colliders\":[");
    for(unsigned i=0;i<o->colliderCount;i++) {
        const PhysicsColliderInfo *c=&o->colliders[i]; if(i) Append(b,",");
        Append(b,"{\"id\":%u,\"type\":%d,\"offset\":",c->id,(int)c->type);AppendVector(b,c->localOffset);
        Append(b,",\"halfExtents\":");AppendVector(b,c->halfExtents);Append(b,",\"radius\":%.6g,\"halfSegment\":%.6g}",c->radius,c->halfSegment);
    }
    Append(b,"],\"components\":[");
    for(unsigned i=0;i<o->componentCount;i++) { if(i) Append(b,",");AppendString(b,o->componentNames[i]); }
    Append(b,"]}");
}
size_t SEInspectObjectJson(World *w,Entity e,char *out,size_t capacity) {
    SEObjectInfo info; if(!SEInspectObject(w,e,&info)) return 0;
    JsonBuffer b={out,capacity,0}; AppendObject(&b,&info);
    if(out && capacity) out[b.used<capacity?b.used:capacity-1]=0;
    return b.used;
}
size_t SEInspectSceneJson(World *w,char *out,size_t capacity) {
    SESceneInfo summary; unsigned count=SEInspectScene(w,NULL,0,&summary); if(!w) return 0;
    JsonBuffer b={out,capacity,0};
    Append(&b,"{\"summary\":{\"entities\":%u,\"visible\":%u,\"bodies\":%u,\"characters\":%u,\"jointCount\":%u,\"gravity\":",
        summary.entityCount,summary.visibleCount,summary.bodyCount,summary.characterCount,summary.jointCount);
    AppendVector(&b,summary.gravity);Append(&b,",\"physicsBackend\":");AppendString(&b,summary.physicsBackend);Append(&b,"},\"objects\":[");
    bool comma=false;
    for(int i=0;i<CAP;i++) if(w->slots[i].used) {
        SEObjectInfo info; if(!SEInspectObject(w,MakeId(w,i),&info)) continue;
        if(comma) Append(&b,",");
        AppendObject(&b,&info);
        comma=true;
    }
    (void)count; Append(&b,"]}");
    if(out && capacity) out[b.used<capacity?b.used:capacity-1]=0;
    return b.used;
}
