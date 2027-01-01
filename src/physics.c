#include "internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CONSTRAINTS 8192
#define EPS 0.00001f
static bool LegacyInitialize(World *w,int workers) { (void)w; return workers==1; }
static void LegacyShutdown(World *w) { (void)w; }
typedef struct { Vector3 c,axis[3],half; float radius,segment; Shape shape; } Geometry;
typedef struct { Vector3 point; float normalImpulse; Vector3 frictionImpulse; float bounce; } ContactPoint;
typedef struct {
    int a,b,count; Vector3 normal; float depth;
    ContactPoint points[4]; bool trigger;
} Constraint;
typedef struct { int index; BoundingBox box; } Proxy;
static float Min(float a,float b) { return fminf(a,b); }
static float Max(float a,float b) { return fmaxf(a,b); }
static float ClampF(float x,float a,float b) { return Max(a,Min(b,x)); }
static Vector3 V(float x,float y,float z) { return (Vector3){x,y,z}; }
static float Dot(Vector3 a,Vector3 b) { return Vector3DotProduct(a,b); }
static Vector3 Add(Vector3 a,Vector3 b) { return Vector3Add(a,b); }
static Vector3 Sub(Vector3 a,Vector3 b) { return Vector3Subtract(a,b); }
static Vector3 Mul(Vector3 a,float b) { return Vector3Scale(a,b); }
static Vector3 Cross(Vector3 a,Vector3 b) { return Vector3CrossProduct(a,b); }
static float Len(Vector3 a) { return Vector3Length(a); }
static float AxisValue(Vector3 a,int i) { return i==0?a.x:i==1?a.y:a.z; }
static Vector3 Local(Geometry g,Vector3 p) {
    Vector3 d=Sub(p,g.c); return V(Dot(d,g.axis[0]),Dot(d,g.axis[1]),Dot(d,g.axis[2]));
}
static Vector3 ToWorld(Geometry g,Vector3 p) {
    return Add(g.c,Add(Mul(g.axis[0],p.x),Add(Mul(g.axis[1],p.y),Mul(g.axis[2],p.z))));
}
static Geometry Geo(World *w,int i) {
    Slot *s=&w->slots[i]; Geometry g={0};
    g.c=transform.position(w,MakeId(w,i));
    Matrix r=MatrixRotateXYZ(Mul(s->local.rotation,DEG2RAD));
    g.axis[0]=Vector3Transform(V(1,0,0),r);
    g.axis[1]=Vector3Transform(V(0,1,0),r);
    g.axis[2]=Vector3Transform(V(0,0,1),r);
    g.half=Mul(s->local.scale,0.5f); g.shape=s->body.shape;
    g.radius=g.shape==SE_SPHERE?Min(g.half.x,Min(g.half.y,g.half.z)):Min(g.half.x,g.half.z);
    if(g.shape==SE_CAPSULE) {
        g.radius=Min(g.radius,g.half.y); g.segment=Max(0,g.half.y-g.radius);
    }
    return g;
}
static BoundingBox Bounds(Geometry g) {
    Vector3 h;
    if(g.shape==SE_SPHERE) h=V(g.radius,g.radius,g.radius);
    else if(g.shape==SE_CAPSULE) {
        h=V(fabsf(g.axis[1].x)*g.segment+g.radius,fabsf(g.axis[1].y)*g.segment+g.radius,
            fabsf(g.axis[1].z)*g.segment+g.radius);
    } else {
        h=V(0,0,0);
        for(int k=0;k<3;k++) {
            float d=AxisValue(g.half,k); Vector3 a=g.axis[k];
            h=Add(h,V(fabsf(a.x)*d,fabsf(a.y)*d,fabsf(a.z)*d));
        }
    }
    return (BoundingBox){Sub(g.c,h),Add(g.c,h)};
}
BoundingBox BodyBounds(World *w,Entity e) {
    if(!GetSlot(w,e)) return (BoundingBox){0};
    return Bounds(Geo(w,(int)(e&65535u)-1));
}
static bool Overlap(BoundingBox a,BoundingBox b) {
    return a.min.x<=b.max.x && a.max.x>=b.min.x && a.min.y<=b.max.y &&
           a.max.y>=b.min.y && a.min.z<=b.max.z && a.max.z>=b.min.z;
}
static bool Round(Geometry g) { return g.shape==SE_SPHERE || g.shape==SE_CAPSULE; }
static inline Vector3 ClosestSegment(Vector3 a,Vector3 b,Vector3 p) {
    Vector3 d=Sub(b,a); float den=Dot(d,d);
    return den>EPS?Add(a,Mul(d,ClampF(Dot(Sub(p,a),d)/den,0,1))):a;
}
static Vector3 BoxClamp(Vector3 p,Vector3 h) {
    return V(ClampF(p.x,-h.x,h.x),ClampF(p.y,-h.y,h.y),ClampF(p.z,-h.z,h.z));
}
static Vector3 Support(Geometry g,Vector3 n) {
    Vector3 p=g.c;
    for(int i=0;i<3;i++) p=Add(p,Mul(g.axis[i],AxisValue(g.half,i)*(Dot(g.axis[i],n)>=0?1:-1)));
    return p;
}
static bool Inside(Geometry g,Vector3 p,float slop) {
    Vector3 q=Local(g,p);
    return fabsf(q.x)<=g.half.x+slop && fabsf(q.y)<=g.half.y+slop && fabsf(q.z)<=g.half.z+slop;
}
static Vector3 Vertex(Geometry g,int n) {
    return ToWorld(g,V((n&1)?g.half.x:-g.half.x,(n&2)?g.half.y:-g.half.y,(n&4)?g.half.z:-g.half.z));
}
static bool RoundBox(Geometry a,Geometry b,Vector3 *normal,Vector3 *point,float *depth) {
    Vector3 p=Local(b,Sub(a.c,Mul(a.axis[1],a.segment)));
    Vector3 q=Local(b,Add(a.c,Mul(a.axis[1],a.segment)));
    /* Squared distance from a segment to a convex box is convex. */
    float lo=0,hi=1;
    for(int k=0;k<24;k++) {
        float u=(2*lo+hi)/3,v=(lo+2*hi)/3;
        Vector3 x=Vector3Lerp(p,q,u),y=Vector3Lerp(p,q,v);
        Vector3 dx=Sub(x,BoxClamp(x,b.half)),dy=Sub(y,BoxClamp(y,b.half));
        if(Dot(dx,dx)<Dot(dy,dy)) hi=v; else lo=u;
    }
    Vector3 c=Vector3Lerp(p,q,(lo+hi)*0.5f), z=BoxClamp(c,b.half), d=Sub(c,z);
    float len=Len(d);
    if(len>a.radius) return false;
    Vector3 n;
    if(len>EPS) { n=Mul(d,1/len); *depth=a.radius-len; }
    else {
        float ds[3]={b.half.x-fabsf(c.x),b.half.y-fabsf(c.y),b.half.z-fabsf(c.z)};
        int k=ds[1]<ds[0]?1:0; if(ds[2]<ds[k]) k=2;
        float sign=AxisValue(c,k)>=0?1:-1;
        n=V(k==0?sign:0,k==1?sign:0,k==2?sign:0);
        z=Add(c,Mul(n,ds[k])); *depth=a.radius+ds[k];
    }
    *normal=Add(Mul(b.axis[0],n.x),Add(Mul(b.axis[1],n.y),Mul(b.axis[2],n.z)));
    *point=ToWorld(b,z); return true;
}
static void SegmentPair(Vector3 p1,Vector3 q1,Vector3 p2,Vector3 q2,Vector3 *a,Vector3 *b) {
    Vector3 d1=Sub(q1,p1),d2=Sub(q2,p2),r=Sub(p1,p2);
    float x=Dot(d1,d1),y=Dot(d2,d2),f=Dot(d2,r),s=0,t=0;
    if(x<=EPS && y<=EPS) { *a=p1; *b=p2; return; }
    if(x<=EPS) t=ClampF(f/y,0,1);
    else {
        float c=Dot(d1,r);
        if(y<=EPS) s=ClampF(-c/x,0,1);
        else {
            float b1=Dot(d1,d2),den=x*y-b1*b1;
            if(fabsf(den)>EPS) s=ClampF((b1*f-c*y)/den,0,1);
            t=(b1*s+f)/y;
            if(t<0) { t=0; s=ClampF(-c/x,0,1); }
            else if(t>1) { t=1; s=ClampF((b1-c)/x,0,1); }
        }
    }
    *a=Add(p1,Mul(d1,s)); *b=Add(p2,Mul(d2,t));
}
static int Contact(Geometry a,Geometry b,Vector3 *normal,float *depth,Vector3 *points) {
    if(Round(a) && Round(b)) {
        Vector3 p,q;
        SegmentPair(Sub(a.c,Mul(a.axis[1],a.segment)),Add(a.c,Mul(a.axis[1],a.segment)),
                    Sub(b.c,Mul(b.axis[1],b.segment)),Add(b.c,Mul(b.axis[1],b.segment)),&p,&q);
        Vector3 d=Sub(p,q); float len=Len(d);
        if(len>a.radius+b.radius) return 0;
        *normal=len>EPS?Mul(d,1/len):V(1,0,0); *depth=a.radius+b.radius-len;
        points[0]=Sub(p,Mul(*normal,a.radius-*depth*0.5f)); return 1;
    }
    if(Round(a)) return RoundBox(a,b,normal,points,depth)?1:0;
    if(Round(b)) {
        if(!RoundBox(b,a,normal,points,depth)) return 0;
        *normal=Mul(*normal,-1); return 1;
    }
    Vector3 axes[15]; int n=0;
    for(int i=0;i<3;i++) axes[n++]=a.axis[i];
    for(int i=0;i<3;i++) axes[n++]=b.axis[i];
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) axes[n++]=Cross(a.axis[i],b.axis[j]);
    float best=1e30f; Vector3 delta=Sub(a.c,b.c),axis=V(1,0,0);
    for(int i=0;i<n;i++) {
        float len=Len(axes[i]); if(len<EPS) continue;
        Vector3 d=Mul(axes[i],1/len); float ra=0,rb=0;
        for(int k=0;k<3;k++) {
            ra+=fabsf(Dot(d,a.axis[k]))*AxisValue(a.half,k);
            rb+=fabsf(Dot(d,b.axis[k]))*AxisValue(b.half,k);
        }
        float dist=Dot(delta,d), overlap=ra+rb-fabsf(dist);
        if(overlap<0) return 0;
        if(overlap<best) { best=overlap; axis=Mul(d,dist<0?-1:1); }
    }
    *normal=axis; *depth=best;
    /* Keep up to four distinct vertices in the contact region. */
    int count=0;
    for(int side=0;side<2 && count<4;side++) for(int i=0;i<8 && count<4;i++) {
        Vector3 p=Vertex(side?b:a,i);
        if(!Inside(side?a:b,p,0.002f)) continue;
        bool duplicate=false;
        for(int k=0;k<count;k++) if(Len(Sub(points[k],p))<0.01f) duplicate=true;
        if(!duplicate) points[count++]=p;
    }
    if(!count) { points[0]=Mul(Add(Support(a,Mul(axis,-1)),Support(b,axis)),0.5f); count=1; }
    return count;
}

