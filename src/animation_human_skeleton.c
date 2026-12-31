#include "se/animation/human_skeleton.h"
#include <string.h>

#define J(id,name,parent) { SE_HUMAN_JOINT_##id, "se_" name, SE_HUMAN_JOINT_##parent }
#define ROOT(id,name) { SE_HUMAN_JOINT_##id, "se_" name, SE_HUMAN_JOINT_INVALID }

static const SEHumanJointInfo joints[SE_HUMAN_JOINT_COUNT] = {
    ROOT(ROOT,"root"),
    J(PELVIS,"pelvis",ROOT),
    J(SPINE_01,"spine_01",PELVIS), J(SPINE_02,"spine_02",SPINE_01), J(SPINE_03,"spine_03",SPINE_02),
    J(NECK,"neck",SPINE_03), J(HEAD,"head",NECK),
    J(CLAVICLE_L,"clavicle_l",SPINE_03), J(UPPER_ARM_L,"upper_arm_l",CLAVICLE_L),
    J(LOWER_ARM_L,"lower_arm_l",UPPER_ARM_L), J(HAND_L,"hand_l",LOWER_ARM_L),
    J(THUMB_01_L,"thumb_01_l",HAND_L), J(THUMB_02_L,"thumb_02_l",THUMB_01_L), J(THUMB_03_L,"thumb_03_l",THUMB_02_L),
    J(INDEX_01_L,"index_01_l",HAND_L), J(INDEX_02_L,"index_02_l",INDEX_01_L), J(INDEX_03_L,"index_03_l",INDEX_02_L),
    J(MIDDLE_01_L,"middle_01_l",HAND_L), J(MIDDLE_02_L,"middle_02_l",MIDDLE_01_L), J(MIDDLE_03_L,"middle_03_l",MIDDLE_02_L),
    J(RING_01_L,"ring_01_l",HAND_L), J(RING_02_L,"ring_02_l",RING_01_L), J(RING_03_L,"ring_03_l",RING_02_L),
    J(PINKY_01_L,"pinky_01_l",HAND_L), J(PINKY_02_L,"pinky_02_l",PINKY_01_L), J(PINKY_03_L,"pinky_03_l",PINKY_02_L),
    J(CLAVICLE_R,"clavicle_r",SPINE_03), J(UPPER_ARM_R,"upper_arm_r",CLAVICLE_R),
    J(LOWER_ARM_R,"lower_arm_r",UPPER_ARM_R), J(HAND_R,"hand_r",LOWER_ARM_R),
    J(THUMB_01_R,"thumb_01_r",HAND_R), J(THUMB_02_R,"thumb_02_r",THUMB_01_R), J(THUMB_03_R,"thumb_03_r",THUMB_02_R),
    J(INDEX_01_R,"index_01_r",HAND_R), J(INDEX_02_R,"index_02_r",INDEX_01_R), J(INDEX_03_R,"index_03_r",INDEX_02_R),
    J(MIDDLE_01_R,"middle_01_r",HAND_R), J(MIDDLE_02_R,"middle_02_r",MIDDLE_01_R), J(MIDDLE_03_R,"middle_03_r",MIDDLE_02_R),
    J(RING_01_R,"ring_01_r",HAND_R), J(RING_02_R,"ring_02_r",RING_01_R), J(RING_03_R,"ring_03_r",RING_02_R),
    J(PINKY_01_R,"pinky_01_r",HAND_R), J(PINKY_02_R,"pinky_02_r",PINKY_01_R), J(PINKY_03_R,"pinky_03_r",PINKY_02_R),
    J(THIGH_L,"thigh_l",PELVIS), J(CALF_L,"calf_l",THIGH_L), J(FOOT_L,"foot_l",CALF_L), J(TOE_L,"toe_l",FOOT_L),
    J(THIGH_R,"thigh_r",PELVIS), J(CALF_R,"calf_r",THIGH_R), J(FOOT_R,"foot_r",CALF_R), J(TOE_R,"toe_r",FOOT_R)
};

#undef J
#undef ROOT

unsigned se_human_skeleton_joint_count(void) {
    return (unsigned)SE_HUMAN_JOINT_COUNT;
}

bool se_human_skeleton_joint_info(SEHumanJoint joint,SEHumanJointInfo *out) {
    if(!out || joint<0 || joint>=SE_HUMAN_JOINT_COUNT) return false;
    *out=joints[joint];
    return true;
}

SEHumanJoint se_human_skeleton_find_joint(const char *name) {
    if(!name) return SE_HUMAN_JOINT_INVALID;
    for(int i=0;i<SE_HUMAN_JOINT_COUNT;i++)
        if(strcmp(name,joints[i].name)==0) return (SEHumanJoint)i;
    return SE_HUMAN_JOINT_INVALID;
}
