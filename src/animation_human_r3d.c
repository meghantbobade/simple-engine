#include "se/animation/human.h"
#include "se/animation/graph.h"
#include "se/world.h"
#include <r3d/r3d.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

typedef struct {
    unsigned clip;
    float weight,speed;
    bool masked,loop;
    int boneCount;
    R3D_BoneMask mask;
    Transform *referencePose;
    R3D_AnimationTreeNode *animationNode,*addNode;
} AdditiveLayer;
typedef struct { int upper,lower,end; Vector3 target,pole,endAxis,endNormal; float weight,error,endOrientationWeight; bool enabled,orientEnd; } IKChain;
typedef struct {
    unsigned chain;
    float groundY,plantHeight,releaseHeight,maxSpeed,weight,baseWeight;
    bool locked,hasPrevious;
    Vector3 previousModel,anchorWorld,surfaceNormal;
} FootLock;

struct SEHumanRuntime {
    R3D_Model model;
    R3D_AnimationLib lib;
    R3D_AnimationTree tree;
    R3D_AnimationTreeNode *sw,*clips[256],*baseRoot;
    bool valid,rootEnabled;
    Transform rootDelta;
    SEHumanAnimationEvent event;
    void *eventData;
    unsigned mappedJoints,unmappedJoints;
    struct { unsigned a,b; R3D_AnimationTreeNode *node; } blendCache[512];
    unsigned blendCacheCount;
    struct { unsigned a,b,c; R3D_AnimationTreeNode *node,*pair; } blend3Cache[256];
    unsigned blend3CacheCount;
    AdditiveLayer layers[8];
    unsigned layerCount;
    IKChain ikChains[8];
    unsigned ikCount;
    FootLock footLocks[8];
    unsigned footLockCount;
    bool phaseSync;
    float syncPhase,syncRate;
    unsigned syncClips[SE_BLEND2D_MAX_POINTS],syncClipCount;
};

typedef struct { Vector3 t,s; Quaternion r; } BindTRS;

static void SetError(SEHumanReport *r,const char *text) {
    if(r) snprintf(r->message,sizeof(r->message),"%s",text);
}

static BindTRS GetBindTRS(Matrix m) {
    BindTRS b;
    MatrixDecompose(m,&b.t,&b.r,&b.s);
    return b;
}

static bool MapBoneName(const char *source,const R3D_Skeleton *target,
                        const SERetargetOverride *overrides,unsigned overrideCount,
                        int *targetIndex) {
    const char *name=source;
    for(unsigned i=0;i<overrideCount;i++) {
        if(overrides[i].sourceJoint && overrides[i].targetJoint &&
           strcmp(source,overrides[i].sourceJoint)==0) {
            name=overrides[i].targetJoint;
            break;
        }
    }
    *targetIndex=R3D_GetSkeletonBoneIndex(*target,name);
    return *targetIndex>=0;
}

static int JointRole(const char *name,int *side) {
    char lower[128]; size_t n=strlen(name); if(n>=sizeof(lower)) n=sizeof(lower)-1;
    for(size_t i=0;i<n;i++) lower[i]=(char)tolower((unsigned char)name[i]);
    lower[n]=0;
    if(side) {
        if(strstr(lower,"left")||strstr(lower,"_l")||strstr(lower,".l")) *side=-1;
        else if(strstr(lower,"right")||strstr(lower,"_r")||strstr(lower,".r")) *side=1;
        else *side=0;
    }
    if(strstr(lower,"root")) return 1;
    if(strstr(lower,"pelvis")||strstr(lower,"hips")||strstr(lower,"hip")) return 2;
    if(strstr(lower,"spine")||strstr(lower,"chest")||strstr(lower,"torso")) return 3;
    if(strstr(lower,"neck")||strstr(lower,"head")) return 4;
    if(strstr(lower,"arm")||strstr(lower,"hand")||strstr(lower,"finger")) return 5;
    if(strstr(lower,"leg")||strstr(lower,"thigh")||strstr(lower,"calf")||strstr(lower,"foot")||strstr(lower,"toe")) return 6;
    return 0;
}

static void RetargetTrack3(R3D_AnimationTrack *track,BindTRS src,BindTRS dst,int property) {
    if(!track->values || track->count<=0) return;
    Vector3 *values=(Vector3*)track->values;
    for(int i=0;i<track->count;i++) {
        if(property==0) {
            values[i].x=dst.t.x+(values[i].x-src.t.x)*(fabsf(src.s.x)>1e-7f?dst.s.x/src.s.x:1);
            values[i].y=dst.t.y+(values[i].y-src.t.y)*(fabsf(src.s.y)>1e-7f?dst.s.y/src.s.y:1);
            values[i].z=dst.t.z+(values[i].z-src.t.z)*(fabsf(src.s.z)>1e-7f?dst.s.z/src.s.z:1);
        } else {
            values[i].x=values[i].x*(fabsf(src.s.x)>1e-7f?dst.s.x/src.s.x:1);
            values[i].y=values[i].y*(fabsf(src.s.y)>1e-7f?dst.s.y/src.s.y:1);
            values[i].z=values[i].z*(fabsf(src.s.z)>1e-7f?dst.s.z/src.s.z:1);
        }
    }
}

static bool RetargetLibrary(SEHumanRuntime *x,const R3D_Skeleton *source,
                            const SERetargetOverride *overrides,unsigned overrideCount,
                            const SERetargetProfile *profile,
                            SEHumanReport *report) {
    if(source->boneCount<=0 || source->boneCount>4096) {
        SetError(report,"Animation source has no usable skeleton");
        return false;
    }
    int *map=malloc((size_t)source->boneCount*sizeof(*map));
    if(!map) { SetError(report,"Out of memory while mapping skeletons"); return false; }
    bool *used=calloc((size_t)x->model.skeleton.boneCount,sizeof(*used));
    if(!used) { free(map); SetError(report,"Out of memory while validating skeleton mappings"); return false; }
    for(int i=0;i<source->boneCount;i++) {
        const char *name=source->bones[i].name;
        bool found=false;
        if(profile) for(unsigned j=0;j<profile->jointCount;j++) {
            const SERetargetJointMap *m=&profile->joints[j];
            if(m->sourceJoint&&m->targetJoint&&strcmp(name,m->sourceJoint)==0) {
                map[i]=R3D_GetSkeletonBoneIndex(x->model.skeleton,m->targetJoint); found=map[i]>=0; break;
            }
        }
        if(!found) found=MapBoneName(name,&x->model.skeleton,overrides,overrideCount,&map[i]);
        if(!found) {
            map[i]=-1; x->unmappedJoints++;
        } else {
            if(used[map[i]] && report) report->duplicateTargetMappings++;
            used[map[i]]=true; x->mappedJoints++;
            if(profile && report) {
                const char *targetName=x->model.skeleton.bones[map[i]].name; int sourceSide=0,targetSide=0;
                int sourceRole=JointRole(name,&sourceSide),targetRole=JointRole(targetName,&targetSide);
                if((sourceRole&&targetRole&&sourceRole!=targetRole)||(sourceSide&&targetSide&&sourceSide!=targetSide))
                    report->suspiciousMappings++;
            }
        }
    }
    if(x->mappedJoints==0) {
        free(used); free(map); SetError(report,"No source joints matched the target rig; add retarget mappings"); return false;
    }
    for(int ai=0;ai<x->lib.count;ai++) {
        R3D_Animation *anim=&x->lib.animations[ai];
        int kept=0;
        for(int ci=0;ci<anim->channelCount;ci++) if(anim->channels[ci].boneIndex>=0 &&
            anim->channels[ci].boneIndex<source->boneCount &&
            map[anim->channels[ci].boneIndex]>=0) kept++;
        R3D_AnimationChannel *channels=kept?calloc((size_t)kept,sizeof(*channels)):NULL;
        if(kept && !channels) { free(used); free(map); SetError(report,"Out of memory while retargeting clips"); return false; }
        int out=0;
        for(int ci=0;ci<anim->channelCount;ci++) {
            R3D_AnimationChannel c=anim->channels[ci];
            int srcIndex=c.boneIndex;
            if(srcIndex<0 || srcIndex>=source->boneCount || map[srcIndex]<0) {
                free((void*)c.translation.times); free((void*)c.translation.values);
                free((void*)c.rotation.times); free((void*)c.rotation.values);
                free((void*)c.scale.times); free((void*)c.scale.values);
                continue;
            }
            BindTRS sb=GetBindTRS(source->localBind[srcIndex]);
            BindTRS tb=GetBindTRS(x->model.skeleton.localBind[map[srcIndex]]);
            const SERetargetJointMap *jm=NULL;
            if(profile) for(unsigned j=0;j<profile->jointCount;j++)
                if(profile->joints[j].sourceJoint&&strcmp(profile->joints[j].sourceJoint,source->bones[srcIndex].name)==0) { jm=&profile->joints[j]; break; }
            if(c.translation.values) RetargetTrack3(&c.translation,sb,tb,0);
            if(c.translation.values) {
                float scale=1.0f;
                if(profile&&profile->sourceRoot&&strcmp(profile->sourceRoot,source->bones[srcIndex].name)==0&&profile->rootTranslationScale>0) scale=profile->rootTranslationScale;
                else if(profile&&profile->sourcePelvis&&strcmp(profile->sourcePelvis,source->bones[srcIndex].name)==0&&profile->pelvisTranslationScale>0) scale=profile->pelvisTranslationScale;
                Vector3 cs=jm?jm->translationScale:(Vector3){1,1,1};
                if(fabsf(cs.x)+fabsf(cs.y)+fabsf(cs.z)<1e-8f) cs=(Vector3){1,1,1};
                Vector3 *v=(Vector3*)c.translation.values;
                for(int k=0;k<c.translation.count;k++) { v[k].x*=scale*cs.x; v[k].y*=scale*cs.y; v[k].z*=scale*cs.z; }
            }
            if(c.scale.values) RetargetTrack3(&c.scale,sb,tb,1);
            if(c.rotation.values) {
                Quaternion offset=QuaternionMultiply(tb.r,QuaternionInvert(sb.r));
                Quaternion *values=(Quaternion*)c.rotation.values;
                Quaternion correction=jm?jm->axisCorrection:(Quaternion){0,0,0,1};
                float cn=correction.x*correction.x+correction.y*correction.y+correction.z*correction.z+correction.w*correction.w;
                if(cn<1e-8f) correction=(Quaternion){0,0,0,1};
                if(profile&&profile->sourceRoot&&strcmp(profile->sourceRoot,source->bones[srcIndex].name)==0) {
                    Quaternion rootQ=profile->rootOrientation;
                    float rn=rootQ.x*rootQ.x+rootQ.y*rootQ.y+rootQ.z*rootQ.z+rootQ.w*rootQ.w;
                    if(rn<1e-8f) rootQ=(Quaternion){0,0,0,1};
                    correction=QuaternionMultiply(correction,rootQ);
                }
                float qn=correction.x*correction.x+correction.y*correction.y+correction.z*correction.z+correction.w*correction.w;
                if(qn<1e-8f) correction=(Quaternion){0,0,0,1};
                for(int k=0;k<c.rotation.count;k++) values[k]=QuaternionNormalize(QuaternionMultiply(correction,QuaternionMultiply(offset,values[k])));
            }
            c.boneIndex=map[srcIndex];
            channels[out++]=c;
        }
        free(anim->channels); anim->channels=channels; anim->channelCount=kept;
        anim->boneCount=x->model.skeleton.boneCount;
    }
    free(used); free(map);
    if(report) { report->mappedJoints=x->mappedJoints; report->unmappedJoints=x->unmappedJoints; }
    return true;
}