static float InvMass(Slot *s) { return s->body.type==BODY_DYNAMIC && !s->sleeping?1/s->body.mass:0; }
static Vector3 InvInertia(Slot *s,Vector3 v) {
    if(s->body.type!=BODY_DYNAMIC || s->sleeping) return V(0,0,0);
    Vector3 z=s->local.scale;
    Matrix r=MatrixRotateXYZ(Mul(s->local.rotation,DEG2RAD));
    Vector3 a[3]={Vector3Transform(V(1,0,0),r),Vector3Transform(V(0,1,0),r),Vector3Transform(V(0,0,1),r)};
    float m=s->body.mass/12;
    float inv[3]={1/(m*(z.y*z.y+z.z*z.z)),1/(m*(z.x*z.x+z.z*z.z)),1/(m*(z.x*z.x+z.y*z.y))};
    return Add(Mul(a[0],Dot(v,a[0])*inv[0]),Add(Mul(a[1],Dot(v,a[1])*inv[1]),Mul(a[2],Dot(v,a[2])*inv[2])));
}
static Vector3 PointVelocity(Slot *s,Vector3 arm) { return Add(s->velocity,Cross(s->angular,arm)); }
static float Effective(Slot *s,Vector3 arm,Vector3 n) {
    return InvMass(s)+Dot(n,Cross(InvInertia(s,Cross(arm,n)),arm));
}
static void Push(Slot *s,Vector3 j,Vector3 arm) {
    float inv=InvMass(s); if(!inv) return;
    s->velocity=Add(s->velocity,Mul(j,inv)); s->angular=Add(s->angular,InvInertia(s,Cross(arm,j)));
}
static void Wake(Slot *s) { if(s) { s->sleeping=false; s->sleepTime=0; } }
PhysicsConfig PhysicsDefaults(void) { return (PhysicsConfig){12,true,0.7f}; }
const char *PhysicsBackendName(void) { return "Legacy V3.8"; }
bool PhysicsSetSubsteps(World *w,int count) { return w && count==1; }
int PhysicsGetSubsteps(World *w) { return w?1:0; }
int PhysicsGetWorkerCount(World *w) { return w?1:0; }
PhysicsDiagnostics PhysicsGetDiagnostics(World *w) { (void)w; return (PhysicsDiagnostics){.substeps=1,.workers=1}; }
void PhysicsDebugDrawColliders(World *w) { (void)w; }
void PhysicsDebugDrawJoints(World *w) { (void)w; }
void PhysicsDebugDrawBounds(World *w) { (void)w; }
bool PhysicsSupportsExtended(void) { return false; }
JointID PhysicsHingeJoint(World *w,Entity a,Entity b,Vector3 p,Vector3 axis,JointDrive d) {
    (void)w;(void)a;(void)b;(void)p;(void)axis;(void)d; return 0;
}
JointID PhysicsSliderJoint(World *w,Entity a,Entity b,Vector3 p,Vector3 axis,JointDrive d) {
    (void)w;(void)a;(void)b;(void)p;(void)axis;(void)d; return 0;
}
JointID PhysicsFixedJoint(World *w,Entity a,Entity b,Vector3 p) {
    (void)w;(void)a;(void)b;(void)p; return 0;
}
int PhysicsGetJointCount(World *w) { (void)w;return 0; }
bool PhysicsGetJoint(World *w,int i,PhysicsJointInfo *out) { (void)w;(void)i;(void)out;return false; }
JointID PhysicsAddJointInfo(World *w,const PhysicsJointInfo *j) { (void)w;(void)j;return 0; }
int PhysicsOverlapSphere(World *w,Vector3 p,float r,uint32_t mask,Entity *out,int cap) {
    (void)w;(void)p;(void)r;(void)mask;(void)out;(void)cap; return 0;
}
bool PhysicsCastSphere(World *w,Vector3 p,float r,Vector3 d,uint32_t mask,RayHit *out) {
    (void)w;(void)p;(void)r;(void)d;(void)mask;(void)out; return false;
}
bool PhysicsCastSphereFiltered(World *w,Vector3 p,float r,Vector3 d,PhysicsQueryFilter f,RayHit *out) {
    (void)w;(void)p;(void)r;(void)d;(void)f;(void)out;return false;
}
int PhysicsOverlapSphereFiltered(World *w,Vector3 p,float r,PhysicsQueryFilter f,Entity *out,int cap) { (void)w;(void)p;(void)r;(void)f;(void)out;(void)cap;return 0; }
int PhysicsOverlapBox(World *w,Vector3 p,Vector3 h,Vector3 rot,PhysicsQueryFilter f,Entity *out,int cap) { (void)w;(void)p;(void)h;(void)rot;(void)f;(void)out;(void)cap;return 0; }
int PhysicsOverlapCapsule(World *w,Vector3 p,float r,float s,Vector3 a,PhysicsQueryFilter f,Entity *out,int cap) { (void)w;(void)p;(void)r;(void)s;(void)a;(void)f;(void)out;(void)cap;return 0; }
bool PhysicsCastBox(World *w,Vector3 p,Vector3 h,Vector3 rot,Vector3 d,PhysicsQueryFilter f,RayHit *out) { (void)w;(void)p;(void)h;(void)rot;(void)d;(void)f;(void)out;return false; }
bool PhysicsCastCapsule(World *w,Vector3 p,float r,float s,Vector3 a,Vector3 d,PhysicsQueryFilter f,RayHit *out) { (void)w;(void)p;(void)r;(void)s;(void)a;(void)d;(void)f;(void)out;return false; }
bool PhysicsAddConvexHull(World *w,Entity e,const Vector3 *v,int n,Vector3 o) { (void)w;(void)e;(void)v;(void)n;(void)o;return false; }
ColliderID PhysicsAddBoxCollider(World *w,Entity e,Vector3 h,Vector3 o,Vector3 r) { (void)w;(void)e;(void)h;(void)o;(void)r;return 0; }
ColliderID PhysicsAddSphereCollider(World *w,Entity e,float r,Vector3 o) { (void)w;(void)e;(void)r;(void)o;return 0; }
ColliderID PhysicsAddCapsuleCollider(World *w,Entity e,float r,float hs,Vector3 o,Vector3 rot) { (void)w;(void)e;(void)r;(void)hs;(void)o;(void)rot;return 0; }
ColliderID PhysicsAddConvexCollider(World *w,Entity e,const Vector3 *v,int n,Vector3 o,Vector3 r) { (void)w;(void)e;(void)v;(void)n;(void)o;(void)r;return 0; }
bool PhysicsRemoveCollider(World *w,Entity e,ColliderID id) { (void)w;(void)e;(void)id;return false; }
int PhysicsGetCompoundColliderCount(World *w,Entity e) { (void)w;(void)e;return 0; }
bool PhysicsGetCompoundCollider(World *w,Entity e,int i,PhysicsColliderInfo *out) { (void)w;(void)e;(void)i;(void)out;return false; }
ColliderID PhysicsAddColliderInfo(World *w,Entity e,const PhysicsColliderInfo *info) { (void)w;(void)e;(void)info;return 0; }
ColliderID PhysicsAddTriangleMeshCollider(World *w,Entity e,const Vector3 *v,int nv,const uint32_t *i,int ni,Vector3 s) { (void)w;(void)e;(void)v;(void)nv;(void)i;(void)ni;(void)s;return 0; }
ColliderID PhysicsAddHeightFieldCollider(World *w,Entity e,const float *h,int r,int c,Vector3 s) { (void)w;(void)e;(void)h;(void)r;(void)c;(void)s;return 0; }
void PhysicsConfigure(World *w,PhysicsConfig c) {
    if(!w) return;
    c.iterations=(int)ClampF((float)c.iterations,1,64);
    c.sleepSeconds=Max(0.1f,c.sleepSeconds); w->config=c;
    if(!c.sleeping) for(int i=0;i<CAP;i++) Wake(&w->slots[i]);
}
PhysicsMetrics PhysicsGetMetrics(World *w) { return w?w->metrics:(PhysicsMetrics){0}; }
void PhysicsSetCCD(World *w,Entity e,bool on) { Slot *s=GetSlot(w,e); if(s) s->ccd=on; }
void PhysicsWake(World *w,Entity e) { Wake(GetSlot(w,e)); }
bool PhysicsIsSleeping(World *w,Entity e) { Slot *s=GetSlot(w,e); return s && s->sleeping; }
void PhysicsAngularVelocity(World *w,Entity e,Vector3 v) { Slot *s=GetSlot(w,e); if(s && s->body.type==BODY_DYNAMIC) { Wake(s); s->angular=v; } }
Vector3 PhysicsGetAngularVelocity(World *w,Entity e) { Slot *s=GetSlot(w,e); return s?s->angular:V(0,0,0); }
bool PhysicsSetMass(World *w,Entity e,float mass) { (void)w;(void)e;(void)mass;return false; }
float PhysicsGetMass(World *w,Entity e) { Slot *s=GetSlot(w,e); return s&&s->body.type==BODY_DYNAMIC?s->body.mass:0; }
bool PhysicsIsKinematic(World *w,Entity e) { Slot *s=GetSlot(w,e); return s&&s->body.type==BODY_KINEMATIC; }

