#include "internal.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define Rectangle WinRectangle
#define CloseWindow WinCloseWindow
#define ShowCursor WinShowCursor
#include <windows.h>
#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#endif

static void WriteName(FILE *f,const char *name) {
    if(!*name) { fputs("-",f); return; }
    for(int i=0;i<63 && name[i];i++) fprintf(f,"%02x",(unsigned char)name[i]);
}
static bool WriteSlot(FILE *f,Slot *s,int index,int parent) {
    fprintf(f,"%d %d ",index,parent);
    WriteName(f,s->name);
    SETransform t=s->local; BodySpec b=s->body;
    return fprintf(f," %d %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %u %u %u %u %d %d %.9g %.9g %.9g %u %u %d %.9g %.9g %.9g\n",
        s->shape,t.position.x,t.position.y,t.position.z,t.rotation.x,t.rotation.y,t.rotation.z,
        t.scale.x,t.scale.y,t.scale.z,s->color.r,s->color.g,s->color.b,s->color.a,
        b.type,b.shape,b.mass,b.friction,b.restitution,b.layer,b.mask,b.trigger,
        s->velocity.x,s->velocity.y,s->velocity.z)>0;
}
typedef struct { ObjectSpec spec; char name[64]; Shape shape; int index,parent; Vector3 velocity; } Record;
static bool ReadSlot(FILE *f,Record *r) {
    char hex[128]; int shape,body,collider,trigger; unsigned red,g,b,a,layer,mask;
    SETransform t; BodySpec bs; Vector3 v;
    int n=fscanf(f,"%d %d %127s %d %f %f %f %f %f %f %f %f %f %u %u %u %u %d %d %f %f %f %u %u %d %f %f %f",
        &r->index,&r->parent,hex,&shape,&t.position.x,&t.position.y,&t.position.z,
        &t.rotation.x,&t.rotation.y,&t.rotation.z,&t.scale.x,&t.scale.y,&t.scale.z,
        &red,&g,&b,&a,&body,&collider,&bs.mass,&bs.friction,&bs.restitution,&layer,&mask,&trigger,&v.x,&v.y,&v.z);
    if(n!=28 || r->index<1 || r->index>CAP || r->parent<0 || r->parent>CAP ||
       shape<0 || shape>SE_CAPSULE || body<0 || body>BODY_KINEMATIC ||
       collider<0 || collider>SE_CAPSULE || red>255 || g>255 || b>255 || a>255 ||
       (body==BODY_DYNAMIC && (!isfinite(bs.mass) || bs.mass<=0)) || !isfinite(bs.friction) || bs.friction<0 ||
       !isfinite(bs.restitution) || bs.restitution<0 || bs.restitution>1 ||
       !isfinite(t.scale.x) || !isfinite(t.scale.y) || !isfinite(t.scale.z) ||
       t.scale.x<=0 || t.scale.y<=0 || t.scale.z<=0) return false;
    float nums[]={t.position.x,t.position.y,t.position.z,t.rotation.x,t.rotation.y,t.rotation.z,v.x,v.y,v.z};
    for(unsigned i=0;i<sizeof(nums)/sizeof(nums[0]);i++) if(!isfinite(nums[i])) return false;
    if(strcmp(hex,"-")) {
        size_t len=strlen(hex); if(len%2 || len>126) return false;
        for(size_t i=0;i<len;i+=2) {
            char pair[3]={hex[i],hex[i+1],0}, *end;
            unsigned long ch=strtoul(pair,&end,16); if(*end || !ch) return false;
            r->name[i/2]=(char)ch;
        }
    }
    bs.type=(BodyType)body; bs.shape=(Shape)collider;
    if(bs.type!=BODY_DYNAMIC) bs.mass=0.0f;
    bs.layer=layer; bs.mask=mask; bs.trigger=trigger!=0;
    r->shape=(Shape)shape;
    r->spec=(ObjectSpec){r->name,t,(Color){red,g,b,a},bs}; r->velocity=v;
    return true;
}
static bool WriteComponents(FILE *f,World *w,const bool *selected) {
    int count=0;
    for(int k=0;k<COMPONENT_CAP;k++) if(w->components[k].size) count++;
    if(fprintf(f,"SE_COMPONENTS 2 %d\n",count)<0) return false;
    for(int k=0;k<COMPONENT_CAP;k++) {
        ComponentStore *c=&w->components[k]; if(!c->size) continue;
        int n=0;
        for(int i=0;i<CAP;i++) if(c->present[i] && w->slots[i].used && (!selected || selected[i])) n++;
        if(fprintf(f,"%s %u %u %d %d\n",c->name,(unsigned)c->size,c->schemaVersion,c->serialize?1:0,n)<0) return false;
        for(int i=0;i<CAP;i++) if(c->present[i] && w->slots[i].used && (!selected || selected[i])) {
            const char *payload=(const char *)(c->data+i*c->size); size_t len=c->size; char *owned=NULL;
            if(c->serialize) { len=c->serialize(payload,NULL,0,c->serializerUser); if(len>1024*1024) return false; owned=malloc(len+1); if(!owned)return false; if(c->serialize(payload,owned,len+1,c->serializerUser)!=len){free(owned);return false;} payload=owned; }
            if(fprintf(f,"%d %u ",i+1,(unsigned)len)<0){free(owned);return false;}
            for(size_t j=0;j<len;j++) if(fprintf(f,"%02x",(unsigned char)payload[j])<0){free(owned);return false;}
            free(owned); if(fputc('\n',f)==EOF)return false;
        }
    }
    return true;
}
static bool ReadComponents(FILE *f,World *w,Entity *ids) {
    char magic[32],header[96]; int count=0,version=1;
    int got=fscanf(f,"%31s",magic);
    if(got==EOF) return true; /* earlier files have no component section */
    if(got!=1 || strcmp(magic,"SE_COMPONENTS") || !fgets(header,sizeof(header),f)) return false;
    int first=0,second=0; char extra=0;
    int parsed=sscanf(header," %d %d %c",&first,&second,&extra);
    if(parsed==1) { version=1; count=first; }
    else if(parsed==2) { version=first; count=second; }
    else return false;
    if(count<0||count>COMPONENT_CAP)return false;
    for(int k=0;k<count;k++) {
        char name[48]; unsigned size,schema=0; int mode=0,n;
        int fields= version==1 ? fscanf(f,"%47s %u %d",name,&size,&n) : fscanf(f,"%47s %u %u %d %d",name,&size,&schema,&mode,&n);
        if(fields!=(version==1?3:5)||!size||size>4096||n<0||n>CAP||(mode!=0&&mode!=1))return false;
        int type=mode?ComponentRegisterSerializedByName(w,name,size,schema):component.registerType(w,name,size); if(!type)return false;
        for(int j=0;j<n;j++) {
            int index; unsigned len;
            if(version==1) { if(fscanf(f,"%d",&index)!=1) return false; len=size; }
            else if(fscanf(f,"%d %u",&index,&len)!=2||len>1024*1024)return false;
            if(index<1||index>CAP||!ids[index]||(!mode&&len!=size))return false;
            unsigned char *data=component.add(w,ids[index],type); if(!data) return false;
            char *payload=malloc((size_t)len+1); if(!payload)return false;
            for(unsigned b=0;b<len;b++) {
                int hi=fgetc(f);
                if(b==0) { while(hi==' ' || hi=='\n' || hi=='\r' || hi=='\t') hi=fgetc(f); }
                int lo=fgetc(f);
                if(hi==EOF||lo==EOF||!isxdigit((unsigned char)hi)||!isxdigit((unsigned char)lo)){free(payload);return false;}
                char pair[3]={(char)hi,(char)lo,0}; payload[b]=(char)strtoul(pair,NULL,16);
            }
            payload[len]=0;
            if(mode) { ComponentStore *c=&w->components[type-1]; if(!c->deserialize(data,payload,len,schema,c->serializerUser)){free(payload);return false;} }
            else memcpy(data,payload,size);
            free(payload);
        }
    }
    return true;
}
static bool WriteCompoundColliders(FILE *f,World *w,const bool *selected) {
    int count=0;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && (!selected||selected[i])) {
        Entity e=MakeId(w,i); int n=PhysicsGetCompoundColliderCount(w,e);
        for(int j=0;j<n;j++) { PhysicsColliderInfo c; if(PhysicsGetCompoundCollider(w,e,j,&c)) count++; }
    }
    if(fprintf(f,"SE_COLLIDERS 2 %d\n",count)<0) return false;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && (!selected||selected[i])) {
        Entity e=MakeId(w,i); int n=PhysicsGetCompoundColliderCount(w,e);
        for(int j=0;j<n;j++) {
            PhysicsColliderInfo c;
            if(!PhysicsGetCompoundCollider(w,e,j,&c)) continue;
            if(fprintf(f,"%d %d %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %d %d %d %d %.9g %.9g %.9g %u %u",
                i+1,(int)c.type,c.localOffset.x,c.localOffset.y,c.localOffset.z,
                c.localRotation.x,c.localRotation.y,c.localRotation.z,
                c.halfExtents.x,c.halfExtents.y,c.halfExtents.z,c.radius,c.halfSegment,c.vertexCount,
                c.materialOverride,c.densityOverride,c.trigger,c.friction,c.restitution,c.density,c.layer,c.mask)<0) return false;
            for(int k=0;k<c.vertexCount;k++)
                if(fprintf(f," %.9g %.9g %.9g",c.vertices[k].x,c.vertices[k].y,c.vertices[k].z)<0) return false;
            if(fputc('\n',f)==EOF) return false;
        }
    }
    return true;
}
static bool ReadCompoundColliders(FILE *f,World *w,Entity *ids) {
    char magic[32]; int got=fscanf(f,"%31s",magic);
    if(got==EOF) return true;
    int version,count;
    if(got!=1 || strcmp(magic,"SE_COLLIDERS") || fscanf(f,"%d %d",&version,&count)!=2 || (version!=1&&version!=2) || count<0 || count>CAP*8) return false;
    for(int i=0;i<count;i++) {
        int owner,type,vertices;
        PhysicsColliderInfo c={0};
        int gotBase=fscanf(f,"%d %d %f %f %f %f %f %f %f %f %f %f %f %d",
            &owner,&type,&c.localOffset.x,&c.localOffset.y,&c.localOffset.z,
            &c.localRotation.x,&c.localRotation.y,&c.localRotation.z,
            &c.halfExtents.x,&c.halfExtents.y,&c.halfExtents.z,
            &c.radius,&c.halfSegment,&vertices);
        if(gotBase!=14 ||
            owner<1 || owner>CAP || !ids[owner] || type<PHYSICS_COLLIDER_BOX || type>PHYSICS_COLLIDER_CONVEX || vertices<0 || vertices>64 ||
            (type==PHYSICS_COLLIDER_CONVEX ? vertices<4 : vertices!=0)) return false;
        if(version==2) {
            int materialOverride,densityOverride,trigger;
            if(fscanf(f,"%d %d %d %f %f %f %u %u",&materialOverride,&densityOverride,&trigger,
                &c.friction,&c.restitution,&c.density,&c.layer,&c.mask)!=8 ||
                (materialOverride!=0&&materialOverride!=1)||(densityOverride!=0&&densityOverride!=1)||(trigger!=0&&trigger!=1)) return false;
            c.materialOverride=materialOverride!=0; c.densityOverride=densityOverride!=0; c.trigger=trigger!=0;
        }
        c.type=(PhysicsColliderType)type; c.vertexCount=vertices;
        float nums[]={c.localOffset.x,c.localOffset.y,c.localOffset.z,c.localRotation.x,c.localRotation.y,c.localRotation.z,
            c.halfExtents.x,c.halfExtents.y,c.halfExtents.z,c.radius,c.halfSegment};
        for(unsigned k=0;k<sizeof(nums)/sizeof(nums[0]);k++) if(!isfinite(nums[k])) return false;
        if((c.materialOverride&&(c.friction<0||c.restitution<0||c.restitution>1))||(c.densityOverride&&c.density<0)) return false;
        for(int k=0;k<vertices;k++) if(fscanf(f,"%f %f %f",&c.vertices[k].x,&c.vertices[k].y,&c.vertices[k].z)!=3 ||
            !isfinite(c.vertices[k].x)||!isfinite(c.vertices[k].y)||!isfinite(c.vertices[k].z)) return false;
        if(!PhysicsAddColliderInfo(w,ids[owner],&c)) return false;
    }
    return true;
}
static bool WriteRuntimePhysics(FILE *f,World *w,const bool *selected) {
    int count=0;
    for(int i=0;i<CAP;i++) if(w->slots[i].used&&(!selected||selected[i])&&w->slots[i].body.type==BODY_DYNAMIC) {
        Vector3 a=PhysicsGetAngularVelocity(w,MakeId(w,i));
        if(w->slots[i].massOverride||Vector3LengthSqr(a)>0.00000001f) count++;
    }
    if(fprintf(f,"SE_RUNTIME 1 %d\n",count)<0) return false;
    for(int i=0;i<CAP;i++) if(w->slots[i].used&&(!selected||selected[i])&&w->slots[i].body.type==BODY_DYNAMIC) {
        Slot *s=&w->slots[i]; Vector3 a=PhysicsGetAngularVelocity(w,MakeId(w,i));
        if(!s->massOverride&&Vector3LengthSqr(a)<=0.00000001f) continue;
        if(fprintf(f,"%d %d %.9g %.9g %.9g %.9g\n",i+1,s->massOverride,s->targetMass,a.x,a.y,a.z)<0) return false;
    }
    return true;
}
static bool ReadRuntimePhysics(FILE *f,World *w,Entity *ids) {
    char magic[32]; int got=fscanf(f,"%31s",magic); if(got==EOF) return true;
    int version,count;
    if(got!=1||strcmp(magic,"SE_RUNTIME")||fscanf(f,"%d %d",&version,&count)!=2||version!=1||count<0||count>CAP) return false;
    for(int i=0;i<count;i++) {
        int owner,massOverride; float mass; Vector3 a;
        if(fscanf(f,"%d %d %f %f %f %f",&owner,&massOverride,&mass,&a.x,&a.y,&a.z)!=6||
            owner<1||owner>CAP||!ids[owner]||(massOverride!=0&&massOverride!=1)||!isfinite(mass)||
            !isfinite(a.x)||!isfinite(a.y)||!isfinite(a.z)) return false;
        PhysicsAngularVelocity(w,ids[owner],a);
        if(massOverride&&PhysicsSupportsExtended()&&!PhysicsSetMass(w,ids[owner],mass)) return false;
    }
    return true;
}
static int EntityIndex(Entity e) { return (int)(e&65535u)-1; }
static bool WriteJoints(FILE *f,World *w,const bool *selected) {
    PhysicsJointInfo joints[128]; int count=0,total=PhysicsGetJointCount(w);
    for(int i=0;i<total;i++) {
        PhysicsJointInfo j; if(!PhysicsGetJoint(w,i,&j)) return false;
        int a=EntityIndex(j.a),b=EntityIndex(j.b);
        if(a<0||a>=CAP||b<0||b>=CAP||!w->slots[a].used||!w->slots[b].used||
           (selected&&(!selected[a]||!selected[b]))) continue;
        joints[count++]=j;
    }
    if(fprintf(f,"SE_JOINTS 1 %d\n",count)<0) return false;
    for(int i=0;i<count;i++) {
        PhysicsJointInfo j=joints[i];
        if(fprintf(f,"%d %d %d %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %d %d %.9g %.9g %.9g %.9g\n",
            EntityIndex(j.a)+1,EntityIndex(j.b)+1,(int)j.type,
            j.anchorA.x,j.anchorA.y,j.anchorA.z,j.anchorB.x,j.anchorB.y,j.anchorB.z,
            j.axis.x,j.axis.y,j.axis.z,j.length,j.stiffness,j.damping,
            j.limitEnabled,j.motorEnabled,j.lower,j.upper,j.motorSpeed,j.maxMotorForce)<0) return false;
    }
    return true;
}
static bool ReadJoints(FILE *f,World *w,Entity *ids) {
    char magic[32]; int got=fscanf(f,"%31s",magic); if(got==EOF) return true;
    int version,count;
    if(got!=1||strcmp(magic,"SE_JOINTS")||fscanf(f,"%d %d",&version,&count)!=2||version!=1||count<0||count>128) return false;
    for(int i=0;i<count;i++) {
        int a,b,type,limits,motor; PhysicsJointInfo j={0};
        int fields=fscanf(f,"%d %d %d %f %f %f %f %f %f %f %f %f %f %f %f %d %d %f %f %f %f",
            &a,&b,&type,&j.anchorA.x,&j.anchorA.y,&j.anchorA.z,&j.anchorB.x,&j.anchorB.y,&j.anchorB.z,
            &j.axis.x,&j.axis.y,&j.axis.z,&j.length,&j.stiffness,&j.damping,&limits,&motor,
            &j.lower,&j.upper,&j.motorSpeed,&j.maxMotorForce);
        if(fields!=21||a<1||a>CAP||b<1||b>CAP||!ids[a]||!ids[b]||type<0||type>PHYSICS_JOINT_FIXED||
           (limits!=0&&limits!=1)||(motor!=0&&motor!=1)) return false;
        j.type=(PhysicsJointType)type; j.a=ids[a]; j.b=ids[b]; j.limitEnabled=limits!=0; j.motorEnabled=motor!=0;
        float nums[]={j.anchorA.x,j.anchorA.y,j.anchorA.z,j.anchorB.x,j.anchorB.y,j.anchorB.z,j.axis.x,j.axis.y,j.axis.z,
            j.length,j.stiffness,j.damping,j.lower,j.upper,j.motorSpeed,j.maxMotorForce};
        for(unsigned k=0;k<sizeof(nums)/sizeof(nums[0]);k++) if(!isfinite(nums[k])) return false;
        if(!PhysicsAddJointInfo(w,&j)) return false;
    }
    return true;
}
static bool ReplaceSavedFile(const char *temporary,const char *path) {
#ifdef _WIN32
    return MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return rename(temporary,path)==0;
#endif
}
static bool MakeTemporaryPath(const char *path,char *out,size_t capacity) {
    int n=snprintf(out,capacity,"%s.tmp",path);
    return n>0&&(size_t)n<capacity;
}
static bool Save(World *w,const char *path) {
    if(!w || !path) return false;
    char temporary[4096]; if(!MakeTemporaryPath(path,temporary,sizeof(temporary)))return false;
    FILE *f=fopen(temporary,"w"); if(!f) return false;
    int count=0; for(int i=0;i<CAP;i++) if(w->slots[i].used) count++;
    bool ok=fprintf(f,"SE_SCENE 1 %d\n",count)>0;
    for(int i=0;i<CAP && ok;i++) if(w->slots[i].used) {
        Slot *s=&w->slots[i];
        ok=WriteSlot(f,s,i+1,(int)(s->parent&65535u));
    }
    if(ok) ok=WriteComponents(f,w,NULL);
    if(ok) ok=WriteCompoundColliders(f,w,NULL);
    if(ok) ok=WriteRuntimePhysics(f,w,NULL);
    if(ok) ok=WriteJoints(f,w,NULL);
    if(fclose(f)) ok=false;
    if(ok) ok=ReplaceSavedFile(temporary,path);
    if(!ok) remove(temporary);
    return ok;
}
static void LoadError(char *error,size_t capacity,const char *message) {
    if(error&&capacity) snprintf(error,capacity,"%s",message);
}
static World *LoadWithError(const char *path,char *error,size_t capacity) {
    LoadError(error,capacity,"");
    if(!path||!path[0]) { LoadError(error,capacity,"Scene path is empty"); return NULL; }
    FILE *f=fopen(path,"r"); if(!f) { LoadError(error,capacity,"Cannot open scene file"); return NULL; }
    char magic[32]; int version,count;
    bool ok=fscanf(f,"%31s %d %d",magic,&version,&count)==3;
    const char *failure="Scene header is malformed";
    if(ok && strcmp(magic,"SE_SCENE") && strcmp(magic,"SE_TREE")) { ok=false; failure="Scene signature is invalid"; }
    if(ok && version!=1) { ok=false; failure="Scene version is unsupported"; }
    if(ok && (count<0||count>CAP)) { ok=false; failure="Scene object count is invalid"; }
    World *w=ok?WorldCreate():NULL;
    Entity ids[CAP+1]={0}; int parents[CAP+1]={0};
    if(ok&&!w) { ok=false; failure="Could not allocate a world"; }
    for(int i=0;ok && i<count;i++) {
        Record r={0};
        if(!ReadSlot(f,&r) || ids[r.index]) { ok=false; failure="Scene contains an invalid or duplicate object record"; break; }
        ids[r.index]=Spawn(w,r.shape,r.spec); parents[r.index]=r.parent;
        if(!ids[r.index]) { ok=false; failure="Could not create a scene object"; break; }
        GetSlot(w,ids[r.index])->velocity=r.velocity;
    }
    for(int i=1;ok && i<=CAP;i++) if(parents[i])
        if(!(ok=parents[i]<=CAP && ids[parents[i]] && entity.parent(w,ids[i],ids[parents[i]]))) failure="Scene contains an invalid hierarchy";
    if(ok && !(ok=ReadComponents(f,w,ids))) failure="Scene component data is invalid";
    if(ok && !(ok=ReadCompoundColliders(f,w,ids))) failure="Scene collider data is invalid or unsupported";
    if(ok && !(ok=ReadRuntimePhysics(f,w,ids))) failure="Scene runtime physics data is invalid";
    if(ok && !(ok=ReadJoints(f,w,ids))) failure="Scene joint data is invalid or unsupported";
    fclose(f);
    if(!ok) { WorldDestroy(w); LoadError(error,capacity,failure); return NULL; }
    return w;
}
static World *Load(const char *path) { return LoadWithError(path,NULL,0); }
static void MarkTree(World *w,Entity e,bool *selected) {
    if(!GetSlot(w,e)) return;
    int index=(int)(e&65535u)-1; if(selected[index]) return;
    selected[index]=true;
    for(int i=0;i<CAP;i++) if(w->slots[i].used && w->slots[i].parent==e)
        MarkTree(w,MakeId(w,i),selected);
}
static bool SavePrefab(World *w,Entity e,const char *path) {
    if(!GetSlot(w,e) || !path) return false;
    bool selected[CAP]={0}; MarkTree(w,e,selected);
    int count=0; for(int i=0;i<CAP;i++) if(selected[i]) count++;
    char temporary[4096]; if(!MakeTemporaryPath(path,temporary,sizeof(temporary)))return false;
    FILE *f=fopen(temporary,"w"); if(!f) return false;
    /* Root is written first so the loader can identify it. */
    int root=(int)(e&65535u)-1;
    bool ok=fprintf(f,"SE_TREE 1 %d\n",count)>0 && WriteSlot(f,&w->slots[root],root+1,0);
    for(int i=0;i<CAP && ok;i++) if(selected[i] && i!=root)
        ok=WriteSlot(f,&w->slots[i],i+1,(int)(w->slots[i].parent&65535u));
    if(ok) ok=WriteComponents(f,w,selected);
    if(ok) ok=WriteCompoundColliders(f,w,selected);
    if(ok) ok=WriteRuntimePhysics(f,w,selected);
    if(ok) ok=WriteJoints(f,w,selected);
    if(fclose(f)) ok=false;
    if(ok) ok=ReplaceSavedFile(temporary,path);
    if(!ok) remove(temporary);
    return ok;
}
static Entity SpawnPrefab(World *w,const char *path,SETransform t) {
    if(!w || !path) return 0;
    World *tree=Load(path);
    if(!tree) return 0;
    /* Scene loader allocates slots in file order. Root is the first root. */
    Entity map[CAP]={0}, root=0; int needed=0,freeSlots=0;
    for(int i=0;i<CAP;i++) {
        if(tree->slots[i].used) needed++;
        if(!w->slots[i].used && w->slots[i].generation) freeSlots++;
    }
    if(needed>freeSlots || !needed) { WorldDestroy(tree); return 0; }
    int types[COMPONENT_CAP]={0};
    for(int k=0;k<COMPONENT_CAP;k++) if(tree->components[k].size) {
        ComponentStore *source=&tree->components[k];
        if(source->serialize&&source->deserialize)
            types[k]=component.registerSerializableType(w,source->name,source->size,source->schemaVersion,
                source->serialize,source->deserialize,source->serializerUser);
        else types[k]=component.registerType(w,source->name,source->size);
        if(!types[k]) { WorldDestroy(tree); return 0; }
    }
    for(int i=0;i<CAP;i++) if(tree->slots[i].used) {
        Slot *s=&tree->slots[i]; ObjectSpec spec={s->name,s->local,s->color,s->body};
        map[i]=Spawn(w,s->shape,spec);
        if(!map[i]) { if(root) entity.destroy(w,root); WorldDestroy(tree); return 0; }
        if(!root) { root=map[i]; GetSlot(w,root)->local=t; }
        for(int k=0;k<COMPONENT_CAP;k++) if(types[k] && tree->components[k].present[i]) {
            void *dst=component.add(w,map[i],types[k]);
            if(dst) memcpy(dst,tree->components[k].data+i*tree->components[k].size,tree->components[k].size);
        }
    }
    for(int i=0;i<CAP;i++) if(map[i] && tree->slots[i].parent) {
        int p=(int)(tree->slots[i].parent&65535u)-1;
        if(p>=0 && p<CAP) entity.parent(w,map[i],map[p]);
    }
    for(int i=0;i<CAP;i++) if(map[i]) {
        int n=PhysicsGetCompoundColliderCount(tree,MakeId(tree,i));
        for(int j=0;j<n;j++) {
            PhysicsColliderInfo info;
            if(!PhysicsGetCompoundCollider(tree,MakeId(tree,i),j,&info)) continue;
            if(!PhysicsAddColliderInfo(w,map[i],&info)) {
                entity.destroy(w,root); WorldDestroy(tree); return 0;
            }
        }
    }
    for(int i=0;i<CAP;i++) if(map[i]&&tree->slots[i].body.type==BODY_DYNAMIC) {
        Slot *src=&tree->slots[i]; Vector3 angular=PhysicsGetAngularVelocity(tree,MakeId(tree,i));
        PhysicsAngularVelocity(w,map[i],angular);
        if(src->massOverride&&!PhysicsSetMass(w,map[i],src->targetMass)) { entity.destroy(w,root); WorldDestroy(tree); return 0; }
    }
    for(int i=0;i<PhysicsGetJointCount(tree);i++) {
        PhysicsJointInfo info; if(!PhysicsGetJoint(tree,i,&info)) continue;
        int a=EntityIndex(info.a),b=EntityIndex(info.b);
        if(a<0||a>=CAP||b<0||b>=CAP||!map[a]||!map[b]) continue;
        info.a=map[a]; info.b=map[b];
        if(!PhysicsAddJointInfo(w,&info)) { entity.destroy(w,root); WorldDestroy(tree); return 0; }
    }
    WorldDestroy(tree); return root;
}
const SceneModule scene={Save,Load,LoadWithError};
const PrefabModule prefab={SavePrefab,SpawnPrefab};
