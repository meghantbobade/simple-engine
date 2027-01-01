#ifndef SE_ANIMATION_HUMAN_H
#define SE_ANIMATION_HUMAN_H
#include "se/types.h"
typedef struct SEHumanAnimation SEHumanAnimation;
typedef struct SEHumanRuntime SEHumanRuntime;
typedef struct World World;
typedef void (*SEHumanAnimationEvent)(unsigned clip,bool looped,void *userData);
typedef struct { const char *sourceJoint,*targetJoint; } SERetargetOverride;
/* Optional per-joint retarget corrections. Multipliers default to (1,1,1),
   correction rotation defaults to identity. */
typedef struct {
    const char *sourceJoint,*targetJoint;
    Vector3 translationScale;
    Quaternion axisCorrection;
} SERetargetJointMap;
typedef struct {
    const SERetargetJointMap *joints;
    unsigned jointCount;
    const char *sourceRoot,*sourcePelvis;
    float rootTranslationScale,pelvisTranslationScale;
    Quaternion rootOrientation;
} SERetargetProfile;
typedef struct { Vector3 translation,scale; Quaternion rotation; } SEJointPose;
typedef struct { unsigned clip; Vector2 position; } SEBlendPoint2D;
typedef struct { unsigned a,b,c; } SEBlendTriangle2D;
#define SE_BLEND2D_MAX_POINTS 32
#define SE_BLEND2D_MAX_TRIANGLES 64
typedef struct { bool ok; char message[192]; unsigned joints,skins,clips,mappedJoints,unmappedJoints;
    unsigned duplicateTargetMappings,suspiciousMappings; } SEHumanReport;
SEHumanAnimation *se_human_animation_load(const char *glbPath,SEHumanReport *report);
void se_human_animation_release(SEHumanAnimation *asset);
unsigned se_human_joint_count(const SEHumanAnimation *asset);
const char *se_human_joint_name(const SEHumanAnimation *asset,unsigned joint);
unsigned se_human_clip_count(const SEHumanAnimation *asset);
const char *se_human_clip_name(const SEHumanAnimation *asset,unsigned clip);
float se_human_clip_duration(const SEHumanAnimation *asset,unsigned clip);
bool se_human_play(SEHumanAnimation *asset,unsigned clip,bool loop,float speed);
void se_human_pause(SEHumanAnimation *asset);
void se_human_seek(SEHumanAnimation *asset,float time);
/* Samples one node's local TRS. Skinned drawing is the next renderer integration step. */
bool se_human_sample_joint(const SEHumanAnimation *asset,unsigned joint,SEJointPose *pose);
void se_human_update(SEHumanAnimation *asset,float dt);
/* GPU-backed human model runtime; create/release/draw require an active R3D renderer. */
SEHumanRuntime *se_human_runtime_load(const char *glbPath,SEHumanReport *report);
/* Loads target mesh/skeleton and a separate source animation asset. Name matches are automatic; overrides take precedence. */
SEHumanRuntime *se_human_runtime_load_retargeted(const char *modelPath,const char *animationPath,
    const SERetargetOverride *overrides,unsigned overrideCount,SEHumanReport *report);
SEHumanRuntime *se_human_runtime_load_with_profile(const char *modelPath,const char *animationPath,
    const SERetargetProfile *profile,SEHumanReport *report);
void se_human_runtime_release(SEHumanRuntime *runtime);
unsigned se_human_runtime_clip_count(const SEHumanRuntime *runtime);
const char *se_human_runtime_clip_name(const SEHumanRuntime *runtime,unsigned clip);
unsigned se_human_runtime_joint_count(const SEHumanRuntime *runtime);
const char *se_human_runtime_joint_name(const SEHumanRuntime *runtime,unsigned joint);
bool se_human_runtime_play(SEHumanRuntime *runtime,unsigned clip,bool loop,float speed);
bool se_human_runtime_crossfade(SEHumanRuntime *runtime,unsigned clip,float seconds,bool loop,float speed);
/* Blends adjacent clips at sorted 1D sample positions using an R3D Blend2 node. */
bool se_human_runtime_blend1d(SEHumanRuntime *runtime,const unsigned *clips,const float *positions,
    unsigned count,float value,bool loop,float speed);
/* Phase-sync participating cyclic clips by normalized duration (one clip cycle). */
bool se_human_runtime_blend1d_sync(SEHumanRuntime *runtime,const unsigned *clips,const float *positions,
    unsigned count,float value,bool loop,float cyclesPerSecond);
