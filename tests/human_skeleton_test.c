#include "se/animation/human_skeleton.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    unsigned count=se_human_skeleton_joint_count();
    if(count!=53) { printf("canonical joint count mismatch: %u\n",count); return 1; }
    for(unsigned i=0;i<count;i++) {
        SEHumanJointInfo info;
        if(!se_human_skeleton_joint_info((SEHumanJoint)i,&info) || !info.name || !info.name[0]) {
            printf("missing canonical joint info at %u\n",i); return 1;
        }
        if(info.joint!=(SEHumanJoint)i || se_human_skeleton_find_joint(info.name)!=info.joint) {
            printf("joint name lookup mismatch at %u\n",i); return 1;
        }
        for(unsigned j=0;j<i;j++) {
            SEHumanJointInfo earlier;
            if(!se_human_skeleton_joint_info((SEHumanJoint)j,&earlier) || strcmp(info.name,earlier.name)==0) {
                printf("duplicate or invalid canonical name: %s\n",info.name); return 1;
            }
        }
        if(i==0) {
            if(info.parent!=SE_HUMAN_JOINT_INVALID || strcmp(info.name,"se_root")!=0) {
                puts("root definition is invalid"); return 1;
            }
        } else if(info.parent<0 || info.parent>=(SEHumanJoint)i) {
            printf("invalid parent for %s\n",info.name); return 1;
        }
    }
    if(se_human_skeleton_find_joint("SE_ROOT")!=SE_HUMAN_JOINT_INVALID ||
       se_human_skeleton_find_joint(NULL)!=SE_HUMAN_JOINT_INVALID) {
        puts("joint name lookup should be exact and null-safe"); return 1;
    }
    SEHumanJointInfo pelvis;
    if(!se_human_skeleton_joint_info(SE_HUMAN_JOINT_PELVIS,&pelvis) ||
       strcmp(pelvis.name,"se_pelvis")!=0 || pelvis.parent!=SE_HUMAN_JOINT_ROOT) {
        puts("canonical pelvis hierarchy is invalid"); return 1;
    }
    puts("canonical human skeleton passed: 53 unique names, valid hierarchy");
    return 0;
}