static void RuntimeEvent(R3D_AnimationPlayer *p,R3D_AnimationEvent e,int clip,void *u) {
    (void)p;
    SEHumanRuntime *x=u;
    if(x && x->event) x->event((unsigned)clip,e==R3D_ANIM_EVENT_LOOPED,x->eventData);
}

static Vector3 SampleVectorTrack(R3D_AnimationTrack t,float time,Vector3 fallback) {
    if(!t.values || t.count<=0) return fallback;
    const Vector3 *v=(const Vector3*)t.values;
    if(t.count==1 || time<=t.times[0]) return v[0];
    if(time>=t.times[t.count-1]) return v[t.count-1];
    int i=0; while(i+1<t.count && time>t.times[i+1]) i++;
    float span=t.times[i+1]-t.times[i];
    float f=span>1e-8f?(time-t.times[i])/span:0;
    return Vector3Lerp(v[i],v[i+1],f);
}
static Quaternion SampleRotationTrack(R3D_AnimationTrack t,float time,Quaternion fallback) {
    if(!t.values || t.count<=0) return fallback;
    const Quaternion *v=(const Quaternion*)t.values;
    if(t.count==1 || time<=t.times[0]) return v[0];
    if(time>=t.times[t.count-1]) return v[t.count-1];
    int i=0; while(i+1<t.count && time>t.times[i+1]) i++;
    float span=t.times[i+1]-t.times[i];
    float f=span>1e-8f?(time-t.times[i])/span:0;
    return QuaternionNormalize(QuaternionSlerp(v[i],v[i+1],f));
}
static void AdditiveEval(const R3D_Animation *anim,R3D_AnimationState state,int bone,Transform *out,void *user) {
    (void)anim; (void)state;
    AdditiveLayer *layer=(AdditiveLayer*)user;
    if(!layer || bone<0 || bone>=layer->boneCount) return;
    Transform ref=layer->referencePose[bone];
    out->translation=Vector3Subtract(out->translation,ref.translation);
    out->rotation=(Quaternion){out->rotation.x-ref.rotation.x,out->rotation.y-ref.rotation.y,
                               out->rotation.z-ref.rotation.z,out->rotation.w-ref.rotation.w};
    out->scale=Vector3Subtract(out->scale,ref.scale);
}
static bool ApplyLayerStack(SEHumanRuntime *x) {
    R3D_AnimationTreeNode *root=x->baseRoot;
    for(unsigned i=0;i<x->layerCount;i++) {
        AdditiveLayer *l=&x->layers[i];
        if(!R3D_AddAnimationNode(l->addNode,root,0) || !R3D_AddAnimationNode(l->addNode,l->animationNode,1)) return false;
        R3D_SetAdd2NodeParams(l->addNode,(R3D_Add2NodeParams){l->masked?&l->mask:NULL,l->weight});
        root=l->addNode;
    }
    R3D_AddRootAnimationNode(&x->tree,root);
    return true;
}
static Vector3 MatrixPosition(Matrix m) { return (Vector3){m.m12,m.m13,m.m14}; }
static void RecomputeIKModelPose(SEHumanRuntime *x) {
    const R3D_Skeleton skeleton=x->model.skeleton;
    for(int bone=0;bone<skeleton.boneCount;bone++) {
        int parent=skeleton.bones[bone].parent;
        Matrix parentPose=parent>=0?x->tree.player.modelPose[parent]:skeleton.rootBind;
        x->tree.player.modelPose[bone]=MatrixMultiply(x->tree.player.localPose[bone],parentPose);
    }
}
static bool FiniteVector(Vector3 v) { return isfinite(v.x)&&isfinite(v.y)&&isfinite(v.z); }
static bool RotateJointToward(SEHumanRuntime *x,int bone,Vector3 from,Vector3 to,float weight) {
    if(Vector3LengthSqr(from)<1e-10f || Vector3LengthSqr(to)<1e-10f || weight<=0) return false;
    Quaternion correction=QuaternionFromVector3ToVector3(Vector3Normalize(from),Vector3Normalize(to));
    correction=QuaternionSlerp((Quaternion){0,0,0,1},correction,fminf(1,weight));
    int parent=x->model.skeleton.bones[bone].parent;
    Matrix parentPose=parent>=0?x->tree.player.modelPose[parent]:x->model.skeleton.rootBind;
    Vector3 globalT,globalS; Quaternion globalR;
    MatrixDecompose(x->tree.player.modelPose[bone],&globalT,&globalR,&globalS);
    Matrix desiredRot=MatrixMultiply(QuaternionToMatrix(globalR),QuaternionToMatrix(correction));
    Matrix desiredGlobal=MatrixMultiply(MatrixMultiply(MatrixScale(globalS.x,globalS.y,globalS.z),desiredRot),
        MatrixTranslate(globalT.x,globalT.y,globalT.z));
    Matrix desiredLocal=MatrixMultiply(desiredGlobal,MatrixInvert(parentPose));
    x->tree.player.localPose[bone]=desiredLocal;
    RecomputeIKModelPose(x);
    return true;
}
static float RefineIKJoint(SEHumanRuntime *x,const IKChain *ik,int bone,float weight) {
    Matrix original=x->tree.player.localPose[bone],best=original;
    Vector3 origin=MatrixPosition(x->tree.player.modelPose[bone]);
    Vector3 end=MatrixPosition(x->tree.player.modelPose[ik->end]);
    Vector3 from=Vector3Subtract(end,origin),to=Vector3Subtract(ik->target,origin);
    float bestError=Vector3Distance(end,ik->target);
    const float steps[]={1.0f,0.5f,0.25f,0.125f};
    for(unsigned i=0;i<sizeof(steps)/sizeof(steps[0]);i++) {
        x->tree.player.localPose[bone]=original;
        RecomputeIKModelPose(x);
        if(!RotateJointToward(x,bone,from,to,weight*steps[i])) continue;
        end=MatrixPosition(x->tree.player.modelPose[ik->end]);
        float error=Vector3Distance(end,ik->target);
        if(error+1e-6f<bestError) { bestError=error;best=x->tree.player.localPose[bone]; }
    }
    x->tree.player.localPose[bone]=best;
    RecomputeIKModelPose(x);
    return bestError;
}
static void ApplyIK(SEHumanRuntime *x) {
    for(unsigned i=0;i<x->ikCount;i++) {
        IKChain *ik=&x->ikChains[i]; if(!ik->enabled || ik->weight<=0) continue;
        Vector3 a=MatrixPosition(x->tree.player.modelPose[ik->upper]);
        Vector3 b=MatrixPosition(x->tree.player.modelPose[ik->lower]);
        Vector3 c=MatrixPosition(x->tree.player.modelPose[ik->end]);
        float l1=Vector3Distance(a,b),l2=Vector3Distance(b,c);
        if(l1<1e-5f||l2<1e-5f) { ik->error=INFINITY; continue; }
        Vector3 delta=Vector3Subtract(ik->target,a); float distance=Vector3Length(delta);
        if(distance<1e-6f) { ik->error=Vector3Distance(c,ik->target); continue; }
        Vector3 direction=Vector3Scale(delta,1.0f/distance);
        float minReach=fabsf(l1-l2)+1e-5f,maxReach=fmaxf(minReach,l1+l2-1e-5f);
        float reach=fminf(maxReach,fmaxf(minReach,distance));
        Vector3 target=Vector3Add(a,Vector3Scale(direction,reach));
        Vector3 pole=Vector3Subtract(ik->pole,Vector3Scale(direction,Vector3DotProduct(ik->pole,direction)));
        if(Vector3LengthSqr(pole)<1e-8f) {
            Vector3 axis=fabsf(direction.y)<0.9f?(Vector3){0,1,0}:(Vector3){1,0,0};
            pole=Vector3CrossProduct(direction,axis);
        }
        pole=Vector3Normalize(pole);
        float along=(l1*l1-l2*l2+reach*reach)/(2.0f*reach);
        float height=sqrtf(fmaxf(0,l1*l1-along*along));
        Vector3 elbow=Vector3Add(a,Vector3Add(Vector3Scale(direction,along),Vector3Scale(pole,height)));
        RotateJointToward(x,ik->upper,Vector3Subtract(b,a),Vector3Subtract(elbow,a),ik->weight);
        b=MatrixPosition(x->tree.player.modelPose[ik->lower]);
        c=MatrixPosition(x->tree.player.modelPose[ik->end]);
        RotateJointToward(x,ik->lower,Vector3Subtract(c,b),Vector3Subtract(target,b),ik->weight);
        for(int iteration=0;iteration<12;iteration++) {
            float before=Vector3Distance(MatrixPosition(x->tree.player.modelPose[ik->end]),ik->target);
            RefineIKJoint(x,ik,ik->lower,ik->weight);
            RefineIKJoint(x,ik,ik->upper,ik->weight);
            ik->error=Vector3Distance(MatrixPosition(x->tree.player.modelPose[ik->end]),ik->target);
            if(ik->error<0.005f || before-ik->error<1e-5f) break;
        }
        if(ik->orientEnd&&ik->endOrientationWeight>0) {
            Matrix em=x->tree.player.modelPose[ik->end]; Vector3 et,es; Quaternion er;
            MatrixDecompose(em,&et,&er,&es);
            Vector3 currentAxis=Vector3RotateByQuaternion(Vector3Normalize(ik->endAxis),er);
            RotateJointToward(x,ik->end,currentAxis,ik->endNormal,ik->endOrientationWeight);
        }
    }
    if(x->ikCount) R3D_UploadAnimationPose(&x->tree.player);
}