bool se_human_runtime_blend2d(SEHumanRuntime *runtime,const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,bool loop,float speed);
bool se_human_runtime_blend2d_sync(SEHumanRuntime *runtime,const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,bool loop,float cyclesPerSecond);
/* Computes normalized barycentric weights; outside the mesh clamps to its nearest triangle edge. */
bool se_animation_blend2d_weights(const SEBlendPoint2D *points,unsigned pointCount,
    const SEBlendTriangle2D *triangles,unsigned triangleCount,Vector2 value,float *weights);
/* Add a clip as a bind/reference-pose-relative layer; optional joints form an exact-name mask. */
int se_human_runtime_additive_layer(SEHumanRuntime *runtime,unsigned clip,float weight,
    float referenceTimeSeconds,const char *const *jointNames,unsigned jointCount);
unsigned se_human_runtime_additive_layer_count(const SEHumanRuntime *runtime);
bool se_human_runtime_set_additive_layer_weight(SEHumanRuntime *runtime,unsigned layer,float weight);
bool se_human_runtime_set_additive_layer_playback(SEHumanRuntime *runtime,unsigned layer,bool loop,float speed);
/* Two-bone IK targets and pole vectors are in character model space. */
int se_human_runtime_add_two_bone_ik(SEHumanRuntime *runtime,const char *upperJoint,
    const char *lowerJoint,const char *endJoint,Vector3 target,Vector3 pole,float weight);
bool se_human_runtime_set_two_bone_ik_target(SEHumanRuntime *runtime,unsigned chain,
    Vector3 target,Vector3 pole,float weight);
bool se_human_runtime_set_two_bone_ik_enabled(SEHumanRuntime *runtime,unsigned chain,bool enabled);
/* Align the end-joint local axis (commonly foot up) to a model-space surface normal. */
bool se_human_runtime_set_two_bone_ik_end_orientation(SEHumanRuntime *runtime,unsigned chain,
    Vector3 localAxis,Vector3 modelNormal,float weight);
unsigned se_human_runtime_ik_chain_count(const SEHumanRuntime *runtime);
float se_human_runtime_ik_error(const SEHumanRuntime *runtime,unsigned chain);
/* The chain must already exist. Ground height is world Y; plant/release heights and speed are metres. */
int se_human_runtime_add_foot_lock(SEHumanRuntime *runtime,unsigned ikChain,float groundHeight,
    float plantHeight,float releaseHeight,float maxLocalSpeed,float weight);
void se_human_runtime_update_foot_locks(SEHumanRuntime *runtime,SETransform characterWorld,float dt);
/* Raycast-driven lock update. Uses the backend physics raycast; hit normals are
   retained per lock and the hit point becomes the world-space plant anchor. */
void se_human_runtime_update_foot_locks_world(SEHumanRuntime *runtime,World *world,
    Entity characterBody,SETransform characterWorld,float dt,float probeUp,float probeDown,uint32_t layerMask);
bool se_human_runtime_foot_lock_surface_normal(const SEHumanRuntime *runtime,unsigned lock,Vector3 *normal);
bool se_human_runtime_foot_lock_active(const SEHumanRuntime *runtime,unsigned lock);
int se_human_runtime_joint_parent(const SEHumanRuntime *runtime,unsigned joint);
bool se_human_runtime_get_joint_model_position(const SEHumanRuntime *runtime,unsigned joint,Vector3 *position);
void se_human_runtime_update(SEHumanRuntime *runtime,float dt);
void se_human_runtime_draw(SEHumanRuntime *runtime,SETransform transform);
bool se_human_runtime_set_root_motion(SEHumanRuntime *runtime,const char *jointName);
SETransform se_human_runtime_take_root_motion(SEHumanRuntime *runtime);
/* Phase 6: applies this update's root delta to a kinematic physics entity. */
bool se_human_runtime_apply_root_motion(SEHumanRuntime *runtime,World *world,Entity entity);
/* Collision-aware root motion using a caller-matched character capsule. The
   center offset and axis are local to the entity; returns false on query error. */
bool se_human_runtime_apply_root_motion_capsule(SEHumanRuntime *runtime,World *world,Entity entity,
    float radius,float halfSegment,Vector3 localCenter,Vector3 localAxis,uint32_t layerMask);
void se_human_runtime_set_event_callback(SEHumanRuntime *runtime,SEHumanAnimationEvent callback,void *userData);
#endif