static void Force(World *w,Entity e,Vector3 f) {
    Slot *s=GetSlot(w,e); if(s && s->body.type==BODY_DYNAMIC && Dot(f,f)>0) { Wake(s); s->force=Add(s->force,f); }
}
static void Impulse(World *w,Entity e,Vector3 f) {
    Slot *s=GetSlot(w,e); if(s && s->body.type==BODY_DYNAMIC) { Wake(s); s->velocity=Add(s->velocity,Mul(f,1/s->body.mass)); }
}
static void Torque(World *w,Entity e,Vector3 f) {
    Slot *s=GetSlot(w,e); if(s && s->body.type==BODY_DYNAMIC && Dot(f,f)>0) { Wake(s); s->torque=Add(s->torque,f); }
}
static void Velocity(World *w,Entity e,Vector3 v) { Slot *s=GetSlot(w,e); if(s) { Wake(s); s->velocity=v; } }
static Vector3 GetVelocity(World *w,Entity e) { Slot *s=GetSlot(w,e); return s?s->velocity:V(0,0,0); }
static RayCollision RayBox(Ray ray,Geometry g,float expand) {
    Vector3 o=Local(g,ray.position);
    Vector3 d=V(Dot(ray.direction,g.axis[0]),Dot(ray.direction,g.axis[1]),Dot(ray.direction,g.axis[2]));
    Vector3 h=Add(g.half,V(expand,expand,expand));
    RayCollision c=GetRayCollisionBox((Ray){o,d},(BoundingBox){Mul(h,-1),h});
    if(c.hit) {
        c.point=ToWorld(g,c.point);
        c.normal=Add(Mul(g.axis[0],c.normal.x),Add(Mul(g.axis[1],c.normal.y),Mul(g.axis[2],c.normal.z)));
    }
    return c;
}
static RayCollision RayShape(Ray ray,Geometry g) {
    if(g.shape==SE_SPHERE) return GetRayCollisionSphere(ray,g.c,g.radius);
    /* Capsule and cylinder ray queries currently use their oriented bounding box. */
    return RayBox(ray,g,0);
}
static bool Raycast(World *w,Vector3 p,Vector3 d,float max,uint32_t mask,RayHit *out) {
    if(!w || max<=0 || Dot(d,d)<EPS) return false;
    Ray ray={p,Vector3Normalize(d)}; bool found=false;
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; if(!s->used || s->body.type==BODY_NONE || !(s->body.layer&mask)) continue;
        RayCollision c=RayShape(ray,Geo(w,i));
        if(c.hit && c.distance<=max) { max=c.distance; found=true; if(out) *out=(RayHit){MakeId(w,i),c.point,c.normal,c.distance}; }
    }
    return found;
}
const PhysicsModule physics={Force,Impulse,Torque,Velocity,GetVelocity,Raycast};