static bool BuildTree(SEHumanRuntime *x,SEHumanReport *report) {
    R3D_AnimationPlayer p=R3D_LoadAnimationPlayer(x->model.skeleton,x->lib);
    if(!R3D_IsAnimationPlayerValid(p)) { SetError(report,"Cannot create animation player for target rig"); return false; }
    x->tree=R3D_LoadAnimationTree(p,1024);
    if(!x->tree.nodePool) { R3D_UnloadAnimationPlayer(p); SetError(report,"Cannot create animation tree"); return false; }
    x->sw=R3D_CreateSwitchNode(&x->tree,x->lib.count,(R3D_SwitchNodeParams){false,0,0});
    if(!x->sw) { SetError(report,"Cannot create clip switch node"); return false; }
    for(int i=0;i<x->lib.count;i++) {
        R3D_AnimationNodeParams a={0};
        snprintf(a.name,sizeof(a.name),"%s",x->lib.animations[i].name);
        a.state=(R3D_AnimationState){0,1,false,true};
        x->clips[i]=R3D_CreateAnimationNode(&x->tree,a);
        if(!x->clips[i] || !R3D_AddAnimationNode(x->sw,x->clips[i],i)) {
            SetError(report,"Cannot add retargeted clip to animation tree"); return false;
        }
    }
    x->baseRoot=x->sw;
    R3D_AddRootAnimationNode(&x->tree,x->baseRoot);
    return true;
}

static R3D_AnimationTreeNode *GetBlendNode(SEHumanRuntime *x,unsigned a,unsigned b) {
    if(a>b) { unsigned t=a; a=b; b=t; }
    for(unsigned i=0;i<x->blendCacheCount;i++)
        if(x->blendCache[i].a==a && x->blendCache[i].b==b) return x->blendCache[i].node;
    if(x->blendCacheCount>=512) return NULL;
    R3D_AnimationTreeNode *node=R3D_CreateBlend2Node(&x->tree,(R3D_Blend2NodeParams){0});
    if(!node || !R3D_AddAnimationNode(node,x->clips[a],0) || !R3D_AddAnimationNode(node,x->clips[b],1)) return NULL;
    x->blendCache[x->blendCacheCount].a=a;
    x->blendCache[x->blendCacheCount].b=b;
    x->blendCache[x->blendCacheCount++].node=node;
    return node;
}

bool se_human_runtime_blend1d(SEHumanRuntime *x,const unsigned *clips,const float *positions,
                              unsigned count,float value,bool loop,float speed) {
    if(!x || !x->valid || !clips || !positions || count<2 || count>64 || !isfinite(value)) return false;
    x->phaseSync=false;
    for(unsigned i=0;i<count;i++) {
        if(clips[i]>=(unsigned)x->lib.count || !isfinite(positions[i])) return false;
        if(i && positions[i]<=positions[i-1]) return false;
    }
    unsigned i=0;
    if(value>=positions[count-1]) i=count-2;
    else if(value>positions[0]) while(i+1<count && value>positions[i+1]) i++;
    R3D_AnimationTreeNode *blend=GetBlendNode(x,clips[i],clips[i+1]);
    if(!blend) return false;
    for(unsigned k=0;k<2;k++) {
        unsigned clip=clips[i+k];
        R3D_AnimationNodeParams p=R3D_GetAnimationNodeParams(x->clips[clip]);
        p.state.loop=loop; p.state.speed=speed; p.state.play=true;
        R3D_SetAnimationNodeParams(x->clips[clip],p);
    }
    float weight=fminf(1.0f,fmaxf(0.0f,(value-positions[i])/(positions[i+1]-positions[i])));
    R3D_SetBlend2NodeParams(blend,(R3D_Blend2NodeParams){NULL,weight});
    x->baseRoot=blend;
    return ApplyLayerStack(x);
}

static bool ConfigurePhaseSync(SEHumanRuntime *x,const unsigned *clips,unsigned count,float rate) {
    if(!x||!x->valid||!clips||!count||count>SE_BLEND2D_MAX_POINTS||!isfinite(rate)||rate<=0) return false;
    unsigned unique[SE_BLEND2D_MAX_POINTS],uniqueCount=0;
    for(unsigned i=0;i<count;i++) {
        if(clips[i]>=(unsigned)x->lib.count) return false;
        bool seen=false; for(unsigned j=0;j<uniqueCount;j++) if(unique[j]==clips[i]) seen=true;
        if(!seen) unique[uniqueCount++]=clips[i];
    }
    bool same=uniqueCount==x->syncClipCount&&fabsf(rate-x->syncRate)<1e-6f;
    for(unsigned i=0;same&&i<uniqueCount;i++) if(unique[i]!=x->syncClips[i]) same=false;
    if(!same) x->syncPhase=0;
    memcpy(x->syncClips,unique,uniqueCount*sizeof(*unique));
    x->syncClipCount=uniqueCount; x->syncRate=rate;
    x->phaseSync=true; return true;
}
bool se_human_runtime_blend1d_sync(SEHumanRuntime *x,const unsigned *clips,const float *positions,
    unsigned count,float value,bool loop,float cyclesPerSecond) {
    if(!se_human_runtime_blend1d(x,clips,positions,count,value,loop,1.0f)) return false;
    return ConfigurePhaseSync(x,clips,count,cyclesPerSecond);
}

