#include "internal.h"
#include "box3d/box3d.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { b3ShapeId shape; PhysicsColliderInfo info; void *resource; int resourceType; } NativeCollider;
typedef struct {
    b3BodyId body;
    b3ShapeId shape;
    Entity entity;
    SETransform last;
    NativeCollider extra[8];
    int extraCount;
    float massOverride;
} NativeBody;
typedef struct {
    b3JointId joint;
    JointID id;
    Entity a,b;
    PhysicsJointInfo info;
} NativeJoint;
typedef struct {
    b3WorldId world;
    NativeBody bodies[CAP];
    NativeJoint joints[128];
    int substeps;
    ColliderID nextCollider;
    Vector3 gravity;
    PhysicsDiagnostics diagnostics;
    float syncMs;
} BoxState;

static b3Vec3 B(Vector3 v) { return (b3Vec3){v.x,v.y,v.z}; }
static Vector3 R(b3Vec3 v) { return (Vector3){v.x,v.y,v.z}; }
static Vector3 Zero(void) { return (Vector3){0,0,0}; }
static BoxState *State(World *w) { return w?(BoxState *)w->physicsState:NULL; }
static void ApplyMassOverride(NativeBody *n);
static int Index(Entity e) { return (int)(e&65535u)-1; }
static Entity ShapeEntity(World *,b3ShapeId);
static b3Quat Rotation(Vector3 degrees) {
    Quaternion q=QuaternionFromMatrix(MatrixRotateXYZ(Vector3Scale(degrees,DEG2RAD)));
    return (b3Quat){{q.x,q.y,q.z},q.w};
}
static Vector3 Angles(b3Quat q) {
    Matrix m=QuaternionToMatrix((Quaternion){q.v.x,q.v.y,q.v.z,q.s});
    float y=asinf(fmaxf(-1,fminf(1,m.m8)));
    float x,z;
    if(fabsf(cosf(y))>0.0001f) {
        x=-atan2f(m.m9,m.m10);
        z=-atan2f(m.m4,m.m0);
    } else {
        x=0;
        z=-atan2f(m.m1,m.m5);
    }
    return Vector3Scale((Vector3){x,y,z},RAD2DEG);
}
bool BoxWorldInit(World *w) {
    BoxState *s=calloc(1,sizeof(*s));
    if(!s) return false;
    b3WorldDef d=b3DefaultWorldDef();
    d.gravity=B(w->gravity);
    d.workerCount=(uint32_t)w->physicsWorkers;
    s->world=b3CreateWorld(&d);
    if(B3_IS_NULL(s->world)) { free(s); return false; }
    s->substeps=4;
    s->gravity=w->gravity;
    w->physicsState=s;
    return true;
}
void BoxWorldDestroy(World *w) {
    BoxState *s=State(w);
    if(s) { b3DestroyWorld(s->world); free(s); w->physicsState=NULL; }
}
void BoxForget(World *w,Entity e) {
    BoxState *s=State(w);
    if(!s || Index(e)<0 || Index(e)>=CAP) return;
    NativeBody *n=&s->bodies[Index(e)];
    if(n->entity!=e) return;
    for(int i=0;i<128;i++) if(s->joints[i].id && (s->joints[i].a==e || s->joints[i].b==e)) {
        if(b3Joint_IsValid(s->joints[i].joint)) b3DestroyJoint(s->joints[i].joint,true);
        s->joints[i]=(NativeJoint){0};
    }
    if(b3Body_IsValid(n->body)) b3DestroyBody(n->body);
    for(int i=0;i<n->extraCount;i++) {
        if(n->extra[i].resourceType==1) b3DestroyMesh((b3MeshData *)n->extra[i].resource);
        else if(n->extra[i].resourceType==2) b3DestroyHeightField((b3HeightFieldData *)n->extra[i].resource);
    }
    *n=(NativeBody){0};
}
static b3ShapeId MakeShape(NativeBody *n,Slot *v) {
    b3ShapeDef d=b3DefaultShapeDef();
    d.baseMaterial.friction=fmaxf(0,v->body.friction);
    d.baseMaterial.restitution=fmaxf(0,fminf(1,v->body.restitution));
    d.filter.categoryBits=v->body.layer;
    d.filter.maskBits=v->body.mask;
    d.isSensor=v->body.trigger;
    d.enableSensorEvents=true;
    d.enableContactEvents=true;
    Vector3 h=Vector3Scale(v->local.scale,0.5f);
    float r=fminf(h.x,h.z);
    float volume=8*h.x*h.y*h.z;
    if(v->body.shape==SE_SPHERE) {
        r=fminf(r,h.y);
        volume=4.0f/3.0f*PI*r*r*r;
    } else if(v->body.shape==SE_CAPSULE) {
        r=fminf(r,h.y);
        volume=PI*r*r*(2*(h.y-r))+4.0f/3.0f*PI*r*r*r;
    } else if(v->body.shape==SE_CYLINDER) {
        volume=0.5f*16*sinf(2*PI/16)*h.x*h.z*2*h.y;
    }
    d.density=v->body.type==BODY_DYNAMIC ? v->body.mass/fmaxf(volume,0.00000001f) : 0;
    if(v->body.shape==SE_SPHERE) {
        b3Sphere sphere={{0,0,0},r};
        return b3CreateSphereShape(n->body,&d,&sphere);
    }
    if(v->body.shape==SE_CAPSULE) {
        float y=h.y-r;
        if(y<0.00001f) {
            b3Sphere sphere={{0,0,0},r};
            return b3CreateSphereShape(n->body,&d,&sphere);
        }
        b3Capsule capsule={{0,-y,0},{0,y,0},r};
        return b3CreateCapsuleShape(n->body,&d,&capsule);
    }
    if(v->body.shape==SE_CYLINDER) {
        enum { SIDES=16 };
        b3Vec3 points[2*SIDES];
        for(int i=0;i<SIDES;i++) {
            float a=2*PI*i/SIDES, x=h.x*cosf(a), z=h.z*sinf(a);
            points[i]=(b3Vec3){x,-h.y,z};
            points[i+SIDES]=(b3Vec3){x,h.y,z};
        }
        b3HullData *hull=b3CreateHull(points,2*SIDES,2*SIDES);
        if(!hull) return b3_nullShapeId;
        b3ShapeId result=b3CreateHullShape(n->body,&d,hull);
        b3DestroyHull(hull);
        return result;
    }
    b3BoxHull box=b3MakeBoxHull(h.x,h.y,h.z);
    return b3CreateHullShape(n->body,&d,&box.base);
}
/* Create lazily so scene loading and prefab spawning can initialize slots first. */
static NativeBody *Ensure(World *w,Entity e) {
    BoxState *s=State(w);
    Slot *v=GetSlot(w,e);
    if(!s || !v || v->body.type==BODY_NONE) return NULL;
    NativeBody *n=&s->bodies[Index(e)];
    if(n->entity && n->entity!=e) BoxForget(w,n->entity);
    if(!n->entity) {
        b3BodyDef d=b3DefaultBodyDef();
        d.type=v->body.type==BODY_DYNAMIC?b3_dynamicBody:
               v->body.type==BODY_KINEMATIC?b3_kinematicBody:b3_staticBody;
        d.position=B(v->local.position);
        d.rotation=Rotation(v->local.rotation);
        d.linearVelocity=B(v->velocity);
        d.angularVelocity=B(v->angular);
        d.isBullet=v->ccd;
        d.enableSleep=true;
        d.userData=(void *)(uintptr_t)e;
        n->body=b3CreateBody(s->world,&d);
        n->entity=e;
        n->last=v->local;
        n->shape=MakeShape(n,v);
        if(B3_IS_NULL(n->shape)) { BoxForget(w,e); return NULL; }
        b3Shape_SetUserData(n->shape,(void *)(uintptr_t)e);
        if(v->massOverride) { n->massOverride=v->targetMass; ApplyMassOverride(n); }
    } else {
        if(memcmp(&n->last.scale,&v->local.scale,sizeof(Vector3))) {
            b3DestroyShape(n->shape,true);
            n->shape=MakeShape(n,v);
            if(B3_IS_NULL(n->shape)) { BoxForget(w,e); return NULL; }
            b3Shape_SetUserData(n->shape,(void *)(uintptr_t)e);
            if(v->massOverride) { n->massOverride=v->targetMass; ApplyMassOverride(n); }
        }
        if(memcmp(&n->last.position,&v->local.position,sizeof(Vector3)) ||
           memcmp(&n->last.rotation,&v->local.rotation,sizeof(Vector3))) {
            b3Body_SetTransform(n->body,B(v->local.position),Rotation(v->local.rotation));
        }
        n->last=v->local;
    }
    return n;
}
static void Sync(World *w) {
    BoxState *s=State(w); if(!s) return;
    if(memcmp(&s->gravity,&w->gravity,sizeof(Vector3))) {
        b3World_SetGravity(s->world,B(w->gravity)); s->gravity=w->gravity;
    }
    for(int i=0;i<CAP;i++) if(w->slots[i].used && w->slots[i].body.type!=BODY_NONE)
        Ensure(w,MakeId(w,i));
}
const char *PhysicsBackendName(void) { return "Box3D 0.1.0"; }
bool PhysicsSupportsExtended(void) { return true; }
PhysicsConfig PhysicsDefaults(void) { return (PhysicsConfig){12,true,0.7f}; }
PhysicsDiagnostics PhysicsGetDiagnostics(World *w) {
    BoxState *s=State(w);
    if(!s) return (PhysicsDiagnostics){0};
    PhysicsDiagnostics d=s->diagnostics;
    d.substeps=s->substeps;
    d.workers=b3World_GetWorkerCount(s->world);
    return d;
}
void PhysicsConfigure(World *w,PhysicsConfig c) {
    if(!w) return;
    c.iterations=(int)fmaxf(1,fminf(64,c.iterations));
    c.sleepSeconds=fmaxf(0.1f,c.sleepSeconds);
    w->config=c;
    BoxState *s=State(w);
    if(s) {
        b3World_EnableSleeping(s->world,c.sleeping);
        s->substeps=(int)fmaxf(1,fminf(16,ceilf(c.iterations/3.0f)));
    }
}
bool PhysicsSetSubsteps(World *w,int count) {
    BoxState *s=State(w);
    if(!s || count<1 || count>16) return false;
    s->substeps=count; return true;
}
int PhysicsGetSubsteps(World *w) { BoxState *s=State(w); return s?s->substeps:0; }
int PhysicsGetWorkerCount(World *w) { BoxState *s=State(w); return s?b3World_GetWorkerCount(s->world):0; }
void PhysicsSetCCD(World *w,Entity e,bool on) {
    Slot *v=GetSlot(w,e); if(!v) return;
    v->ccd=on;
    NativeBody *n=Ensure(w,e); if(n) b3Body_SetBullet(n->body,on);
}
void PhysicsWake(World *w,Entity e) {
    NativeBody *n=Ensure(w,e); if(n && GetSlot(w,e)->body.type==BODY_DYNAMIC) b3Body_SetAwake(n->body,true);
}
bool PhysicsIsSleeping(World *w,Entity e) {
    NativeBody *n=Ensure(w,e);
    return n && GetSlot(w,e)->body.type==BODY_DYNAMIC && !b3Body_IsAwake(n->body);
}
void PhysicsAngularVelocity(World *w,Entity e,Vector3 v) {
    NativeBody *n=Ensure(w,e);
    if(n && GetSlot(w,e)->body.type==BODY_DYNAMIC) {
        b3Body_SetAngularVelocity(n->body,B(v)); GetSlot(w,e)->angular=v;
    }
}
Vector3 PhysicsGetAngularVelocity(World *w,Entity e) {
    NativeBody *n=Ensure(w,e); return n?R(b3Body_GetAngularVelocity(n->body)):Zero();
}
static void Force(World *w,Entity e,Vector3 f) {
    Slot *v=GetSlot(w,e);
    if(v && v->body.type==BODY_DYNAMIC) v->force=Vector3Add(v->force,f);
}
static void Torque(World *w,Entity e,Vector3 f) {
    Slot *v=GetSlot(w,e);
    if(v && v->body.type==BODY_DYNAMIC) v->torque=Vector3Add(v->torque,f);
}
static void Impulse(World *w,Entity e,Vector3 f) {
    NativeBody *n=Ensure(w,e); Slot *v=GetSlot(w,e);
    if(n && v && v->body.type==BODY_DYNAMIC) {
        b3Body_ApplyLinearImpulseToCenter(n->body,B(f),true);
        v->velocity=R(b3Body_GetLinearVelocity(n->body));
    }
}
static void Velocity(World *w,Entity e,Vector3 velocity) {
    NativeBody *n=Ensure(w,e); Slot *v=GetSlot(w,e);
    if(v) v->velocity=velocity;
    if(n && v->body.type!=BODY_STATIC) b3Body_SetLinearVelocity(n->body,B(velocity));
}
static Vector3 GetVelocity(World *w,Entity e) {
    NativeBody *n=Ensure(w,e);
    return n?R(b3Body_GetLinearVelocity(n->body)):Zero();
}
static bool Raycast(World *w,Vector3 p,Vector3 d,float max,uint32_t mask,RayHit *out) {
    BoxState *s=State(w);
    if(!s || max<=0 || Vector3LengthSqr(d)<0.00000001f) return false;
    Sync(w);
    b3QueryFilter f=b3DefaultQueryFilter();
    f.categoryBits=UINT64_MAX;
    f.maskBits=mask;
    b3RayResult hit=b3World_CastRayClosest(s->world,B(p),B(Vector3Scale(Vector3Normalize(d),max)),f);
    if(!hit.hit || !b3Shape_IsValid(hit.shapeId)) return false;
    Entity e=(Entity)(uintptr_t)b3Shape_GetUserData(hit.shapeId);
    if(!GetSlot(w,e)) return false;
    if(out) *out=(RayHit){e,R(hit.point),R(hit.normal),hit.fraction*max};
    return true;
}
const PhysicsModule physics={Force,Impulse,Torque,Velocity,GetVelocity,Raycast};

