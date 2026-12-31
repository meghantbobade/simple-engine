#include "se/animation/object.h"
#include "se/animation/human.h"
#include <stdio.h>
#include <math.h>
int main(void){
    SEObjectKey keys[2]={0};keys[0].time=0;keys[0].value=(SETransform){{0,0,0},{0,0,0},{1,1,1}};keys[1].time=2;keys[1].value=(SETransform){{2,0,0},{0,90,0},{1,1,1}};
    SEObjectClip c={keys,2,2,false};SEObjectAnimator o=se_object_animator_create(c);se_object_animator_play(&o);SETransform t=se_object_animator_update(&o,1);if(fabsf(t.position.x-1)>0.001f){puts("object interpolation failed");return 1;}
    SEHumanReport r;SEHumanAnimation*a=se_human_animation_load("assets/animation/human/cesium_man.glb",&r);if(!a){printf("human load failed: %s\n",r.message);return 1;}if(r.skins<1||r.clips<1||r.joints<1){puts("rig or clips missing");return 1;}printf("human GLB: %u nodes, %u skins, %u clips\n",r.joints,r.skins,r.clips);for(unsigned i=0;i<r.clips;i++)printf("clip %u: %s %.3fs\n",i,se_human_clip_name(a,i),se_human_clip_duration(a,i));if(!se_human_play(a,0,true,1)){puts("play failed");return 1;}se_human_update(a,0.25f);SEJointPose p;if(!se_human_sample_joint(a,0,&p)){puts("pose sample failed");return 1;}se_human_animation_release(a);puts("animation tests passed");return 0;
}