static bool Blend2DWeights(const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,
    float *weights,unsigned *triangleOut) {
    if(!points||!triangles||!weights||pointCount<3||pointCount>SE_BLEND2D_MAX_POINTS||
       triangleCount==0||triangleCount>SE_BLEND2D_MAX_TRIANGLES||!isfinite(value.x)||!isfinite(value.y)) return false;
    for(unsigned i=0;i<pointCount;i++) weights[i]=0;
    float best=INFINITY,bestW[3]={0}; unsigned bestTri=0;
    for(unsigned ti=0;ti<triangleCount;ti++) {
        SEBlendTriangle2D t=triangles[ti];
        if(t.a>=pointCount||t.b>=pointCount||t.c>=pointCount||t.a==t.b||t.b==t.c||t.c==t.a) continue;
        Vector2 a=points[t.a].position,b=points[t.b].position,c=points[t.c].position;
        float den=(b.y-c.y)*(a.x-c.x)+(c.x-b.x)*(a.y-c.y);
        if(fabsf(den)<1e-8f) continue;
        float wa=((b.y-c.y)*(value.x-c.x)+(c.x-b.x)*(value.y-c.y))/den;
        float wb=((c.y-a.y)*(value.x-c.x)+(a.x-c.x)*(value.y-c.y))/den;
        float wc=1.0f-wa-wb;
        if(wa>=-1e-6f&&wb>=-1e-6f&&wc>=-1e-6f) {
            weights[t.a]=fmaxf(0,wa); weights[t.b]=fmaxf(0,wb); weights[t.c]=fmaxf(0,wc);
            float sum=weights[t.a]+weights[t.b]+weights[t.c];
            if(sum>1e-8f) { weights[t.a]/=sum;weights[t.b]/=sum;weights[t.c]/=sum; if(triangleOut)*triangleOut=ti;return true; }
        }
        Vector2 v[3]={a,b,c};
        for(int edge=0;edge<3;edge++) {
            int j=(edge+1)%3; float dx=v[j].x-v[edge].x,dy=v[j].y-v[edge].y;
            float length=dx*dx+dy*dy; if(length<1e-10f) continue;
            float f=((value.x-v[edge].x)*dx+(value.y-v[edge].y)*dy)/length;
            f=fminf(1,fmaxf(0,f)); float px=v[edge].x+f*dx,py=v[edge].y+f*dy;
            float ex=value.x-px,ey=value.y-py,dist=ex*ex+ey*ey;
            if(dist<best) { best=dist;bestTri=ti;bestW[0]=bestW[1]=bestW[2]=0;bestW[edge]=1-f;bestW[j]=f; }
        }
    }
    if(!isfinite(best)) return false;
    SEBlendTriangle2D t=triangles[bestTri];
    weights[t.a]=bestW[0]; weights[t.b]=bestW[1]; weights[t.c]=bestW[2];
    if(triangleOut) *triangleOut=bestTri;
    return true;
}
bool se_animation_blend2d_weights(const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,float *weights) {
    return Blend2DWeights(points,pointCount,triangles,triangleCount,value,weights,NULL);
}
static R3D_AnimationTreeNode *GetBlend3Node(SEHumanRuntime *x,unsigned a,unsigned b,unsigned c,
    R3D_AnimationTreeNode **pairOut) {
    for(unsigned i=0;i<x->blend3CacheCount;i++) {
        if(x->blend3Cache[i].a==a&&x->blend3Cache[i].b==b&&x->blend3Cache[i].c==c) {
            if(pairOut) *pairOut=x->blend3Cache[i].pair;
            return x->blend3Cache[i].node;
        }
    }
    if(x->blend3CacheCount>=256) return NULL;
    R3D_AnimationTreeNode *pair=GetBlendNode(x,a,b);
    R3D_AnimationTreeNode *node=R3D_CreateBlend2Node(&x->tree,(R3D_Blend2NodeParams){0});
    if(!pair||!node||!R3D_AddAnimationNode(node,pair,0)||!R3D_AddAnimationNode(node,x->clips[c],1)) return NULL;
    unsigned i=x->blend3CacheCount++;
    x->blend3Cache[i].a=a;x->blend3Cache[i].b=b;x->blend3Cache[i].c=c;
    x->blend3Cache[i].pair=pair;x->blend3Cache[i].node=node;
    if(pairOut) *pairOut=pair;
    return node;
}
bool se_human_runtime_blend2d(SEHumanRuntime *x,const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,bool loop,float speed) {
    if(!x||!x->valid||!points||!triangles||!isfinite(speed)) return false;
    x->phaseSync=false;
    float weights[SE_BLEND2D_MAX_POINTS]; unsigned ti=0;
    if(!Blend2DWeights(points,pointCount,triangles,triangleCount,value,weights,&ti)) return false;
    SEBlendTriangle2D t=triangles[ti];
    unsigned ids[3]={t.a,t.b,t.c},clips[3]={points[t.a].clip,points[t.b].clip,points[t.c].clip};
    for(int i=0;i<3;i++) if(clips[i]>=(unsigned)x->lib.count) return false;
    if(clips[0]==clips[1]&&clips[1]==clips[2]) {
        R3D_AnimationNodeParams p=R3D_GetAnimationNodeParams(x->clips[clips[0]]);
        p.state.loop=loop;p.state.speed=speed;p.state.play=true;
        R3D_SetAnimationNodeParams(x->clips[clips[0]],p);x->baseRoot=x->clips[clips[0]];
        return ApplyLayerStack(x);
    }
    float wa=weights[ids[0]],wb=weights[ids[1]],wc=weights[ids[2]],sum=wa+wb;
    float pairWeight=sum>1e-8f?wb/sum:0;
    if(clips[0]>clips[1]) pairWeight=sum>1e-8f?wa/sum:0;
    R3D_AnimationTreeNode *pair=NULL,*blend=GetBlend3Node(x,clips[0],clips[1],clips[2],&pair);
    if(!blend||!pair) return false;
    for(int i=0;i<3;i++) {
        R3D_AnimationNodeParams p=R3D_GetAnimationNodeParams(x->clips[clips[i]]);
        p.state.loop=loop;p.state.speed=speed;p.state.play=true;R3D_SetAnimationNodeParams(x->clips[clips[i]],p);
    }
    R3D_SetBlend2NodeParams(pair,(R3D_Blend2NodeParams){NULL,pairWeight});
    R3D_SetBlend2NodeParams(blend,(R3D_Blend2NodeParams){NULL,wc});
    x->baseRoot=blend; return ApplyLayerStack(x);
}
bool se_human_runtime_blend2d_sync(SEHumanRuntime *x,const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,bool loop,float cyclesPerSecond) {
    if(!se_human_runtime_blend2d(x,points,pointCount,triangles,triangleCount,value,loop,1.0f)) return false;
    if(pointCount>SE_BLEND2D_MAX_POINTS) return false;
    unsigned clips[SE_BLEND2D_MAX_POINTS]; for(unsigned i=0;i<pointCount;i++) clips[i]=points[i].clip;
    return ConfigurePhaseSync(x,clips,pointCount,cyclesPerSecond);
}

