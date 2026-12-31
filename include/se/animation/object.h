#ifndef SE_ANIMATION_OBJECT_H
#define SE_ANIMATION_OBJECT_H
#include "se/types.h"
typedef struct { float time; SETransform value; } SEObjectKey;
typedef struct { const SEObjectKey *keys; unsigned count; float duration; bool loop; } SEObjectClip;
typedef struct { SEObjectClip clip; float time,speed; bool playing; } SEObjectAnimator;
SEObjectAnimator se_object_animator_create(SEObjectClip clip);
void se_object_animator_play(SEObjectAnimator *a);
void se_object_animator_pause(SEObjectAnimator *a);
void se_object_animator_seek(SEObjectAnimator *a,float time);
void se_object_animator_set_speed(SEObjectAnimator *a,float speed);
SETransform se_object_animator_update(SEObjectAnimator *a,float dt);
#endif
