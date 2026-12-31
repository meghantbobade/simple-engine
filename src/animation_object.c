#include "se/animation/object.h"
#include <math.h>
static float clampf(float x,float a,float b){return fmaxf(a,fminf(b,x));}
static Vector3 mix3(Vector3 a,Vector3 b,float t){return (Vector3){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};}
SEObjectAnimator se_object_animator_create(SEObjectClip c){return (SEObjectAnimator){c,0,1,false};}
void se_object_animator_play(SEObjectAnimator*a){if(a)a->playing=true;}
void se_object_animator_pause(SEObjectAnimator*a){if(a)a->playing=false;}
void se_object_animator_seek(SEObjectAnimator*a,float t){if(a)a->time=fmaxf(0,t);}
void se_object_animator_set_speed(SEObjectAnimator*a,float s){if(a)a->speed=s;}
SETransform se_object_animator_update(SEObjectAnimator*a,float dt){SETransform z={0};if(!a||!a->clip.keys||!a->clip.count)return z;float d=a->clip.duration;if(a->playing&&isfinite(dt)&&dt>0)a->time+=dt*a->speed;if(d>0){if(a->clip.loop){a->time=fmodf(a->time,d);if(a->time<0)a->time+=d;}else{a->time=clampf(a->time,0,d);if(a->time>=d)a->playing=false;}}unsigned i=0;while(i+1<a->clip.count&&a->clip.keys[i+1].time<a->time)i++;unsigned j=i+1<a->clip.count?i+1:i;float span=a->clip.keys[j].time-a->clip.keys[i].time,t=span>0?clampf((a->time-a->clip.keys[i].time)/span,0,1):0;SETransform x=a->clip.keys[i].value,y=a->clip.keys[j].value;return (SETransform){mix3(x.position,y.position,t),mix3(x.rotation,y.rotation,t),mix3(x.scale,y.scale,t)};}