int se_human_runtime_additive_layer(SEHumanRuntime *x,unsigned clip,float weight,float referenceTime,
                                    const char *const *jointNames,unsigned jointCount) {
    if(!x||!x->valid||clip>=(unsigned)x->lib.count||!isfinite(weight)||!isfinite(referenceTime)||referenceTime<0||
       (jointCount && !jointNames)||x->layerCount>=8||jointCount>256) return -1;
    if(jointCount && x->model.skeleton.boneCount>256) return -1;
    for(unsigned i=0;i<jointCount;i++) {
        if(!jointNames[i] || R3D_GetSkeletonBoneIndex(x->model.skeleton,jointNames[i])<0) return -1;
    }
    AdditiveLayer *l=&x->layers[x->layerCount];
    l->clip=clip; l->weight=fminf(1.0f,fmaxf(0.0f,weight)); l->masked=jointCount>0; l->loop=true; l->speed=1.0f;
    if(l->masked) {
        l->mask=R3D_ComputeBoneMask(&x->model.skeleton,(const char**)jointNames,(int)jointCount);
        if(l->mask.boneCount!=x->model.skeleton.boneCount) return -1;
    }
    int bones=x->model.skeleton.boneCount;
    l->referencePose=calloc((size_t)bones,sizeof(*l->referencePose));
    if(!l->referencePose) return -1;
    l->boneCount=bones;
    R3D_Animation *anim=&x->lib.animations[clip];
    float ticks=fminf(anim->duration,referenceTime*anim->ticksPerSecond);
    for(int b=0;b<bones;b++) {
        BindTRS bind=GetBindTRS(x->model.skeleton.localBind[b]);
        Transform ref={bind.t,bind.r,bind.s};
        for(int c=0;c<anim->channelCount;c++) if(anim->channels[c].boneIndex==b) {
            R3D_AnimationChannel *ch=&anim->channels[c];
            ref.translation=SampleVectorTrack(ch->translation,ticks,ref.translation);
            ref.rotation=SampleRotationTrack(ch->rotation,ticks,ref.rotation);
            ref.scale=SampleVectorTrack(ch->scale,ticks,ref.scale);
            break;
        }
        l->referencePose[b]=ref;
    }
    R3D_AnimationNodeParams p={0};
    snprintf(p.name,sizeof(p.name),"%s",anim->name);
    p.state=(R3D_AnimationState){0,l->speed,true,l->loop}; p.evalCallback=AdditiveEval; p.evalUserData=l;
    l->animationNode=R3D_CreateAnimationNode(&x->tree,p);
    l->addNode=R3D_CreateAdd2Node(&x->tree,(R3D_Add2NodeParams){l->masked?&l->mask:NULL,l->weight});
    if(!l->animationNode||!l->addNode) { free(l->referencePose); memset(l,0,sizeof(*l)); return -1; }
    unsigned id=x->layerCount++;
    if(!ApplyLayerStack(x)) { x->layerCount--; free(l->referencePose); memset(l,0,sizeof(*l)); return -1; }
    return (int)id;
}
unsigned se_human_runtime_additive_layer_count(const SEHumanRuntime *x) { return x&&x->valid?x->layerCount:0; }
bool se_human_runtime_set_additive_layer_weight(SEHumanRuntime *x,unsigned layer,float weight) {
    if(!x||!x->valid||layer>=x->layerCount||!isfinite(weight)) return false;
    x->layers[layer].weight=fminf(1.0f,fmaxf(0.0f,weight));
    return ApplyLayerStack(x);
}
bool se_human_runtime_set_additive_layer_playback(SEHumanRuntime *x,unsigned layer,bool loop,float speed) {
    if(!x||!x->valid||layer>=x->layerCount||!isfinite(speed)) return false;
    AdditiveLayer *l=&x->layers[layer]; l->loop=loop; l->speed=speed;
    R3D_AnimationNodeParams p=R3D_GetAnimationNodeParams(l->animationNode);
    p.state.loop=loop; p.state.speed=speed; p.state.play=true;
    R3D_SetAnimationNodeParams(l->animationNode,p); return true;
}
int se_human_runtime_add_two_bone_ik(SEHumanRuntime *x,const char *upperName,const char *lowerName,
    const char *endName,Vector3 target,Vector3 pole,float weight) {
    if(!x||!x->valid||!upperName||!lowerName||!endName||!FiniteVector(target)||!FiniteVector(pole)||
       !isfinite(weight)||x->ikCount>=8) return -1;
    R3D_Skeleton s=x->model.skeleton;
    int upper=R3D_GetSkeletonBoneIndex(s,upperName),lower=R3D_GetSkeletonBoneIndex(s,lowerName),end=R3D_GetSkeletonBoneIndex(s,endName);
    if(upper<0||lower<0||end<0||s.bones[lower].parent!=upper||s.bones[end].parent!=lower) return -1;
    Vector3 a=MatrixPosition(s.modelBind[upper]),b=MatrixPosition(s.modelBind[lower]),c=MatrixPosition(s.modelBind[end]);
    if(Vector3Distance(a,b)<1e-5f||Vector3Distance(b,c)<1e-5f) return -1;
    unsigned id=x->ikCount++;
    x->ikChains[id]=(IKChain){.upper=upper,.lower=lower,.end=end,.target=target,.pole=pole,
        .weight=fminf(1,fmaxf(0,weight)),.error=INFINITY,.enabled=true};
    return (int)id;
}
bool se_human_runtime_set_two_bone_ik_target(SEHumanRuntime *x,unsigned chain,Vector3 target,Vector3 pole,float weight) {
    if(!x||!x->valid||chain>=x->ikCount||!FiniteVector(target)||!FiniteVector(pole)||!isfinite(weight)) return false;
    IKChain *ik=&x->ikChains[chain]; ik->target=target; ik->pole=pole; ik->weight=fminf(1,fmaxf(0,weight)); return true;
}
bool se_human_runtime_set_two_bone_ik_enabled(SEHumanRuntime *x,unsigned chain,bool enabled) {
    if(!x||!x->valid||chain>=x->ikCount) return false;
    x->ikChains[chain].enabled=enabled; return true;
}
bool se_human_runtime_set_two_bone_ik_end_orientation(SEHumanRuntime *x,unsigned chain,
    Vector3 localAxis,Vector3 normal,float weight) {
    if(!x||!x->valid||chain>=x->ikCount||!FiniteVector(localAxis)||!FiniteVector(normal)||
       Vector3LengthSqr(localAxis)<1e-8f||Vector3LengthSqr(normal)<1e-8f||!isfinite(weight)) return false;
    IKChain *ik=&x->ikChains[chain]; ik->endAxis=Vector3Normalize(localAxis);
    ik->endNormal=Vector3Normalize(normal); ik->endOrientationWeight=fminf(1,fmaxf(0,weight));
    ik->orientEnd=true; return true;
}
unsigned se_human_runtime_ik_chain_count(const SEHumanRuntime *x) { return x&&x->valid?x->ikCount:0; }
float se_human_runtime_ik_error(const SEHumanRuntime *x,unsigned chain) {
    return x&&x->valid&&chain<x->ikCount?x->ikChains[chain].error:INFINITY;
}
int se_human_runtime_add_foot_lock(SEHumanRuntime *x,unsigned chain,float groundY,
    float plantHeight,float releaseHeight,float maxSpeed,float weight) {
    if(!x||!x->valid||chain>=x->ikCount||!isfinite(groundY)||!isfinite(plantHeight)||
       !isfinite(releaseHeight)||!isfinite(maxSpeed)||!isfinite(weight)||plantHeight<0||
       releaseHeight<=plantHeight||maxSpeed<=0||weight<0||weight>1||x->footLockCount>=8) return -1;
    FootLock *f=&x->footLocks[x->footLockCount];
    *f=(FootLock){chain,groundY,plantHeight,releaseHeight,maxSpeed,weight,
        x->ikChains[chain].weight,false,false,{0,0,0},{0,0,0},{0,1,0}};
    return (int)x->footLockCount++;
}
static Vector3 FootToWorld(SETransform t,Vector3 p) {
    Quaternion q=QuaternionFromEuler(t.rotation.x*DEG2RAD,t.rotation.y*DEG2RAD,t.rotation.z*DEG2RAD);
    Vector3 scaled={p.x*t.scale.x,p.y*t.scale.y,p.z*t.scale.z};
    return Vector3Add(t.position,Vector3RotateByQuaternion(scaled,q));
}
static Vector3 FootToModel(SETransform t,Vector3 p) {
    Quaternion q=QuaternionFromEuler(t.rotation.x*DEG2RAD,t.rotation.y*DEG2RAD,t.rotation.z*DEG2RAD);
    Vector3 v=Vector3RotateByQuaternion(Vector3Subtract(p,t.position),QuaternionInvert(q));
    return (Vector3){v.x/t.scale.x,v.y/t.scale.y,v.z/t.scale.z};
}
void se_human_runtime_update_foot_locks(SEHumanRuntime *x,SETransform world,float dt) {
    if(!x||!x->valid||!isfinite(dt)||dt<=0||fabsf(world.scale.x)<1e-6f||
       fabsf(world.scale.y)<1e-6f||fabsf(world.scale.z)<1e-6f) return;
    for(unsigned i=0;i<x->footLockCount;i++) {
        FootLock *f=&x->footLocks[i]; IKChain *ik=&x->ikChains[f->chain];
        Vector3 model=MatrixPosition(x->tree.player.modelPose[ik->end]);
        Vector3 worldFoot=FootToWorld(world,model);
        float speed=f->hasPrevious?Vector3Distance(model,f->previousModel)/dt:0;
        f->previousModel=model;f->hasPrevious=true;
        if(!f->locked&&worldFoot.y<=f->groundY+f->plantHeight&&speed<=f->maxSpeed) {
            f->locked=true;f->anchorWorld=(Vector3){worldFoot.x,f->groundY,worldFoot.z};
            f->surfaceNormal=(Vector3){0,1,0};
            se_human_runtime_set_two_bone_ik_end_orientation(x,f->chain,(Vector3){0,1,0},(Vector3){0,1,0},f->weight);
        } else if(f->locked&&worldFoot.y>f->groundY+f->releaseHeight) {
            f->locked=false;ik->weight=f->baseWeight;ik->orientEnd=false;
        }
        if(f->locked) {
            ik->target=FootToModel(world,f->anchorWorld);ik->weight=f->weight;ik->enabled=true;
        }
    }
    ApplyIK(x);
}
bool se_human_runtime_foot_lock_active(const SEHumanRuntime *x,unsigned lock) {
    return x&&x->valid&&lock<x->footLockCount&&x->footLocks[lock].locked;
}
bool se_human_runtime_foot_lock_surface_normal(const SEHumanRuntime *x,unsigned lock,Vector3 *normal) {
    if(!x||!x->valid||lock>=x->footLockCount||!normal||!x->footLocks[lock].locked) return false;
    *normal=x->footLocks[lock].surfaceNormal; return true;
}
void se_human_runtime_update_foot_locks_world(SEHumanRuntime *x,World *world,Entity characterBody,
    SETransform transform,float dt,float probeUp,float probeDown,uint32_t layerMask) {
    if(!x||!x->valid||!world||!isfinite(dt)||dt<=0||probeUp<0||probeDown<=0) return;
    if(fabsf(transform.scale.x)<1e-6f||fabsf(transform.scale.y)<1e-6f||fabsf(transform.scale.z)<1e-6f) return;
    for(unsigned i=0;i<x->footLockCount;i++) {
        FootLock *f=&x->footLocks[i]; IKChain *ik=&x->ikChains[f->chain];
        Vector3 model=MatrixPosition(x->tree.player.modelPose[ik->end]);
        Vector3 foot=FootToWorld(transform,model);
        float speed=f->hasPrevious?Vector3Distance(model,f->previousModel)/dt:0;
        f->previousModel=model; f->hasPrevious=true;
        RayHit hit; PhysicsQueryFilter filter={layerMask,false,characterBody};
        bool grounded=PhysicsCastSphereFiltered(world,Vector3Add(foot,(Vector3){0,probeUp,0}),0.015f,
            (Vector3){0,-(probeUp+probeDown),0},filter,&hit);
        float distance=grounded?Vector3Distance(foot,hit.point):INFINITY;
        if(!f->locked&&grounded&&distance<=f->plantHeight&&speed<=f->maxSpeed) {
            f->locked=true; f->anchorWorld=hit.point; f->surfaceNormal=Vector3Normalize(hit.normal);
            Quaternion worldQ=QuaternionFromEuler(transform.rotation.x*DEG2RAD,transform.rotation.y*DEG2RAD,transform.rotation.z*DEG2RAD);
            Vector3 modelNormal=Vector3Normalize(Vector3RotateByQuaternion(f->surfaceNormal,QuaternionInvert(worldQ)));
            se_human_runtime_set_two_bone_ik_end_orientation(x,f->chain,(Vector3){0,1,0},
                modelNormal,f->weight);
        } else if(f->locked&&(!grounded||distance>f->releaseHeight)) {
            f->locked=false; ik->weight=f->baseWeight; ik->orientEnd=false;
        }
        if(f->locked) { ik->target=FootToModel(transform,f->anchorWorld); ik->weight=f->weight; ik->enabled=true; }
    }
    ApplyIK(x);
}
int se_human_runtime_joint_parent(const SEHumanRuntime *x,unsigned joint) {
    return x&&x->valid&&joint<(unsigned)x->model.skeleton.boneCount?x->model.skeleton.bones[joint].parent:-1;
}
bool se_human_runtime_get_joint_model_position(const SEHumanRuntime *x,unsigned joint,Vector3 *position) {
    if(!x||!x->valid||!position||joint>=(unsigned)x->model.skeleton.boneCount) return false;
    *position=MatrixPosition(x->tree.player.modelPose[joint]); return true;
}

static SEHumanRuntime *RuntimeLoad(const char *modelPath,const char *animationPath,
    const SERetargetOverride *overrides,unsigned overrideCount,const SERetargetProfile *profile,SEHumanReport *report) {
    if(report) *report=(SEHumanReport){0};
    if(!modelPath || !animationPath || (overrideCount && !overrides) ||
       (profile && profile->jointCount && !profile->joints)) {
        SetError(report,"Model path, animation path, and valid override list are required"); return NULL;
    }
    SEHumanRuntime *x=calloc(1,sizeof(*x));
    if(!x) { SetError(report,"Out of memory"); return NULL; }
    x->model=R3D_LoadModel(modelPath);
    if(!R3D_IsSkeletonValid(x->model.skeleton)) { SetError(report,"Target model has no supported skin"); goto fail; }
    R3D_Importer *sourceImporter=R3D_LoadImporter(animationPath,0);
    if(!sourceImporter) { SetError(report,"Cannot import the separate animation file"); goto fail; }
    R3D_Skeleton source=R3D_LoadSkeletonFromImporter(sourceImporter);
    x->lib=R3D_LoadAnimationLibFromImporter(sourceImporter);
    R3D_UnloadImporter(sourceImporter);
    if(!R3D_IsSkeletonValid(source)) { SetError(report,"Animation file must include a skeleton"); goto fail; }
    if(x->lib.count<=0 || x->lib.count>256) {
        R3D_UnloadSkeleton(source); SetError(report,"Animation file has no supported clips or exceeds 256 clips"); goto fail;
    }
    if(!RetargetLibrary(x,&source,overrides,overrideCount,profile,report)) { R3D_UnloadSkeleton(source); goto fail; }
    R3D_UnloadSkeleton(source);
    if(!BuildTree(x,report)) goto fail;
    x->valid=true;
    if(report) {
        report->ok=true; report->skins=1; report->joints=(unsigned)x->model.skeleton.boneCount;
        report->clips=(unsigned)x->lib.count;
        snprintf(report->message,sizeof(report->message),"Retargeted %u joints (%u unmapped); %u clips ready",
            x->mappedJoints,x->unmappedJoints,(unsigned)x->lib.count);
    }
    return x;
fail:
    se_human_runtime_release(x);
    return NULL;
}