static JointID SaveJoint(World *,int,b3JointId,PhysicsJointInfo);
JointID PhysicsDistanceJoint(World *w,Entity a,Entity b,Vector3 pa,Vector3 pb,float length,float stiffness,float damping) {
    BoxState *s=State(w);
    NativeBody *na=Ensure(w,a),*nb=Ensure(w,b);
    if(!s || !na || !nb || a==b || !isfinite(length) || !isfinite(stiffness) ||
       !isfinite(damping) || length<=0 || stiffness<0 || damping<0 ||
       (GetSlot(w,a)->body.type==BODY_STATIC && GetSlot(w,b)->body.type==BODY_STATIC)) return 0;
    for(int i=0;i<128;i++) if(!s->joints[i].id) {
        b3DistanceJointDef d=b3DefaultDistanceJointDef();
        d.base.bodyIdA=na->body; d.base.bodyIdB=nb->body;
        d.base.localFrameA.p=b3Body_GetLocalPoint(na->body,B(pa));
        d.base.localFrameB.p=b3Body_GetLocalPoint(nb->body,B(pb));
        d.length=length;
        d.enableSpring=stiffness>0;
        if(d.enableSpring) {
            float inv= b3Body_GetInverseMass(na->body)+b3Body_GetInverseMass(nb->body);
            float mass=inv>0?1/inv:1;
            d.hertz=sqrtf(stiffness/mass)/(2*PI);
            d.dampingRatio=damping/(2*sqrtf(stiffness*mass));
        }
        b3JointId joint=b3CreateDistanceJoint(s->world,&d);
        if(B3_IS_NULL(joint)) return 0;
        PhysicsJointInfo info={0}; info.type=PHYSICS_JOINT_DISTANCE; info.a=a; info.b=b;
        info.anchorA=pa; info.anchorB=pb; info.length=length; info.stiffness=stiffness; info.damping=damping;
        return SaveJoint(w,i,joint,info);
    }
    return 0;
}
void PhysicsRemoveJoint(World *w,JointID id) {
    BoxState *s=State(w); if(!s || !id) return;
    for(int i=0;i<128;i++) if(s->joints[i].id==id) {
        if(b3Joint_IsValid(s->joints[i].joint)) b3DestroyJoint(s->joints[i].joint,true);
        s->joints[i]=(NativeJoint){0}; return;
    }
}
static bool JointFrames(World *w,Entity a,Entity b,Vector3 anchor,Vector3 axis,
                        bool slider,b3JointDef *d) {
    NativeBody *na=Ensure(w,a),*nb=Ensure(w,b);
    if(!na || !nb || a==b || Vector3LengthSqr(axis)<0.000001f) return false;
    if(GetSlot(w,a)->body.type==BODY_STATIC && GetSlot(w,b)->body.type==BODY_STATIC) return false;
    Quaternion q=QuaternionFromVector3ToVector3(slider?(Vector3){1,0,0}:(Vector3){0,0,1},Vector3Normalize(axis));
    b3Quat worldQ=(b3Quat){{q.x,q.y,q.z},q.w};
    d->bodyIdA=na->body; d->bodyIdB=nb->body;
    d->localFrameA.p=b3Body_GetLocalPoint(na->body,B(anchor));
    d->localFrameB.p=b3Body_GetLocalPoint(nb->body,B(anchor));
    d->localFrameA.q=b3InvMulQuat(b3Body_GetRotation(na->body),worldQ);
    d->localFrameB.q=b3InvMulQuat(b3Body_GetRotation(nb->body),worldQ);
    return true;
}
static int FreeJoint(BoxState *s) {
    if(!s) return -1;
    for(int i=0;i<128;i++) if(!s->joints[i].id) return i;
    return -1;
}
static JointID SaveJoint(World *w,int i,b3JointId joint,PhysicsJointInfo info) {
    if(i<0 || B3_IS_NULL(joint)) return 0;
    JointID id=w->nextJoint++; if(!id) id=w->nextJoint++;
    info.id=id;
    State(w)->joints[i]=(NativeJoint){joint,id,info.a,info.b,info};
    return id;
}
static bool ValidDrive(JointDrive d) {
    return isfinite(d.lower) && isfinite(d.upper) && isfinite(d.motorSpeed) &&
           isfinite(d.maxMotorForce) && d.maxMotorForce>=0 && (!d.limitEnabled || d.lower<=d.upper);
}
JointID PhysicsHingeJoint(World *w,Entity a,Entity b,Vector3 p,Vector3 axis,JointDrive drive) {
    BoxState *s=State(w); int i=FreeJoint(s);
    b3RevoluteJointDef d=b3DefaultRevoluteJointDef();
    if(i<0 || !ValidDrive(drive) || !JointFrames(w,a,b,p,axis,false,&d.base)) return 0;
    d.enableLimit=drive.limitEnabled; d.lowerAngle=drive.lower; d.upperAngle=drive.upper;
    d.enableMotor=drive.motorEnabled; d.motorSpeed=drive.motorSpeed; d.maxMotorTorque=drive.maxMotorForce;
    PhysicsJointInfo info={0}; info.type=PHYSICS_JOINT_HINGE; info.a=a; info.b=b; info.anchorA=p; info.anchorB=p;
    info.axis=Vector3Normalize(axis); info.limitEnabled=drive.limitEnabled; info.motorEnabled=drive.motorEnabled;
    info.lower=drive.lower; info.upper=drive.upper; info.motorSpeed=drive.motorSpeed; info.maxMotorForce=drive.maxMotorForce;
    return SaveJoint(w,i,b3CreateRevoluteJoint(s->world,&d),info);
}
JointID PhysicsSliderJoint(World *w,Entity a,Entity b,Vector3 p,Vector3 axis,JointDrive drive) {
    BoxState *s=State(w); int i=FreeJoint(s);
    b3PrismaticJointDef d=b3DefaultPrismaticJointDef();
    if(i<0 || !ValidDrive(drive) || !JointFrames(w,a,b,p,axis,true,&d.base)) return 0;
    d.enableLimit=drive.limitEnabled; d.lowerTranslation=drive.lower; d.upperTranslation=drive.upper;
    d.enableMotor=drive.motorEnabled; d.motorSpeed=drive.motorSpeed; d.maxMotorForce=drive.maxMotorForce;
    PhysicsJointInfo info={0}; info.type=PHYSICS_JOINT_SLIDER; info.a=a; info.b=b; info.anchorA=p; info.anchorB=p;
    info.axis=Vector3Normalize(axis); info.limitEnabled=drive.limitEnabled; info.motorEnabled=drive.motorEnabled;
    info.lower=drive.lower; info.upper=drive.upper; info.motorSpeed=drive.motorSpeed; info.maxMotorForce=drive.maxMotorForce;
    return SaveJoint(w,i,b3CreatePrismaticJoint(s->world,&d),info);
}
JointID PhysicsFixedJoint(World *w,Entity a,Entity b,Vector3 p) {
    BoxState *s=State(w); int i=FreeJoint(s);
    b3WeldJointDef d=b3DefaultWeldJointDef();
    if(i<0 || !JointFrames(w,a,b,p,(Vector3){0,0,1},false,&d.base)) return 0;
    PhysicsJointInfo info={0}; info.type=PHYSICS_JOINT_FIXED; info.a=a; info.b=b; info.anchorA=p; info.anchorB=p; info.axis=(Vector3){0,0,1};
    return SaveJoint(w,i,b3CreateWeldJoint(s->world,&d),info);
}
int PhysicsGetJointCount(World *w) {
    BoxState *s=State(w); int count=0;
    if(s) for(int i=0;i<128;i++) if(s->joints[i].id&&b3Joint_IsValid(s->joints[i].joint)) count++;
    return count;
}
bool PhysicsGetJoint(World *w,int index,PhysicsJointInfo *out) {
    BoxState *s=State(w); if(!s||!out||index<0) return false;
    for(int i=0;i<128;i++) if(s->joints[i].id&&b3Joint_IsValid(s->joints[i].joint)) {
        if(index--==0) {
            NativeJoint *n=&s->joints[i]; *out=n->info;
            b3BodyId a=b3Joint_GetBodyA(n->joint),b=b3Joint_GetBodyB(n->joint);
            b3Transform fa=b3Joint_GetLocalFrameA(n->joint),fb=b3Joint_GetLocalFrameB(n->joint);
            out->anchorA=R(b3Body_GetWorldPoint(a,fa.p)); out->anchorB=R(b3Body_GetWorldPoint(b,fb.p));
            if(out->type==PHYSICS_JOINT_HINGE||out->type==PHYSICS_JOINT_SLIDER) {
                b3Vec3 base=out->type==PHYSICS_JOINT_SLIDER?(b3Vec3){1,0,0}:(b3Vec3){0,0,1};
                b3Quat q=b3MulQuat(b3Body_GetRotation(a),fa.q); out->axis=R(b3RotateVector(q,base));
            }
            return true;
        }
    }
    return false;
}
JointID PhysicsAddJointInfo(World *w,const PhysicsJointInfo *j) {
    if(!w||!j||!GetSlot(w,j->a)||!GetSlot(w,j->b)) return 0;
    switch(j->type) {
        case PHYSICS_JOINT_DISTANCE: return PhysicsDistanceJoint(w,j->a,j->b,j->anchorA,j->anchorB,j->length,j->stiffness,j->damping);
        case PHYSICS_JOINT_HINGE: return PhysicsHingeJoint(w,j->a,j->b,j->anchorA,j->axis,(JointDrive){j->limitEnabled,j->motorEnabled,j->lower,j->upper,j->motorSpeed,j->maxMotorForce});
        case PHYSICS_JOINT_SLIDER: return PhysicsSliderJoint(w,j->a,j->b,j->anchorA,j->axis,(JointDrive){j->limitEnabled,j->motorEnabled,j->lower,j->upper,j->motorSpeed,j->maxMotorForce});
        case PHYSICS_JOINT_FIXED: return PhysicsFixedJoint(w,j->a,j->b,j->anchorA);
    }
    return 0;
}
typedef struct { World *world; Entity *out; int count,capacity; } OverlapContext;
static bool OverlapResult(b3ShapeId shape,void *context) {
    OverlapContext *c=context;
    Entity e=ShapeEntity(c->world,shape);
    if(e && c->count<c->capacity) c->out[c->count++]=e;
    return c->count<c->capacity;
}
int PhysicsOverlapSphere(World *w,Vector3 p,float radius,uint32_t mask,Entity *out,int cap) {
    BoxState *s=State(w);
    if(!s || !out || cap<=0 || !isfinite(radius) || radius<=0) return 0;
    Sync(w);
    b3Vec3 point={0,0,0};
    b3ShapeProxy proxy={&point,1,radius};
    b3QueryFilter filter=b3DefaultQueryFilter();
    filter.categoryBits=UINT64_MAX; filter.maskBits=mask;
    OverlapContext context={w,out,0,cap};
    b3World_OverlapShape(s->world,B(p),&proxy,filter,OverlapResult,&context);
    return context.count;
}
typedef struct { World *world; Entity *out; int count,capacity; bool triggers; } QueryContext;
static bool QueryOverlap(b3ShapeId shape,void *context) {
    QueryContext *q=context;
    if(!q->triggers && b3Shape_IsSensor(shape)) return true;
    Entity e=ShapeEntity(q->world,shape);
    if(e && q->count<q->capacity) q->out[q->count++]=e;
    return q->count<q->capacity;
}
static int OverlapProxy(World *w,Vector3 center,b3ShapeProxy *proxy,PhysicsQueryFilter qf,Entity *out,int cap) {
    BoxState *s=State(w); if(!s || !proxy || !out || cap<=0) return 0;
    Sync(w);
    b3QueryFilter filter=b3DefaultQueryFilter();
    filter.categoryBits=UINT64_MAX; filter.maskBits=qf.layerMask;
    QueryContext context={w,out,0,cap,qf.includeTriggers};
    b3World_OverlapShape(s->world,B(center),proxy,filter,QueryOverlap,&context);
    return context.count;
}
int PhysicsOverlapSphereFiltered(World *w,Vector3 p,float radius,PhysicsQueryFilter qf,Entity *out,int cap) {
    if(!isfinite(radius) || radius<=0) return 0;
    b3Vec3 point={0}; b3ShapeProxy proxy={&point,1,radius};
    return OverlapProxy(w,p,&proxy,qf,out,cap);
}
int PhysicsOverlapBox(World *w,Vector3 p,Vector3 h,Vector3 rotation,PhysicsQueryFilter qf,Entity *out,int cap) {
    if(!isfinite(h.x)||!isfinite(h.y)||!isfinite(h.z)||h.x<=0||h.y<=0||h.z<=0) return 0;
    Matrix m=MatrixRotateXYZ(Vector3Scale(rotation,DEG2RAD));
    b3Vec3 points[8];
    for(int i=0;i<8;i++) {
        Vector3 v={(i&1)?h.x:-h.x,(i&2)?h.y:-h.y,(i&4)?h.z:-h.z};
        points[i]=B(Vector3Transform(v,m));
    }
    b3ShapeProxy proxy={points,8,0};
    return OverlapProxy(w,p,&proxy,qf,out,cap);
}
int PhysicsOverlapCapsule(World *w,Vector3 p,float radius,float halfSegment,Vector3 axis,PhysicsQueryFilter qf,Entity *out,int cap) {
    if(!isfinite(radius)||!isfinite(halfSegment)||radius<=0||halfSegment<0||Vector3LengthSqr(axis)<0.00001f) return 0;
    Vector3 direction=Vector3Scale(Vector3Normalize(axis),halfSegment);
    b3Vec3 points[2]={B(Vector3Negate(direction)),B(direction)};
    b3ShapeProxy proxy={points,2,radius};
    return OverlapProxy(w,p,&proxy,qf,out,cap);
}
typedef struct { World *world; RayHit hit; float length; bool found,includeTriggers; Entity ignoreEntity; } CastContext;
static float CastResult(b3ShapeId shape,b3Pos point,b3Vec3 normal,float fraction,uint64_t material,
                        int triangle,int child,void *context) {
    (void)material; (void)triangle; (void)child;
    CastContext *c=context;
    Entity e=ShapeEntity(c->world,shape);
    if(!e||e==c->ignoreEntity) return -1;
    if(!c->includeTriggers && b3Shape_IsSensor(shape)) return -1;
    c->hit=(RayHit){e,R(point),R(normal),fraction*c->length};
    c->found=true;
    return fraction;
}
bool PhysicsCastSphere(World *w,Vector3 p,float radius,Vector3 translation,uint32_t mask,RayHit *out) {
    BoxState *s=State(w); float length=Vector3Length(translation);
    if(!s || !isfinite(radius) || radius<=0 || !isfinite(length) || length<0.00001f) return false;
    Sync(w);
    b3Vec3 point={0,0,0};
    b3ShapeProxy proxy={&point,1,radius};
    b3QueryFilter filter=b3DefaultQueryFilter();
    filter.categoryBits=UINT64_MAX; filter.maskBits=mask;
    CastContext context={w,{0},length,false,true,0};
    b3World_CastShape(s->world,B(p),&proxy,B(translation),filter,CastResult,&context);
    if(context.found && out) *out=context.hit;
    return context.found;
}
static bool CastProxy(World *w,Vector3 p,b3ShapeProxy *proxy,Vector3 translation,PhysicsQueryFilter qf,RayHit *out) {
    BoxState *s=State(w); float length=Vector3Length(translation);
    if(!s || !proxy || !isfinite(length) || length<0.00001f) return false;
    Sync(w);
    b3QueryFilter filter=b3DefaultQueryFilter();
    filter.categoryBits=UINT64_MAX; filter.maskBits=qf.layerMask;
    CastContext context={w,{0},length,false,qf.includeTriggers,qf.ignoreEntity};
    b3World_CastShape(s->world,B(p),proxy,B(translation),filter,CastResult,&context);
    if(context.found && out) *out=context.hit;
    return context.found;
}
bool PhysicsCastSphereFiltered(World *w,Vector3 center,float radius,Vector3 translation,PhysicsQueryFilter qf,RayHit *out) {
    if(!isfinite(radius)||radius<=0) return false;
    b3Vec3 point={0,0,0}; b3ShapeProxy proxy={&point,1,radius};
    return CastProxy(w,center,&proxy,translation,qf,out);
}
bool PhysicsCastBox(World *w,Vector3 p,Vector3 h,Vector3 rotation,Vector3 d,PhysicsQueryFilter qf,RayHit *out) {
    if(h.x<=0||h.y<=0||h.z<=0) return false;
    Matrix m=MatrixRotateXYZ(Vector3Scale(rotation,DEG2RAD)); b3Vec3 points[8];
    for(int i=0;i<8;i++) points[i]=B(Vector3Transform((Vector3){(i&1)?h.x:-h.x,(i&2)?h.y:-h.y,(i&4)?h.z:-h.z},m));
    b3ShapeProxy proxy={points,8,0}; return CastProxy(w,p,&proxy,d,qf,out);
}
bool PhysicsCastCapsule(World *w,Vector3 p,float radius,float halfSegment,Vector3 axis,Vector3 d,PhysicsQueryFilter qf,RayHit *out) {
    if(radius<=0||halfSegment<0||Vector3LengthSqr(axis)<0.00001f) return false;
    Vector3 v=Vector3Scale(Vector3Normalize(axis),halfSegment);
    b3Vec3 points[2]={B(Vector3Negate(v)),B(v)}; b3ShapeProxy proxy={points,2,radius};
    return CastProxy(w,p,&proxy,d,qf,out);
}
bool PhysicsAddConvexHull(World *w,Entity e,const Vector3 *vertices,int count,Vector3 offset) {
    return PhysicsAddConvexCollider(w,e,vertices,count,offset,Zero())!=0;
}
static float ColliderDensity(const Slot *v) {
    if(!v || v->body.type!=BODY_DYNAMIC) return 0;
    Vector3 h=Vector3Scale(v->local.scale,0.5f);
    float volume=8.0f*h.x*h.y*h.z;
    if(v->body.shape==SE_SPHERE) { float r=fminf(h.x,fminf(h.y,h.z)); volume=4.0f/3.0f*PI*r*r*r; }
    else if(v->body.shape==SE_CAPSULE) { float r=fminf(h.x,fminf(h.y,h.z)); volume=PI*r*r*fmaxf(0,2*h.y-2*r)+4.0f/3.0f*PI*r*r*r; }
    else if(v->body.shape==SE_CYLINDER) volume=0.5f*16*sinf(2*PI/16)*h.x*h.z*2*h.y;
    return v->body.mass/fmaxf(volume,0.00000001f);
}
static b3ShapeDef ColliderDef(const Slot *v,const PhysicsColliderInfo *info) {
    b3ShapeDef d=b3DefaultShapeDef();
    bool custom=info&&info->materialOverride;
    d.baseMaterial.friction=fmaxf(0,custom?info->friction:v->body.friction);
    d.baseMaterial.restitution=fmaxf(0,fminf(1,custom?info->restitution:v->body.restitution));
    d.filter.categoryBits=custom?info->layer:v->body.layer; d.filter.maskBits=custom?info->mask:v->body.mask;
    d.isSensor=custom?info->trigger:v->body.trigger; d.enableSensorEvents=true; d.enableContactEvents=true;
    d.density=info&&info->densityOverride?info->density:ColliderDensity(v);
    return d;
}
static void ApplyMassOverride(NativeBody *n) {
    if(!n||n->massOverride<=0||!b3Body_IsValid(n->body)) return;
    b3MassData m=b3Body_GetMassData(n->body);
    float ratio=n->massOverride/fmaxf(m.mass,0.000001f);
    m.mass=n->massOverride;
    m.inertia.cx=b3MulSV(ratio,m.inertia.cx); m.inertia.cy=b3MulSV(ratio,m.inertia.cy); m.inertia.cz=b3MulSV(ratio,m.inertia.cz);
    b3Body_SetMassData(n->body,m);
}
static ColliderID SaveCollider(World *w,Entity e,NativeBody *n,b3ShapeId shape,PhysicsColliderInfo info) {
    BoxState *s=State(w);
    if(B3_IS_NULL(shape) || n->extraCount>=8) { if(!B3_IS_NULL(shape)) b3DestroyShape(shape,true); return 0; }
    ColliderID id=++s->nextCollider; if(!id) id=++s->nextCollider;
    b3Shape_SetUserData(shape,(void *)(uintptr_t)e);
    info.id=id;
    n->extra[n->extraCount++]=(NativeCollider){shape,info,NULL,0};
    ApplyMassOverride(n);
    return id;
}
static bool FiniteVector(Vector3 v) { return isfinite(v.x)&&isfinite(v.y)&&isfinite(v.z); }
static ColliderID AddColliderInfo(World *w,Entity e,const PhysicsColliderInfo *input) {
    if(!input) return 0;
    PhysicsColliderInfo info=*input;
    Slot *v=GetSlot(w,e); NativeBody *n=v?Ensure(w,e):NULL;
    if(!v||!n||n->extraCount>=8||!FiniteVector(info.localOffset)||!FiniteVector(info.localRotation)) return 0;
    if(info.materialOverride&&(!isfinite(info.friction)||info.friction<0||!isfinite(info.restitution)||info.restitution<0||info.restitution>1)) return 0;
    if(info.densityOverride&&(!isfinite(info.density)||info.density<0)) return 0;
    b3ShapeDef d=ColliderDef(v,&info); b3ShapeId shape=b3_nullShapeId;
    if(info.type==PHYSICS_COLLIDER_BOX) {
        Vector3 h=info.halfExtents;
        if(!FiniteVector(h)||h.x<=0||h.y<=0||h.z<=0) return 0;
        Matrix m=MatrixRotateXYZ(Vector3Scale(info.localRotation,DEG2RAD)); b3Vec3 points[8];
        for(int i=0;i<8;i++) { Vector3 p={(i&1)?h.x:-h.x,(i&2)?h.y:-h.y,(i&4)?h.z:-h.z}; points[i]=B(Vector3Add(Vector3Transform(p,m),info.localOffset)); }
        b3HullData *hull=b3CreateHull(points,8,8); if(!hull) return 0;
        shape=b3CreateHullShape(n->body,&d,hull); b3DestroyHull(hull);
    } else if(info.type==PHYSICS_COLLIDER_SPHERE) {
        if(!isfinite(info.radius)||info.radius<=0) return 0;
        b3Sphere sphere={B(info.localOffset),info.radius}; shape=b3CreateSphereShape(n->body,&d,&sphere);
    } else if(info.type==PHYSICS_COLLIDER_CAPSULE) {
        if(!isfinite(info.radius)||info.radius<=0||!isfinite(info.halfSegment)||info.halfSegment<0) return 0;
        Matrix m=MatrixRotateXYZ(Vector3Scale(info.localRotation,DEG2RAD));
        Vector3 a=Vector3Add(info.localOffset,Vector3Transform((Vector3){0,-info.halfSegment,0},m));
        Vector3 b=Vector3Add(info.localOffset,Vector3Transform((Vector3){0,info.halfSegment,0},m));
        b3Capsule capsule={B(a),B(b),info.radius}; shape=b3CreateCapsuleShape(n->body,&d,&capsule);
    } else if(info.type==PHYSICS_COLLIDER_CONVEX) {
        if(info.vertexCount<4||info.vertexCount>64) return 0;
        Matrix m=MatrixRotateXYZ(Vector3Scale(info.localRotation,DEG2RAD)); b3Vec3 points[64];
        for(int i=0;i<info.vertexCount;i++) {
            if(!FiniteVector(info.vertices[i])) return 0;
            points[i]=B(Vector3Add(Vector3Transform(info.vertices[i],m),info.localOffset));
        }
        b3HullData *hull=b3CreateHull(points,info.vertexCount,info.vertexCount); if(!hull) return 0;
        shape=b3CreateHullShape(n->body,&d,hull); b3DestroyHull(hull);
    } else return 0;
    return SaveCollider(w,e,n,shape,info);
}
ColliderID PhysicsAddBoxCollider(World *w,Entity e,Vector3 h,Vector3 offset,Vector3 rotation) {
    PhysicsColliderInfo i={0}; i.type=PHYSICS_COLLIDER_BOX; i.halfExtents=h; i.localOffset=offset; i.localRotation=rotation;
    return AddColliderInfo(w,e,&i);
}
ColliderID PhysicsAddSphereCollider(World *w,Entity e,float radius,Vector3 offset) {
    PhysicsColliderInfo i={0}; i.type=PHYSICS_COLLIDER_SPHERE; i.radius=radius; i.localOffset=offset;
    return AddColliderInfo(w,e,&i);
}
ColliderID PhysicsAddCapsuleCollider(World *w,Entity e,float radius,float halfSegment,Vector3 offset,Vector3 rotation) {
    PhysicsColliderInfo i={0}; i.type=PHYSICS_COLLIDER_CAPSULE; i.radius=radius; i.halfSegment=halfSegment; i.localOffset=offset; i.localRotation=rotation;
    return AddColliderInfo(w,e,&i);
}
ColliderID PhysicsAddConvexCollider(World *w,Entity e,const Vector3 *vertices,int count,Vector3 offset,Vector3 rotation) {
    if(!vertices||count<4||count>64) return 0;
    PhysicsColliderInfo i={0}; i.type=PHYSICS_COLLIDER_CONVEX; i.localOffset=offset; i.localRotation=rotation; i.vertexCount=count;
    memcpy(i.vertices,vertices,(size_t)count*sizeof(Vector3)); return AddColliderInfo(w,e,&i);
}
bool PhysicsRemoveCollider(World *w,Entity e,ColliderID id) {
    Slot *v=GetSlot(w,e); BoxState *s=State(w); NativeBody *n=(v&&s)?&s->bodies[Index(e)]:NULL;
    if(!n||n->entity!=e||!id) return false;
    for(int i=0;i<n->extraCount;i++) if(n->extra[i].info.id==id) {
        if(b3Shape_IsValid(n->extra[i].shape)) b3DestroyShape(n->extra[i].shape,true);
        if(n->extra[i].resourceType==1) b3DestroyMesh((b3MeshData *)n->extra[i].resource);
        else if(n->extra[i].resourceType==2) b3DestroyHeightField((b3HeightFieldData *)n->extra[i].resource);
        for(int j=i+1;j<n->extraCount;j++) n->extra[j-1]=n->extra[j];
        n->extra[--n->extraCount]=(NativeCollider){0}; ApplyMassOverride(n); return true;
    }
    return false;
}
bool PhysicsSetMass(World *w,Entity e,float mass) {
    Slot *v=GetSlot(w,e); NativeBody *n=Ensure(w,e);
    if(!v||!n||v->body.type!=BODY_DYNAMIC||!isfinite(mass)||mass<=0) return false;
    n->massOverride=mass; v->massOverride=true; v->targetMass=mass; ApplyMassOverride(n); return true;
}
float PhysicsGetMass(World *w,Entity e) {
    Slot *v=GetSlot(w,e); NativeBody *n=v?Ensure(w,e):NULL;
    return n&&v->body.type==BODY_DYNAMIC?b3Body_GetMassData(n->body).mass:0;
}
bool PhysicsIsKinematic(World *w,Entity e) { Slot *v=GetSlot(w,e); return v&&v->body.type==BODY_KINEMATIC; }
int PhysicsGetCompoundColliderCount(World *w,Entity e) {
    Slot *v=GetSlot(w,e); BoxState *s=State(w);
    if(!v||!s) return 0;
    NativeBody *n=&s->bodies[Index(e)]; return n->entity==e?n->extraCount:0;
}
bool PhysicsGetCompoundCollider(World *w,Entity e,int index,PhysicsColliderInfo *out) {
    if(!out||index<0||index>=PhysicsGetCompoundColliderCount(w,e)) return false;
    BoxState *s=State(w); NativeBody *n=&s->bodies[Index(e)];
    if(n->extra[index].resourceType) return false;
    *out=n->extra[index].info; return true;
}
ColliderID PhysicsAddColliderInfo(World *w,Entity e,const PhysicsColliderInfo *info) {
    return AddColliderInfo(w,e,info);
}
ColliderID PhysicsAddTriangleMeshCollider(World *w,Entity e,const Vector3 *vertices,int vertexCount,
                                          const uint32_t *indices,int indexCount,Vector3 scale) {
    Slot *v=GetSlot(w,e); NativeBody *n=v?Ensure(w,e):NULL;
    if(!v||!n||v->body.type!=BODY_STATIC||!vertices||!indices||vertexCount<3||vertexCount>1000000||
       indexCount<3||indexCount%3||indexCount/3>1000000||n->extraCount>=8||
       !isfinite(scale.x)||!isfinite(scale.y)||!isfinite(scale.z)||fabsf(scale.x)<0.0001f||fabsf(scale.y)<0.0001f||fabsf(scale.z)<0.0001f) return 0;
    b3Vec3 *points=malloc((size_t)vertexCount*sizeof(*points));
    int32_t *triangles=malloc((size_t)indexCount*sizeof(*triangles));
    if(!points||!triangles) { free(points); free(triangles); return 0; }
    for(int i=0;i<vertexCount;i++) {
        if(!isfinite(vertices[i].x)||!isfinite(vertices[i].y)||!isfinite(vertices[i].z)) { free(points); free(triangles); return 0; }
        points[i]=B(vertices[i]);
    }
    for(int i=0;i<indexCount;i++) {
        if(indices[i]>=(uint32_t)vertexCount) { free(points); free(triangles); return 0; }
        triangles[i]=(int32_t)indices[i];
    }
    b3MeshDef meshDef={0}; meshDef.vertices=points; meshDef.indices=triangles;
    meshDef.vertexCount=vertexCount; meshDef.triangleCount=indexCount/3;
    meshDef.weldVertices=true; meshDef.weldTolerance=0.001f; meshDef.identifyEdges=true;
    b3MeshData *mesh=b3CreateMesh(&meshDef,NULL,0);
    free(points); free(triangles);
    if(!mesh) return 0;
    b3ShapeDef d=ColliderDef(v,NULL); b3ShapeId shape=b3CreateMeshShape(n->body,&d,mesh,B(scale));
    PhysicsColliderInfo info={0};
    ColliderID id=SaveCollider(w,e,n,shape,info);
    if(!id) { b3DestroyMesh(mesh); return 0; }
    n->extra[n->extraCount-1].resource=mesh; n->extra[n->extraCount-1].resourceType=1;
    return id;
}
ColliderID PhysicsAddHeightFieldCollider(World *w,Entity e,const float *heights,int rows,int columns,Vector3 scale) {
    Slot *v=GetSlot(w,e); NativeBody *n=v?Ensure(w,e):NULL;
    if(!v||!n||v->body.type!=BODY_STATIC||!heights||rows<2||columns<2||rows>4096||columns>4096||n->extraCount>=8||
       !isfinite(scale.x)||!isfinite(scale.y)||!isfinite(scale.z)||scale.x<=0||scale.y<=0||scale.z<=0) return 0;
    size_t samples=(size_t)rows*(size_t)columns;
    if(samples>16000000u) return 0;
    float lo=heights[0],hi=heights[0];
    if(!isfinite(lo)) return 0;
    for(size_t i=1;i<samples;i++) { if(!isfinite(heights[i])) return 0; lo=fminf(lo,heights[i]); hi=fmaxf(hi,heights[i]); }
    if(hi-lo<0.00001f) { lo-=0.0001f; hi+=0.0001f; }
    b3HeightFieldDef hf={0}; hf.heights=(float *)heights; hf.countX=columns; hf.countZ=rows;
    hf.scale=B(scale); hf.globalMinimumHeight=lo; hf.globalMaximumHeight=hi;
    b3HeightFieldData *data=b3CreateHeightField(&hf);
    if(!data) return 0;
    b3ShapeDef d=ColliderDef(v,NULL); b3ShapeId shape=b3CreateHeightFieldShape(n->body,&d,data);
    PhysicsColliderInfo info={0}; ColliderID id=SaveCollider(w,e,n,shape,info);
    if(!id) { b3DestroyHeightField(data); return 0; }
    n->extra[n->extraCount-1].resource=data; n->extra[n->extraCount-1].resourceType=2;
    return id;
}
typedef struct { World *world; b3CollisionPlane *planes; int count,capacity; Entity self,support; float supportY; b3Vec3 supportPoint; } CharacterPlaneSet;
static bool CharacterPlanes(b3ShapeId shape,const b3PlaneResult *result,int count,void *context) {
    CharacterPlaneSet *set=context;
    Entity other=ShapeEntity(set->world,shape);
    if(other==set->self) return true;
    for(int i=0;i<count;i++) {
        if(set->count>=set->capacity) return false;
        b3Plane p=result[i].plane;
        if(p.normal.y>set->supportY && other) { set->supportY=p.normal.y; set->support=other; set->supportPoint=result[i].point; }
        bool duplicate=false;
        for(int j=0;j<set->count;j++) if(b3Dot(p.normal,set->planes[j].plane.normal)>0.999f &&
            fabsf(p.offset-set->planes[j].plane.offset)<0.002f) { duplicate=true; break; }
        if(duplicate) continue;
        set->planes[set->count++]=(b3CollisionPlane){p,FLT_MAX,0.0f,true};
    }
    return true;
}
bool BoxCharacterMove(World *w,Entity e,Vector3 delta,Vector3 *outDelta,Vector3 *groundNormal) {
    BoxState *s=State(w); Slot *v=GetSlot(w,e);
    if(!s || !v || !v->hasCharacter || !outDelta || !groundNormal) return false;
    Sync(w);
    float radius=fminf(v->character.radius,v->character.height*0.5f);
    float segment=fmaxf(0,v->character.height*0.5f-radius);
    b3Capsule capsule={{0,-segment,0},{0,segment,0},radius};
    b3QueryFilter filter=b3DefaultQueryFilter();
    filter.categoryBits=v->body.layer; filter.maskBits=v->body.mask;
    b3CollisionPlane planes[64]={0};
    CharacterPlaneSet set={w,planes,0,64,e,0,-1,{0,0,0}};
    b3World_CollideMover(s->world,B(v->local.position),&capsule,filter,CharacterPlanes,&set);
    b3PlaneSolverResult solved=b3SolvePlanes(B(delta),planes,set.count);
    *outDelta=R(solved.delta);
    *groundNormal=Zero();
    float slope=v->character.maxSlopeDegrees>0?v->character.maxSlopeDegrees:50.0f;
    float minY=cosf(slope*DEG2RAD);
    for(int i=0;i<set.count;i++) if(planes[i].plane.normal.y>=minY) {
        *groundNormal=R(planes[i].plane.normal); break;
    }
    return true;
}
bool BoxCharacterGrounded(World *w,Entity e) {
    Entity support=0; Vector3 velocity={0};
    return BoxCharacterSupport(w,e,&support,&velocity);
}
bool BoxCharacterSupport(World *w,Entity e,Entity *support,Vector3 *velocity) {
    BoxState *s=State(w); Slot *v=GetSlot(w,e);
    if(!s || !v || !v->hasCharacter) return false;
    Sync(w);
    float radius=fminf(v->character.radius,v->character.height*0.5f);
    float segment=fmaxf(0,v->character.height*0.5f-radius);
    b3Capsule capsule={{0,-segment,0},{0,segment,0},radius};
    b3QueryFilter filter=b3DefaultQueryFilter();
    filter.categoryBits=v->body.layer; filter.maskBits=v->body.mask;
    float slope=v->character.maxSlopeDegrees>0?v->character.maxSlopeDegrees:50.0f;
    float minY=cosf(slope*DEG2RAD);
    b3CollisionPlane planes[64]={0}; CharacterPlaneSet set={w,planes,0,64,e,0,-1,{0,0,0}};
    Vector3 probe=Vector3Add(v->local.position,(Vector3){0,-0.06f,0});
    b3World_CollideMover(s->world,B(probe),&capsule,filter,CharacterPlanes,&set);
    bool grounded=false;
    for(int i=0;i<set.count;i++) if(planes[i].plane.normal.y>=minY) grounded=true;
    if(grounded&&set.support) {
        NativeBody *platform=&s->bodies[Index(set.support)];
        if(support) *support=set.support;
        Vector3 point=Vector3Add(v->local.position,R(set.supportPoint));
        if(velocity) *velocity=platform->entity==set.support?R(b3Body_GetWorldPointVelocity(platform->body,B(point))):Zero();
    } else { if(support) *support=0; if(velocity) *velocity=Zero(); }
    return grounded;
}
static Entity ShapeEntity(World *w,b3ShapeId shape) {
    if(!b3Shape_IsValid(shape)) return 0;
    Entity e=(Entity)(uintptr_t)b3Shape_GetUserData(shape);
    return GetSlot(w,e)?e:0;
}
static void Emit(World *w,EventType type,b3ShapeId a,b3ShapeId b) {
    Entity ea=ShapeEntity(w,a),eb=ShapeEntity(w,b);
    if(w->callback && ea && eb) w->callback(w,(ContactEvent){type,ea,eb},w->user);
}
void PhysicsStep(World *w,float dt) {
    BoxState *s=State(w); if(!s) return;
    double started=GetTime();
    Sync(w);
    s->syncMs=(float)((GetTime()-started)*1000.0);
    for(int i=0;i<CAP;i++) {
        Slot *v=&w->slots[i]; NativeBody *n=&s->bodies[i];
        if(!v->used || !n->entity || v->body.type!=BODY_DYNAMIC) continue;
        if(Vector3LengthSqr(v->force)>0) b3Body_ApplyForceToCenter(n->body,B(v->force),true);
        if(Vector3LengthSqr(v->torque)>0) b3Body_ApplyTorque(n->body,B(v->torque),true);
        v->force=v->torque=Zero();
    }
    double beforeStep=GetTime();
    b3World_Step(s->world,dt,s->substeps);
    double afterStep=GetTime();
    for(int i=0;i<CAP;i++) {
        Slot *v=&w->slots[i]; NativeBody *n=&s->bodies[i];
        if(!v->used || !n->entity || v->body.type==BODY_STATIC) continue;
        v->local.position=R(b3Body_GetPosition(n->body));
        v->local.rotation=Angles(b3Body_GetRotation(n->body));
        v->velocity=R(b3Body_GetLinearVelocity(n->body));
        v->angular=R(b3Body_GetAngularVelocity(n->body));
        n->last=v->local;
    }
    b3ContactEvents c=b3World_GetContactEvents(s->world);
    b3SensorEvents t=b3World_GetSensorEvents(s->world);
    for(int i=0;i<c.beginCount;i++) Emit(w,CONTACT_BEGIN,c.beginEvents[i].shapeIdA,c.beginEvents[i].shapeIdB);
    for(int i=0;i<c.endCount;i++) Emit(w,CONTACT_END,c.endEvents[i].shapeIdA,c.endEvents[i].shapeIdB);
    for(int i=0;i<t.beginCount;i++) Emit(w,TRIGGER_BEGIN,t.beginEvents[i].sensorShapeId,t.beginEvents[i].visitorShapeId);
    for(int i=0;i<t.endCount;i++) Emit(w,TRIGGER_END,t.endEvents[i].sensorShapeId,t.endEvents[i].visitorShapeId);
    b3Counters counters=b3World_GetCounters(s->world);
    w->pairCount=counters.contactCount;
    w->contactCount=counters.contactCount;
    int sleeping=0;
    for(int i=0;i<CAP;i++) if(s->bodies[i].entity && w->slots[i].body.type==BODY_DYNAMIC &&
        !b3Body_IsAwake(s->bodies[i].body)) sleeping++;
    w->metrics=(PhysicsMetrics){0,counters.contactCount,sleeping,0};
    b3Profile profile=b3World_GetProfile(s->world);
    s->diagnostics=(PhysicsDiagnostics){
        (float)((afterStep-beforeStep)*1000.0)+s->syncMs,
        profile.collide+profile.pairs,
        profile.solve+profile.constraints,
        profile.transforms,
        counters.bodyCount,counters.shapeCount,counters.contactCount,counters.jointCount,
        sleeping,counters.islandCount,s->substeps,b3World_GetWorkerCount(s->world)
    };
}
static bool BoxBackendInitialize(World *w,int workers) {
    if(workers<1 || workers>8) return false;
    w->physicsWorkers=workers;
    return BoxWorldInit(w);
}
static const SEPhysicsBackend BOX3D_BACKEND={BoxBackendInitialize,BoxWorldDestroy,PhysicsStep,"Box3D 0.1.0",true};
const SEPhysicsBackend *SEPhysicsBackendGet(void) { return &BOX3D_BACKEND; }
PhysicsStats PhysicsGetStats(World *w) { return w?(PhysicsStats){w->pairCount,w->contactCount}:(PhysicsStats){0}; }
PhysicsMetrics PhysicsGetMetrics(World *w) { return w?w->metrics:(PhysicsMetrics){0}; }
int PhysicsGetContacts(World *w,PhysicsContact *out,int cap) {
    BoxState *s=State(w); if(!s || !out || cap<=0) return 0;
    int count=0;
    for(int i=0;i<CAP && count<cap;i++) {
        NativeBody *n=&s->bodies[i];
        if(!n->entity || w->slots[i].body.type==BODY_STATIC) continue;
        int capacity=b3Body_GetContactCapacity(n->body);
        if(!capacity) continue;
        b3ContactData *data=malloc((size_t)capacity*sizeof(*data));
        if(!data) break;
        int used=b3Body_GetContactData(n->body,data,capacity);
        for(int j=0;j<used && count<cap;j++) {
            b3ContactData d=data[j];
            Entity a=ShapeEntity(w,d.shapeIdA),b=ShapeEntity(w,d.shapeIdB);
            if(!a || !b) continue;
            bool aStatic=GetSlot(w,a)->body.type==BODY_STATIC;
            bool bStatic=GetSlot(w,b)->body.type==BODY_STATIC;
            int owner=aStatic?Index(b):bStatic?Index(a):fminf(Index(a),Index(b));
            if(i!=owner) continue;
            b3BodyId body=b3Shape_GetBody(d.shapeIdA);
            Vector3 center=R(b3Body_GetWorldCenterOfMass(body));
            for(int k=0;k<d.manifoldCount && count<cap;k++) {
                const b3Manifold *m=&d.manifolds[k];
                for(int p=0;p<m->pointCount && count<cap;p++) {
                    const b3ManifoldPoint *point=&m->points[p];
                    out[count++]=(PhysicsContact){Vector3Add(center,R(point->anchorA)),R(m->normal),fmaxf(0,-point->separation)};
                }
            }
        }
        free(data);
    }
    return count;
}
int PhysicsGetImpacts(World *w,PhysicsImpact *out,int cap) {
    BoxState *s=State(w); if(!s||!out||cap<=0) return 0;
    int count=0;
    for(int i=0;i<CAP&&count<cap;i++) {
        NativeBody *n=&s->bodies[i];
        if(!n->entity||w->slots[i].body.type==BODY_STATIC) continue;
        int capacity=b3Body_GetContactCapacity(n->body); if(!capacity) continue;
        b3ContactData *data=malloc((size_t)capacity*sizeof(*data)); if(!data) break;
        int used=b3Body_GetContactData(n->body,data,capacity);
        for(int j=0;j<used&&count<cap;j++) {
            b3ContactData d=data[j]; Entity a=ShapeEntity(w,d.shapeIdA),b=ShapeEntity(w,d.shapeIdB);
            if(!a||!b) continue;
            bool aStatic=GetSlot(w,a)->body.type==BODY_STATIC,bStatic=GetSlot(w,b)->body.type==BODY_STATIC;
            int owner=aStatic?Index(b):bStatic?Index(a):fminf(Index(a),Index(b)); if(i!=owner) continue;
            Vector3 center=R(b3Body_GetWorldCenterOfMass(b3Shape_GetBody(d.shapeIdA)));
            for(int k=0;k<d.manifoldCount&&count<cap;k++) {
                const b3Manifold *m=&d.manifolds[k];
                for(int p=0;p<m->pointCount&&count<cap;p++) {
                    const b3ManifoldPoint *point=&m->points[p];
                    out[count++]=(PhysicsImpact){a,b,Vector3Add(center,R(point->anchorA)),R(m->normal),
                        fmaxf(0,-point->separation),point->totalNormalImpulse,point->normalVelocity};
                }
            }
        }
        free(data);
    }
    return count;
}
void PhysicsDebugDraw(World *w) {
    PhysicsContact contacts[256];
    int count=PhysicsGetContacts(w,contacts,256);
    for(int i=0;i<count;i++) {
        DrawSphere(contacts[i].point,0.035f,RED);
        DrawLine3D(contacts[i].point,Vector3Add(contacts[i].point,Vector3Scale(contacts[i].normal,0.4f)),YELLOW);
    }
}
static int DebugColor(b3HexColor c) { return (int)c; }
static void DebugSegment(b3Pos a,b3Pos b,b3HexColor color,void *context) {
    (void)context;
    DrawLine3D((Vector3){(float)a.x,(float)a.y,(float)a.z},
               (Vector3){(float)b.x,(float)b.y,(float)b.z},GetColor((unsigned int)DebugColor(color)));
}
static void DebugPoint(b3Pos p,float size,b3HexColor color,void *context) {
    (void)context;
    DrawSphere((Vector3){(float)p.x,(float)p.y,(float)p.z},fmaxf(0.02f,size*0.04f),
               GetColor((unsigned int)DebugColor(color)));
}
static void DebugSphere(b3Pos p,float radius,b3HexColor color,float alpha,void *context) {
    (void)context;
    Color c=GetColor((unsigned int)DebugColor(color)); c.a=(unsigned char)(255*fmaxf(0,fminf(1,alpha)));
    DrawSphereWires((Vector3){(float)p.x,(float)p.y,(float)p.z},radius,8,12,c);
}
static void DebugCapsule(b3Pos a,b3Pos b,float radius,b3HexColor color,float alpha,void *context) {
    (void)context;
    Color c=GetColor((unsigned int)DebugColor(color)); c.a=(unsigned char)(255*fmaxf(0,fminf(1,alpha)));
    DrawCapsuleWires((Vector3){(float)a.x,(float)a.y,(float)a.z},(Vector3){(float)b.x,(float)b.y,(float)b.z},radius,8,12,c);
}
static void DebugBox(b3Vec3 extents,b3WorldTransform t,b3HexColor color,void *context) {
    (void)context;
    Quaternion q={t.q.v.x,t.q.v.y,t.q.v.z,t.q.s};
    Matrix m=QuaternionToMatrix(q);
    Vector3 x=Vector3Scale((Vector3){m.m0,m.m1,m.m2},extents.x);
    Vector3 y=Vector3Scale((Vector3){m.m4,m.m5,m.m6},extents.y);
    Vector3 z=Vector3Scale((Vector3){m.m8,m.m9,m.m10},extents.z);
    Vector3 center={(float)t.p.x,(float)t.p.y,(float)t.p.z},corners[8];
    Color c=GetColor((unsigned int)DebugColor(color));
    for(int i=0;i<8;i++) corners[i]=Vector3Add(center,Vector3Add((i&1)?x:Vector3Negate(x),Vector3Add((i&2)?y:Vector3Negate(y),(i&4)?z:Vector3Negate(z))));
    for(int i=0;i<8;i++) for(int axis=0;axis<3;axis++) if(!(i&(1<<axis)))
        DrawLine3D(corners[i],corners[i|(1<<axis)],c);
}
static void DebugBounds(b3AABB box,b3HexColor color,void *context) {
    b3WorldTransform t={0}; t.p=(b3Pos){(box.lowerBound.x+box.upperBound.x)*0.5f,(box.lowerBound.y+box.upperBound.y)*0.5f,(box.lowerBound.z+box.upperBound.z)*0.5f};
    t.q=b3Quat_identity;
    b3Vec3 e={(box.upperBound.x-box.lowerBound.x)*0.5f,(box.upperBound.y-box.lowerBound.y)*0.5f,(box.upperBound.z-box.lowerBound.z)*0.5f};
    DebugBox(e,t,color,context);
}
static void DrawDebug(World *w,bool shapes,bool joints,bool bounds) {
    BoxState *s=State(w); if(!s) return;
    b3DebugDraw d=b3DefaultDebugDraw();
    d.context=w; d.drawShapes=shapes; d.drawJoints=joints; d.drawJointExtras=joints; d.drawBounds=bounds;
    d.DrawSegmentFcn=DebugSegment; d.DrawPointFcn=DebugPoint; d.DrawSphereFcn=DebugSphere;
    d.DrawCapsuleFcn=DebugCapsule; d.DrawBoxFcn=DebugBox; d.DrawBoundsFcn=DebugBounds;
    b3World_Draw(s->world,&d,UINT64_MAX);
}
void PhysicsDebugDrawColliders(World *w) { DrawDebug(w,true,false,false); }
void PhysicsDebugDrawJoints(World *w) { DrawDebug(w,false,true,false); }
void PhysicsDebugDrawBounds(World *w) { DrawDebug(w,false,false,true); }
/* The simple character controller uses conservative world-space bounds. */
BoundingBox BodyBounds(World *w,Entity e) {
    Slot *v=GetSlot(w,e); if(!v) return (BoundingBox){0};
    Vector3 h=Vector3Scale(v->local.scale,0.5f), p=transform.position(w,e);
    if(v->body.shape==SE_SPHERE) {
        float r=fminf(h.x,fminf(h.y,h.z)); h=(Vector3){r,r,r};
    } else if(v->body.shape==SE_CAPSULE) {
        float r=fminf(h.x,fminf(h.y,h.z)), seg=h.y-r;
        Matrix m=MatrixRotateXYZ(Vector3Scale(v->local.rotation,DEG2RAD));
        Vector3 axis=Vector3Transform((Vector3){0,1,0},m);
        h=(Vector3){r+fabsf(axis.x)*seg,r+fabsf(axis.y)*seg,r+fabsf(axis.z)*seg};
    } else {
        Matrix m=MatrixRotateXYZ(Vector3Scale(v->local.rotation,DEG2RAD));
        h=(Vector3){fabsf(m.m0)*h.x+fabsf(m.m4)*h.y+fabsf(m.m8)*h.z,
                    fabsf(m.m1)*h.x+fabsf(m.m5)*h.y+fabsf(m.m9)*h.z,
                    fabsf(m.m2)*h.x+fabsf(m.m6)*h.y+fabsf(m.m10)*h.z};
    }
    return (BoundingBox){Vector3Subtract(p,h),Vector3Add(p,h)};
}