static Vector3 ToAnchor(Geometry g,Vector3 p) { return Local(g,p); }
static Vector3 Anchor(Geometry g,Vector3 p) { return ToWorld(g,p); }
JointID PhysicsDistanceJoint(World *w,Entity a,Entity b,Vector3 pa,Vector3 pb,float length,float stiffness,float damping) {
    if(!GetSlot(w,a) || !GetSlot(w,b) || a==b || length<0 || stiffness<0 || damping<0 || !w->nextJoint) return 0;
    for(int i=0;i<128;i++) if(!w->joints[i].used) {
        DistanceJoint *j=&w->joints[i]; *j=(DistanceJoint){true,w->nextJoint++,a,b,
            ToAnchor(Geo(w,(a&65535u)-1),pa),ToAnchor(Geo(w,(b&65535u)-1),pb),length,stiffness,damping};
        Wake(GetSlot(w,a)); Wake(GetSlot(w,b)); return j->id;
    }
    return 0;
}
void PhysicsRemoveJoint(World *w,JointID id) {
    if(w && id) for(int i=0;i<128;i++) if(w->joints[i].used && w->joints[i].id==id) w->joints[i].used=false;
}
static int Compare(const void *a,const void *b) {
    float x=((const Proxy *)a)->box.min.x,y=((const Proxy *)b)->box.min.x;
    return x<y?-1:x>y?1:((const Proxy *)a)->index-((const Proxy *)b)->index;
}
static void Event(World *w,int a,int b,bool begin,bool trigger) {
    if(w->callback) w->callback(w,(ContactEvent){trigger?(begin?TRIGGER_BEGIN:TRIGGER_END):
        (begin?CONTACT_BEGIN:CONTACT_END),MakeId(w,a),MakeId(w,b)},w->user);
}
static void SolveJoints(World *w,float dt) {
    for(int k=0;k<128;k++) {
        DistanceJoint *j=&w->joints[k]; if(!j->used) continue;
        Slot *a=GetSlot(w,j->a),*b=GetSlot(w,j->b);
        if(!a || !b) { j->used=false; continue; }
        Geometry ga=Geo(w,(j->a&65535u)-1),gb=Geo(w,(j->b&65535u)-1);
        Vector3 pa=Anchor(ga,j->localA),pb=Anchor(gb,j->localB),d=Sub(pa,pb);
        float len=Len(d); if(len<EPS) continue;
        Vector3 n=Mul(d,1/len),ra=Sub(pa,ga.c),rb=Sub(pb,gb.c);
        if(a->sleeping || b->sleeping) continue;
        float den=Effective(a,ra,n)+Effective(b,rb,n); if(den<=EPS) continue;
        float speed=Dot(Sub(PointVelocity(a,ra),PointVelocity(b,rb)),n);
        float impulse;
        if(j->stiffness>0) {
            /* Spring is integrated once per step by the caller's first iteration. */
            continue;
        } else impulse=-(speed+0.18f*(len-j->length)/dt)/den;
        Vector3 f=Mul(n,impulse); Push(a,f,ra); Push(b,Mul(f,-1),rb);
    }
}
static void Springs(World *w,float dt) {
    for(int k=0;k<128;k++) {
        DistanceJoint *j=&w->joints[k]; if(!j->used || j->stiffness<=0) continue;
        Slot *a=GetSlot(w,j->a),*b=GetSlot(w,j->b);
        if(!a || !b) { j->used=false; continue; }
        Geometry ga=Geo(w,(j->a&65535u)-1),gb=Geo(w,(j->b&65535u)-1);
        Vector3 pa=Anchor(ga,j->localA),pb=Anchor(gb,j->localB),d=Sub(pa,pb);
        float len=Len(d); if(len<EPS) continue;
        Vector3 n=Mul(d,1/len),ra=Sub(pa,ga.c),rb=Sub(pb,gb.c);
        float speed=Dot(Sub(PointVelocity(a,ra),PointVelocity(b,rb)),n);
        Vector3 f=Mul(n,(-j->stiffness*(len-j->length)-j->damping*speed)*dt);
        if(Len(f)>EPS) { if(a->sleeping) Wake(a); if(b->sleeping) Wake(b); Push(a,f,ra); Push(b,Mul(f,-1),rb); }
    }
}
/* Conservative swept sphere vs stationary oriented boxes. Rotation during the
   step is ignored. Expanded-box corners can produce early hits. */