SEHumanRuntime *se_human_runtime_load_retargeted(const char *modelPath,const char *animationPath,
    const SERetargetOverride *overrides,unsigned overrideCount,SEHumanReport *report) {
    return RuntimeLoad(modelPath,animationPath,overrides,overrideCount,NULL,report);
}
SEHumanRuntime *se_human_runtime_load_with_profile(const char *modelPath,const char *animationPath,
    const SERetargetProfile *profile,SEHumanReport *report) {
    if(!profile) { if(report) { *report=(SEHumanReport){0}; SetError(report,"Retarget profile is required"); } return NULL; }
    return RuntimeLoad(modelPath,animationPath,NULL,0,profile,report);
}

SEHumanRuntime *se_human_runtime_load(const char *path,SEHumanReport *report) {
    return se_human_runtime_load_retargeted(path,path,NULL,0,report);
}

void se_human_runtime_release(SEHumanRuntime *x) {
    if(!x) return;
    for(unsigned i=0;i<x->layerCount;i++) free(x->layers[i].referencePose);
    if(x->tree.nodePool) {
        R3D_AnimationPlayer p=x->tree.player;
        R3D_UnloadAnimationTree(x->tree); R3D_UnloadAnimationPlayer(p);
    }
    if(x->lib.animations) R3D_UnloadAnimationLib(x->lib);
    if(x->model.meshes) R3D_UnloadModel(x->model,true);
    free(x);
}

unsigned se_human_runtime_clip_count(const SEHumanRuntime *x) { return x&&x->valid?(unsigned)x->lib.count:0; }
const char *se_human_runtime_clip_name(const SEHumanRuntime *x,unsigned i) {
    return x&&x->valid&&i<(unsigned)x->lib.count?x->lib.animations[i].name:NULL;
}
unsigned se_human_runtime_joint_count(const SEHumanRuntime *x) { return x&&x->valid?(unsigned)x->model.skeleton.boneCount:0; }
const char *se_human_runtime_joint_name(const SEHumanRuntime *x,unsigned i) {
    return x&&x->valid&&i<(unsigned)x->model.skeleton.boneCount?x->model.skeleton.bones[i].name:NULL;
}
bool se_human_runtime_play(SEHumanRuntime *x,unsigned i,bool loop,float speed) {
    if(!x||!x->valid||i>=(unsigned)x->lib.count) return false;
    x->phaseSync=false;
    R3D_AnimationNodeParams a=R3D_GetAnimationNodeParams(x->clips[i]);
    a.state.loop=loop; a.state.speed=speed; a.state.play=true; a.state.currentTime=0;
    R3D_SetAnimationNodeParams(x->clips[i],a);
    R3D_SwitchNodeParams p=R3D_GetSwitchNodeParams(x->sw); p.activeInput=(int)i; p.xFadeTime=0;
    R3D_SetSwitchNodeParams(x->sw,p); x->baseRoot=x->sw; return ApplyLayerStack(x);
}
bool se_human_runtime_crossfade(SEHumanRuntime *x,unsigned i,float seconds,bool loop,float speed) {
    if(!x||!x->valid||i>=(unsigned)x->lib.count) return false;
    x->phaseSync=false;
    R3D_AnimationNodeParams a=R3D_GetAnimationNodeParams(x->clips[i]);
    a.state.loop=loop; a.state.speed=speed; a.state.play=true; a.state.currentTime=0;
    R3D_SetAnimationNodeParams(x->clips[i],a);
    R3D_SwitchNodeParams p=R3D_GetSwitchNodeParams(x->sw); p.activeInput=(int)i; p.xFadeTime=fmaxf(0,seconds);
    R3D_SetSwitchNodeParams(x->sw,p); x->baseRoot=x->sw; return ApplyLayerStack(x);
}
void se_human_runtime_update(SEHumanRuntime *x,float dt) {
    if(!x||!x->valid) return;
    if(x->phaseSync&&isfinite(dt)&&dt>0) {
        for(unsigned i=0;i<x->syncClipCount;i++) {
            unsigned clip=x->syncClips[i]; R3D_Animation *a=&x->lib.animations[clip];
            float duration=a->ticksPerSecond>1e-8f?a->duration/a->ticksPerSecond:0;
            if(duration<=1e-8f) continue;
            R3D_AnimationNodeParams p=R3D_GetAnimationNodeParams(x->clips[clip]);
            p.state.currentTime=fmodf(x->syncPhase,1.0f)*duration;
            p.state.speed=x->syncRate*duration; p.state.loop=true; p.state.play=true;
            R3D_SetAnimationNodeParams(x->clips[clip],p);
        }
    }
    x->rootDelta=(Transform){0};
    if(x->rootEnabled) R3D_UpdateAnimationTreeEx(&x->tree,dt,&x->rootDelta,NULL);
    else R3D_UpdateAnimationTree(&x->tree,dt);
    if(x->phaseSync&&isfinite(dt)&&dt>0) x->syncPhase=fmodf(x->syncPhase+x->syncRate*dt,1.0f);
    ApplyIK(x);
}
void se_human_runtime_draw(SEHumanRuntime *x,SETransform t) {
    if(!x||!x->valid) return;
    Quaternion q=QuaternionFromEuler(t.rotation.x*DEG2RAD,t.rotation.y*DEG2RAD,t.rotation.z*DEG2RAD);
    R3D_DrawAnimatedModelEx(x->model,x->tree.player,t.position,q,t.scale);
}
bool se_human_runtime_set_root_motion(SEHumanRuntime *x,const char *name) {
    if(!x||!x->valid||!name) return false;
    int b=R3D_GetSkeletonBoneIndex(x->model.skeleton,name);
    if(b<0) return false;
    if(!R3D_SetAnimationTreeRootBone(&x->tree,b)) return false;
    x->rootEnabled=true;
    return true;
}
SETransform se_human_runtime_take_root_motion(SEHumanRuntime *x) {
    if(!x) return (SETransform){0};
    Transform t=x->rootDelta; x->rootDelta=(Transform){0};
    return (SETransform){t.translation,Vector3Scale(QuaternionToEuler(t.rotation),RAD2DEG),t.scale};
}
bool se_human_runtime_apply_root_motion(SEHumanRuntime *x,World *world,Entity entityId) {
    if(!x||!x->valid||!x->rootEnabled||!world||!entityId||!PhysicsIsKinematic(world,entityId)) return false;
    SETransform current=transform.local(world,entityId);
    Transform delta=x->rootDelta;
    Quaternion orientation=QuaternionFromEuler(current.rotation.x*DEG2RAD,current.rotation.y*DEG2RAD,current.rotation.z*DEG2RAD);
    Vector3 localMove=Vector3Multiply(delta.translation,current.scale);
    current.position=Vector3Add(current.position,Vector3RotateByQuaternion(localMove,orientation));
    Quaternion dq=delta.rotation;
    float qlen=dq.x*dq.x+dq.y*dq.y+dq.z*dq.z+dq.w*dq.w;
    if(qlen>1e-10f) {
        Quaternion combined=QuaternionNormalize(QuaternionMultiply(orientation,QuaternionNormalize(dq)));
        current.rotation=Vector3Scale(QuaternionToEuler(combined),RAD2DEG);
    }
    if(!transform.set(world,entityId,current)) return false;
    x->rootDelta=(Transform){0};
    return true;
}
bool se_human_runtime_apply_root_motion_capsule(SEHumanRuntime *x,World *world,Entity entityId,
    float radius,float halfSegment,Vector3 localCenter,Vector3 localAxis,uint32_t layerMask) {
    if(!x||!x->valid||!x->rootEnabled||!world||!entityId||!PhysicsIsKinematic(world,entityId)||
       !isfinite(radius)||!isfinite(halfSegment)||radius<=0||halfSegment<0) return false;
    SETransform current=transform.local(world,entityId);
    Quaternion q=QuaternionFromEuler(current.rotation.x*DEG2RAD,current.rotation.y*DEG2RAD,current.rotation.z*DEG2RAD);
    Vector3 move=Vector3RotateByQuaternion(Vector3Multiply(x->rootDelta.translation,current.scale),q);
    Vector3 center=Vector3Add(current.position,Vector3RotateByQuaternion(Vector3Multiply(localCenter,current.scale),q));
    Vector3 axis=Vector3Normalize(Vector3RotateByQuaternion(localAxis,q));
    PhysicsQueryFilter filter={layerMask,false,entityId}; RayHit hit;
    Vector3 accepted=move;
    if(Vector3Length(move)>1e-6f&&PhysicsCastCapsule(world,center,radius,halfSegment,axis,move,filter,&hit)) {
        float len=Vector3Length(move),travel=fmaxf(0.0f,hit.distance-0.002f);
        accepted=Vector3Scale(move,fminf(1.0f,travel/len));
        Vector3 remainder=Vector3Subtract(move,accepted);
        Vector3 slide=Vector3Subtract(remainder,Vector3Scale(hit.normal,Vector3DotProduct(remainder,hit.normal)));
        Vector3 slidCenter=Vector3Add(center,accepted);
        if(Vector3Length(slide)>1e-5f&&!PhysicsCastCapsule(world,slidCenter,radius,halfSegment,axis,slide,filter,&hit))
            accepted=Vector3Add(accepted,slide);
    }
    current.position=Vector3Add(current.position,accepted);
    Quaternion dq=x->rootDelta.rotation; float qlen=dq.x*dq.x+dq.y*dq.y+dq.z*dq.z+dq.w*dq.w;
    if(qlen>1e-10f) current.rotation=Vector3Scale(QuaternionToEuler(QuaternionNormalize(QuaternionMultiply(q,QuaternionNormalize(dq)))),RAD2DEG);
    if(!transform.set(world,entityId,current)) return false;
    x->rootDelta=(Transform){0}; return true;
}
void se_human_runtime_set_event_callback(SEHumanRuntime *x,SEHumanAnimationEvent cb,void *u) {
    if(!x||!x->valid) return;
    x->event=cb; x->eventData=u; x->tree.player.eventCallback=RuntimeEvent; x->tree.player.eventUserData=x;
}

typedef struct {
    char name[32],parameter[32],parameterY[32];
    bool blend,blend2d,loop,phaseSync;
    float speed,syncRate;
    unsigned clipCount,clips[64];
    float positions[64];
    SEBlendPoint2D points[SE_BLEND2D_MAX_POINTS];
    SEBlendTriangle2D triangles[SE_BLEND2D_MAX_TRIANGLES];
    unsigned triangleCount;
} GraphState;
typedef struct { unsigned from,to; char parameter[32]; SEAnimParamCompare compare; float value,fade; } GraphTransition;
typedef struct { char name[32]; float value; } GraphParam;
struct SEHumanGraph {
    SEHumanRuntime *runtime;
    GraphState states[32];
    GraphTransition transitions[64];
    GraphParam params[32];
    unsigned stateCount,transitionCount,paramCount,active;
    bool started;
};

static int GraphStateIndex(const SEHumanGraph *g,const char *name) {
    if(!g||!name) return -1;
    for(unsigned i=0;i<g->stateCount;i++) if(strcmp(g->states[i].name,name)==0) return (int)i;
    return -1;
}
static int GraphParamIndex(const SEHumanGraph *g,const char *name) {
    if(!g||!name) return -1;
    for(unsigned i=0;i<g->paramCount;i++) if(strcmp(g->params[i].name,name)==0) return (int)i;
    return -1;
}
static int GraphEnsureParam(SEHumanGraph *g,const char *name) {
    int i=GraphParamIndex(g,name); if(i>=0)return i;
    if(!name||!*name||strlen(name)>=32||g->paramCount>=32)return -1;
    i=(int)g->paramCount++;snprintf(g->params[i].name,sizeof(g->params[i].name),"%s",name);return i;
}
static bool GraphApplyState(SEHumanGraph *g,unsigned index,float fade,bool first) {
    if(!g||index>=g->stateCount) return false;
    GraphState *s=&g->states[index];
    g->active=index; g->started=true;
    if(s->blend) return s->phaseSync?se_human_runtime_blend1d_sync(g->runtime,s->clips,s->positions,s->clipCount,
        g->params[GraphParamIndex(g,s->parameter)].value,s->loop,s->syncRate):se_human_runtime_blend1d(g->runtime,s->clips,s->positions,s->clipCount,
        g->params[GraphParamIndex(g,s->parameter)].value,s->loop,s->speed);
    if(s->blend2d) {
        int px=GraphParamIndex(g,s->parameter),py=GraphParamIndex(g,s->parameterY);
        if(px<0||py<0)return false;
        return s->phaseSync?se_human_runtime_blend2d_sync(g->runtime,s->points,s->clipCount,s->triangles,
            s->triangleCount,(Vector2){g->params[px].value,g->params[py].value},s->loop,s->syncRate):se_human_runtime_blend2d(g->runtime,s->points,s->clipCount,s->triangles,
            s->triangleCount,(Vector2){g->params[px].value,g->params[py].value},s->loop,s->speed);
    }
    return first?se_human_runtime_play(g->runtime,s->clips[0],s->loop,s->speed):
        se_human_runtime_crossfade(g->runtime,s->clips[0],fade,s->loop,s->speed);
}
SEHumanGraph *se_human_graph_create(SEHumanRuntime *runtime) {
    if(!runtime || !runtime->valid) return NULL;
    SEHumanGraph *g=calloc(1,sizeof(*g));
    if(g) g->runtime=runtime;
    return g;
}
void se_human_graph_release(SEHumanGraph *g) { free(g); }
int se_human_graph_add_clip_state(SEHumanGraph *g,const char *name,unsigned clip,bool loop,float speed) {
    if(!g||!name||!*name||strlen(name)>=32||g->stateCount>=32||clip>=se_human_runtime_clip_count(g->runtime)||GraphStateIndex(g,name)>=0) return -1;
    GraphState *s=&g->states[g->stateCount];
    snprintf(s->name,sizeof(s->name),"%s",name); s->clips[0]=clip; s->clipCount=1; s->loop=loop; s->speed=speed;
    return (int)g->stateCount++;
}
int se_human_graph_add_blend1d_state(SEHumanGraph *g,const char *name,const char *parameter,
    const unsigned *clips,const float *positions,unsigned count,bool loop,float speed) {
    if(!g||!name||!*name||strlen(name)>=32||!parameter||!*parameter||strlen(parameter)>=32||!clips||!positions||count<2||count>64||g->stateCount>=32||GraphStateIndex(g,name)>=0) return -1;
    for(unsigned i=0;i<count;i++) if(clips[i]>=se_human_runtime_clip_count(g->runtime)||!isfinite(positions[i])||(i&&positions[i]<=positions[i-1])) return -1;
    if(GraphEnsureParam(g,parameter)<0) return -1;
    GraphState *s=&g->states[g->stateCount];
    snprintf(s->name,sizeof(s->name),"%s",name); snprintf(s->parameter,sizeof(s->parameter),"%s",parameter);
    s->blend=true; s->loop=loop; s->speed=speed; s->clipCount=count;
    memcpy(s->clips,clips,count*sizeof(*clips)); memcpy(s->positions,positions,count*sizeof(*positions));
    return (int)g->stateCount++;
}
int se_human_graph_add_blend2d_state(SEHumanGraph *g,const char *name,const char *xParameter,
    const char *yParameter,const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,bool loop,float speed) {
    if(!g||!name||!*name||strlen(name)>=32||!xParameter||!yParameter||!strcmp(xParameter,yParameter)||
       strlen(xParameter)>=32||strlen(yParameter)>=32||!points||!triangles||pointCount<3||
       pointCount>SE_BLEND2D_MAX_POINTS||triangleCount==0||triangleCount>SE_BLEND2D_MAX_TRIANGLES||
       !isfinite(speed)||g->stateCount>=32||GraphStateIndex(g,name)>=0) return -1;
    float weights[SE_BLEND2D_MAX_POINTS];
    if(!se_animation_blend2d_weights(points,pointCount,triangles,triangleCount,points[0].position,weights)) return -1;
    for(unsigned i=0;i<pointCount;i++) if(points[i].clip>=se_human_runtime_clip_count(g->runtime)||
       !isfinite(points[i].position.x)||!isfinite(points[i].position.y)) return -1;
    for(unsigned i=0;i<triangleCount;i++) if(triangles[i].a>=pointCount||triangles[i].b>=pointCount||
       triangles[i].c>=pointCount||triangles[i].a==triangles[i].b||triangles[i].b==triangles[i].c||triangles[i].c==triangles[i].a) return -1;
    if(GraphEnsureParam(g,xParameter)<0||GraphEnsureParam(g,yParameter)<0) return -1;
    GraphState *s=&g->states[g->stateCount];
    snprintf(s->name,sizeof(s->name),"%s",name);snprintf(s->parameter,sizeof(s->parameter),"%s",xParameter);
    snprintf(s->parameterY,sizeof(s->parameterY),"%s",yParameter);
    s->blend2d=true;s->loop=loop;s->speed=speed;s->clipCount=pointCount;s->triangleCount=triangleCount;
    memcpy(s->points,points,pointCount*sizeof(*points));memcpy(s->triangles,triangles,triangleCount*sizeof(*triangles));
    for(unsigned i=0;i<pointCount;i++)s->clips[i]=points[i].clip;
    return (int)g->stateCount++;
}
bool se_human_graph_add_transition(SEHumanGraph *g,const char *from,const char *to,
    const char *parameter,SEAnimParamCompare compare,float value,float fade) {
    int a=GraphStateIndex(g,from),b=GraphStateIndex(g,to);
    if(a<0||b<0||!parameter||!*parameter||strlen(parameter)>=32||compare<SE_ANIM_PARAM_GREATER||compare>SE_ANIM_PARAM_NOT_EQUAL||!isfinite(value)||!isfinite(fade)||g->transitionCount>=64) return false;
    if(GraphEnsureParam(g,parameter)<0)return false;
    GraphTransition *t=&g->transitions[g->transitionCount++];
    t->from=(unsigned)a; t->to=(unsigned)b; snprintf(t->parameter,sizeof(t->parameter),"%s",parameter);
    t->compare=compare; t->value=value; t->fade=fmaxf(0,fade); return true;
}
bool se_human_graph_set_state_phase_sync(SEHumanGraph *g,const char *name,bool enabled,float rate) {
    int i=GraphStateIndex(g,name); if(i<0||!isfinite(rate)||rate<=0) return false;
    GraphState *s=&g->states[i]; if(!s->blend&&!s->blend2d) return false;
    s->phaseSync=enabled; s->syncRate=rate; return true;
}
bool se_human_graph_set_float(SEHumanGraph *g,const char *name,float value) {
    if(!g||!name||!isfinite(value)) return false;
    int i=GraphParamIndex(g,name);
    if(i<0) {
        if(g->paramCount>=32||strlen(name)>=32) return false;
        i=(int)g->paramCount++; snprintf(g->params[i].name,sizeof(g->params[i].name),"%s",name);
    }
    g->params[i].value=value; return true;
}
bool se_human_graph_start(SEHumanGraph *g,const char *state,float fade) {
    int i=GraphStateIndex(g,state);
    return i>=0 && isfinite(fade) && GraphApplyState(g,(unsigned)i,fmaxf(0,fade),!g->started);
}
void se_human_graph_update(SEHumanGraph *g) {
    if(!g||!g->started) return;
    for(unsigned i=0;i<g->transitionCount;i++) {
        GraphTransition *t=&g->transitions[i]; if(t->from!=g->active) continue;
        int pi=GraphParamIndex(g,t->parameter); if(pi<0) continue;
        float v=g->params[pi].value; bool pass=false;
        switch(t->compare) {
        case SE_ANIM_PARAM_GREATER: pass=v>t->value; break;
        case SE_ANIM_PARAM_GREATER_EQUAL: pass=v>=t->value; break;
        case SE_ANIM_PARAM_LESS: pass=v<t->value; break;
        case SE_ANIM_PARAM_LESS_EQUAL: pass=v<=t->value; break;
        case SE_ANIM_PARAM_EQUAL: pass=fabsf(v-t->value)<=1e-6f; break;
        case SE_ANIM_PARAM_NOT_EQUAL: pass=fabsf(v-t->value)>1e-6f; break;
        }
        if(pass) { GraphApplyState(g,t->to,t->fade,false); break; }
    }
    GraphState *s=&g->states[g->active];
    if(s->blend) { int pi=GraphParamIndex(g,s->parameter); if(pi>=0) {
        if(s->phaseSync) se_human_runtime_blend1d_sync(g->runtime,s->clips,s->positions,s->clipCount,g->params[pi].value,s->loop,s->syncRate);
        else se_human_runtime_blend1d(g->runtime,s->clips,s->positions,s->clipCount,g->params[pi].value,s->loop,s->speed); } }
    else if(s->blend2d) { int px=GraphParamIndex(g,s->parameter),py=GraphParamIndex(g,s->parameterY);
        if(px>=0&&py>=0) {
            if(s->phaseSync) se_human_runtime_blend2d_sync(g->runtime,s->points,s->clipCount,s->triangles,s->triangleCount,(Vector2){g->params[px].value,g->params[py].value},s->loop,s->syncRate);
            else se_human_runtime_blend2d(g->runtime,s->points,s->clipCount,s->triangles,s->triangleCount,(Vector2){g->params[px].value,g->params[py].value},s->loop,s->speed); } }
}
const char *se_human_graph_active_state(const SEHumanGraph *g) { return g&&g->started?g->states[g->active].name:NULL; }