static void IntegratePosition(World *w,int i,float dt) {
    Slot *s=&w->slots[i]; Vector3 delta=Mul(s->velocity,dt);
    if(!s->ccd || s->body.shape!=SE_SPHERE || Len(delta)<EPS) { s->local.position=Add(s->local.position,delta); return; }
    Geometry g=Geo(w,i); float dist=Len(delta),best=dist;
    Ray ray={g.c,Mul(delta,1/dist)};
    for(int j=0;j<CAP;j++) {
        Slot *b=&w->slots[j];
        if(j==i || !b->used || (b->body.type!=BODY_STATIC && b->body.type!=BODY_KINEMATIC) ||
           b->body.trigger || b->body.shape!=SE_CUBE ||
           !(s->body.mask&b->body.layer) || !(b->body.mask&s->body.layer)) continue;
        RayCollision c=RayBox(ray,Geo(w,j),g.radius);
        if(c.hit && c.distance>=0 && c.distance<best) best=c.distance;
    }
    if(best<dist) { w->metrics.ccdHits++; s->local.position=Add(s->local.position,Mul(ray.direction,Min(dist,best+0.0005f))); }
    else s->local.position=Add(s->local.position,delta);
}
void PhysicsStep(World *w,float dt) {
    w->metrics=(PhysicsMetrics){0};
    w->contactCount=0; w->pairCount=0;
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; if(!s->used) continue;
        if(!s->hasCharacter) s->grounded=false;
        if(s->body.type==BODY_DYNAMIC && !s->sleeping) {
            s->velocity=Add(s->velocity,Mul(Add(w->gravity,Mul(s->force,1/s->body.mass)),dt));
            s->angular=Add(s->angular,Mul(InvInertia(s,s->torque),dt));
        }
        s->force=V(0,0,0); s->torque=V(0,0,0);
    }
    Springs(w,dt);
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; if(!s->used || s->sleeping) continue;
        if(s->body.type==BODY_DYNAMIC) IntegratePosition(w,i,dt);
        else if(s->body.type==BODY_KINEMATIC) s->local.position=Add(s->local.position,Mul(s->velocity,dt));
        if(s->body.type==BODY_DYNAMIC || s->body.type==BODY_KINEMATIC)
            s->local.rotation=Add(s->local.rotation,Mul(s->angular,dt*RAD2DEG));
    }
    Proxy proxies[CAP]; int pc=0;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && w->slots[i].body.type!=BODY_NONE)
        proxies[pc++]=(Proxy){i,Bounds(Geo(w,i))};
    qsort(proxies,pc,sizeof(Proxy),Compare);
    Constraint *cs=calloc(MAX_CONSTRAINTS,sizeof(*cs)); if(!cs) return;
    unsigned char next[CAP][CAP/8]={0};
    int count=0;
    for(int p=0;p<pc;p++) for(int q=p+1;q<pc;q++) {
        if(proxies[q].box.min.x>proxies[p].box.max.x) break;
        if(!Overlap(proxies[p].box,proxies[q].box)) continue;
        int i=proxies[p].index,j=proxies[q].index; if(i>j) { int t=i;i=j;j=t; }
        Slot *a=&w->slots[i],*b=&w->slots[j];
        if(!(a->body.mask&b->body.layer) || !(b->body.mask&a->body.layer)) continue;
        if(a->body.type==BODY_STATIC && b->body.type==BODY_STATIC) continue;
        w->pairCount++;
        Geometry ga=Geo(w,i),gb=Geo(w,j);
        Vector3 normal,points[4]; float depth;
        int n=Contact(ga,gb,&normal,&depth,points); if(!n) continue;
        next[i][j/8]|=(unsigned char)(1u<<(j%8));
        bool trigger=a->body.trigger || b->body.trigger;
        if(w->contactCount<256) w->debug[w->contactCount++]=(PhysicsContact){points[0],normal,depth};
        if(trigger || count>=MAX_CONSTRAINTS) continue;
        if(a->sleeping && (Len(b->velocity)>0.15f || (b->body.type==BODY_DYNAMIC && !b->sleeping && Len(b->angular)>0.2f))) Wake(a);
        if(b->sleeping && (Len(a->velocity)>0.15f || (a->body.type==BODY_DYNAMIC && !a->sleeping && Len(a->angular)>0.2f))) Wake(b);
        Constraint *c=&cs[count++]; c->a=i;c->b=j;c->count=n;c->normal=normal;c->depth=depth;
        for(int k=0;k<n;k++) {
            c->points[k].point=points[k];
            float speed=Dot(Sub(PointVelocity(a,Sub(points[k],ga.c)),PointVelocity(b,Sub(points[k],gb.c))),normal);
            c->points[k].bounce=speed< -1 ? -Max(a->body.restitution,b->body.restitution)*speed:0;
        }
        if(normal.y>0.5f) a->grounded=true;
        if(normal.y< -0.5f) b->grounded=true;
    }
    for(int i=0;i<CAP;i++) for(int j=i+1;j<CAP;j++) {
        unsigned char bit=(unsigned char)(1u<<(j%8));
        bool was=(w->contacts[i][j/8]&bit)!=0,now=(next[i][j/8]&bit)!=0;
        if(was!=now && w->slots[i].used && w->slots[j].used)
            Event(w,i,j,now,w->slots[i].body.trigger || w->slots[j].body.trigger);
    }
    memcpy(w->contacts,next,sizeof(next));
    for(int iter=0;iter<w->config.iterations;iter++) {
        for(int i=0;i<count;i++) {
            Constraint *c=&cs[i]; Slot *a=&w->slots[c->a],*b=&w->slots[c->b];
            for(int k=0;k<c->count;k++) {
                ContactPoint *p=&c->points[k]; Vector3 ra=Sub(p->point,a->local.position),rb=Sub(p->point,b->local.position);
                Vector3 rel=Sub(PointVelocity(a,ra),PointVelocity(b,rb));
                float den=Effective(a,ra,c->normal)+Effective(b,rb,c->normal);
                if(den<EPS) continue;
                float old=p->normalImpulse;
                p->normalImpulse=Max(0,old+(p->bounce-Dot(rel,c->normal))/den);
                Vector3 j=Mul(c->normal,p->normalImpulse-old); Push(a,j,ra);Push(b,Mul(j,-1),rb);
                rel=Sub(PointVelocity(a,ra),PointVelocity(b,rb));
                Vector3 tangent=Sub(rel,Mul(c->normal,Dot(rel,c->normal)));
                float len=Len(tangent); if(len<EPS) continue;
                tangent=Mul(tangent,1/len);
                float td=Effective(a,ra,tangent)+Effective(b,rb,tangent);
                if(td<EPS) continue;
                Vector3 f=Sub(p->frictionImpulse,Mul(tangent,len/td));
                float limit=sqrtf(Max(0,a->body.friction*b->body.friction))*p->normalImpulse;
                if(Len(f)>limit) f=Mul(f,limit/Len(f));
                j=Sub(f,p->frictionImpulse); p->frictionImpulse=f;
                Push(a,j,ra); Push(b,Mul(j,-1),rb);
            }
        }
        SolveJoints(w,dt);
    }
    for(int i=0;i<count;i++) {
        Constraint *c=&cs[i]; Slot *a=&w->slots[c->a],*b=&w->slots[c->b];
        float ia=InvMass(a),ib=InvMass(b),sum=ia+ib;
        if(sum>0) {
            float correction=Max(0,c->depth-0.002f)*0.65f/sum;
            a->local.position=Add(a->local.position,Mul(c->normal,correction*ia));
            b->local.position=Sub(b->local.position,Mul(c->normal,correction*ib));
        }
    }
    free(cs);
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; if(!s->used || s->body.type!=BODY_DYNAMIC) continue;
        if(w->config.sleeping && s->grounded && Len(s->velocity)<0.07f && Len(s->angular)<0.07f) {
            s->sleepTime+=dt;
            if(s->sleepTime>=w->config.sleepSeconds) { s->sleeping=true; s->velocity=V(0,0,0); s->angular=V(0,0,0); }
        } else if(!s->sleeping) s->sleepTime=0;
        if(s->sleeping) w->metrics.sleepingBodies++;
    }
    w->metrics.candidates=w->pairCount; w->metrics.contacts=w->contactCount;
}
static const SEPhysicsBackend LEGACY_BACKEND={LegacyInitialize,LegacyShutdown,PhysicsStep,"Legacy",false};
const SEPhysicsBackend *SEPhysicsBackendGet(void) { return &LEGACY_BACKEND; }
PhysicsStats PhysicsGetStats(World *w) { return w?(PhysicsStats){w->pairCount,w->contactCount}:(PhysicsStats){0}; }
int PhysicsGetContacts(World *w,PhysicsContact *out,int cap) {
    if(!w || !out || cap<=0) return 0;
    int n=w->contactCount<cap?w->contactCount:cap;
    memcpy(out,w->debug,n*sizeof(*out)); return n;
}
int PhysicsGetImpacts(World *w,PhysicsImpact *out,int cap) { (void)w;(void)out;(void)cap;return 0; }
void PhysicsDebugDraw(World *w) {
    if(!w) return;
    for(int i=0;i<w->contactCount;i++) {
        PhysicsContact c=w->debug[i]; DrawSphere(c.point,0.06f,RED);
        DrawLine3D(c.point,Add(c.point,Mul(c.normal,0.7f)),YELLOW);
    }
}