bool se_human_graph_save(const SEHumanGraph *g,const char *path) {
    if(!g||!path||!*path) return false;
    FILE *f=fopen(path,"wb"); if(!f) return false;
    bool ok=fprintf(f,"SEGRAPH 2\nPARAMS %u\n",g->paramCount)>0;
    for(unsigned i=0;ok&&i<g->paramCount;i++) ok=fprintf(f,"P %s %.9g\n",g->params[i].name,g->params[i].value)>0;
    if(ok) ok=fprintf(f,"STATES %u\n",g->stateCount)>0;
    for(unsigned i=0;ok&&i<g->stateCount;i++) {
        const GraphState *s=&g->states[i];
        if(s->blend) {
            ok=fprintf(f,"B1 %s %s %u %u %.9g %u %.9g\n",s->name,s->parameter,s->clipCount,s->loop?1:0,s->speed,s->phaseSync?1:0,s->syncRate)>0;
            for(unsigned j=0;ok&&j<s->clipCount;j++) ok=fprintf(f,"%u %.9g\n",s->clips[j],s->positions[j])>0;
        } else if(s->blend2d) {
            ok=fprintf(f,"B2 %s %s %s %u %u %u %.9g %u %.9g\n",s->name,s->parameter,s->parameterY,s->clipCount,s->triangleCount,s->loop?1:0,s->speed,s->phaseSync?1:0,s->syncRate)>0;
            for(unsigned j=0;ok&&j<s->clipCount;j++) ok=fprintf(f,"%u %.9g %.9g\n",s->points[j].clip,s->points[j].position.x,s->points[j].position.y)>0;
            for(unsigned j=0;ok&&j<s->triangleCount;j++) ok=fprintf(f,"%u %u %u\n",s->triangles[j].a,s->triangles[j].b,s->triangles[j].c)>0;
        } else ok=fprintf(f,"C %s %u %u %.9g\n",s->name,s->clips[0],s->loop?1:0,s->speed)>0;
    }
    if(ok) ok=fprintf(f,"TRANSITIONS %u\n",g->transitionCount)>0;
    for(unsigned i=0;ok&&i<g->transitionCount;i++) {
        const GraphTransition *t=&g->transitions[i];
        ok=fprintf(f,"T %s %s %s %u %.9g %.9g\n",g->states[t->from].name,g->states[t->to].name,
            t->parameter,(unsigned)t->compare,t->value,t->fade)>0;
    }
    if(ok) ok=fprintf(f,"ACTIVE %s\n",g->started?g->states[g->active].name:"-")>0;
    if(fclose(f)!=0) ok=false;
    return ok;
}

SEHumanGraph *se_human_graph_load(SEHumanRuntime *runtime,const char *path) {
    if(!runtime||!path||!*path) return NULL;
    FILE *f=fopen(path,"rb"); if(!f) return NULL;
    char tag[32],name[32],p[32],py[32],active[32]; unsigned version,count,loop,clip,triCount,cmp; float value,speed,fade;
    SEHumanGraph *g=NULL;
    if(fscanf(f,"%31s %u",tag,&version)!=2||strcmp(tag,"SEGRAPH")||version!=2) goto bad;
    g=se_human_graph_create(runtime); if(!g) goto bad;
    if(fscanf(f,"%31s %u",tag,&count)!=2||strcmp(tag,"PARAMS")||count>32) goto bad;
    for(unsigned i=0;i<count;i++) if(fscanf(f,"%31s %31s %f",tag,name,&value)!=3||strcmp(tag,"P")||!se_human_graph_set_float(g,name,value)) goto bad;
    if(fscanf(f,"%31s %u",tag,&count)!=2||strcmp(tag,"STATES")||count>32) goto bad;
    for(unsigned i=0;i<count;i++) {
        if(fscanf(f,"%31s",tag)!=1) goto bad;
        if(!strcmp(tag,"C")) {
            if(fscanf(f,"%31s %u %u %f",name,&clip,&loop,&speed)!=4||se_human_graph_add_clip_state(g,name,clip,loop!=0,speed)<0) goto bad;
        } else if(!strcmp(tag,"B1")) {
            unsigned n,sync; float rate; if(fscanf(f,"%31s %31s %u %u %f %u %f",name,p,&n,&loop,&speed,&sync,&rate)!=7||n<2||n>64) goto bad;
            unsigned clips[64]; float positions[64];
            for(unsigned j=0;j<n;j++) if(fscanf(f,"%u %f",&clips[j],&positions[j])!=2) goto bad;
            if(se_human_graph_add_blend1d_state(g,name,p,clips,positions,n,loop!=0,speed)<0|| (sync&&!se_human_graph_set_state_phase_sync(g,name,true,rate))) goto bad;
        } else if(!strcmp(tag,"B2")) {
            unsigned n,sync; if(fscanf(f,"%31s %31s %31s %u %u %u %f %u %f",name,p,py,&n,&triCount,&loop,&speed,&sync,&fade)!=9||n<3||n>SE_BLEND2D_MAX_POINTS||triCount<1||triCount>SE_BLEND2D_MAX_TRIANGLES) goto bad;
            SEBlendPoint2D pts[SE_BLEND2D_MAX_POINTS]; SEBlendTriangle2D tris[SE_BLEND2D_MAX_TRIANGLES];
            for(unsigned j=0;j<n;j++) if(fscanf(f,"%u %f %f",&pts[j].clip,&pts[j].position.x,&pts[j].position.y)!=3) goto bad;
            for(unsigned j=0;j<triCount;j++) if(fscanf(f,"%u %u %u",&tris[j].a,&tris[j].b,&tris[j].c)!=3) goto bad;
            if(se_human_graph_add_blend2d_state(g,name,p,py,pts,n,tris,triCount,loop!=0,speed)<0|| (sync&&!se_human_graph_set_state_phase_sync(g,name,true,fade))) goto bad;
        } else goto bad;
    }
    if(fscanf(f,"%31s %u",tag,&count)!=2||strcmp(tag,"TRANSITIONS")||count>64) goto bad;
    for(unsigned i=0;i<count;i++) if(fscanf(f,"%31s %31s %31s %31s %u %f %f",tag,name,p,py,&cmp,&value,&fade)!=7||strcmp(tag,"T")||cmp>SE_ANIM_PARAM_NOT_EQUAL||!se_human_graph_add_transition(g,name,p,py,(SEAnimParamCompare)cmp,value,fade)) goto bad;
    if(fscanf(f,"%31s %31s",tag,active)!=2||strcmp(tag,"ACTIVE")) goto bad;
    if(strcmp(active,"-")&& !se_human_graph_start(g,active,0)) goto bad;
    fclose(f); return g;
bad:
    if(f) fclose(f);
    se_human_graph_release(g);
    return NULL;
}
