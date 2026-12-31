#include "se/engine.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool Near(Vector3 a,Vector3 b) {
    return fabsf(a.x-b.x)<0.001f && fabsf(a.y-b.y)<0.001f && fabsf(a.z-b.z)<0.001f;
}

int main(void) {
    World *world=WorldCreate();
    if(!world) { puts("inspect test world creation failed"); return 1; }
    ObjectSpec parentSpec=ObjectDefaults(); parentSpec.name="Root Node";
    parentSpec.transform.position=(Vector3){2,3,4};
    Entity parent=create.cube(world,parentSpec);
    ObjectSpec childSpec=ObjectDefaults(); childSpec.name="Player \"One\"";
    childSpec.transform.position=(Vector3){1,0,0};
    Entity child=create.capsule(world,childSpec);
    if(!parent||!child||!entity.parent(world,child,parent)) { puts("inspect test setup failed");WorldDestroy(world);return 1; }
    ObjectSpec bodySpec=ObjectDefaults(); bodySpec.name="Body"; bodySpec.body=DynamicBody(SE_CAPSULE,3.0f);
    Entity body=create.capsule(world,bodySpec);
    if(!body) { puts("inspect body setup failed");WorldDestroy(world);return 1; }
    EntitySetVisible(world,parent,false);
    typedef struct { int hp; } Health;
    ComponentType health=component.registerType(world,"Health",sizeof(Health));
    Health *value=(Health*)component.add(world,child,health);
    if(!value) { puts("inspect component setup failed");WorldDestroy(world);return 1; }
    value->hp=75;

    SEObjectInfo info;
    if(!SEInspectObject(world,child,&info) || info.parent!=parent || strcmp(info.name,"Player \"One\"")!=0 ||
       info.body.type!=BODY_NONE || info.childCount!=0 ||
       info.componentCount!=1 || strcmp(info.componentNames[0],"Health")!=0 ||
       !Near(info.localTransform.position,(Vector3){1,0,0}) ||
       !Near(info.worldTransform.position,(Vector3){3,3,4})) {
        puts("object snapshot did not report expected details");WorldDestroy(world);return 1;
    }
    char namedJson[4096];
    if(SEAgentFind(world,"Player \"One\"")!=child ||
       !SEAgentInspect(world,"Player \"One\"",&info) ||
       !SEAgentInspectJson(world,"Player \"One\"",namedJson,sizeof(namedJson)) ||
       !SEAgentSetTransform(world,"Player \"One\"",info.localTransform) ||
       SEAgentFind(world,"missing")!=0) {
        puts("agent bridge lookup/edit failed");WorldDestroy(world);return 1;
    }
    Entity agentCreated=SEAgentCreate(world,SE_SPHERE,"Agent Probe",TransformIdentity(),BLUE,ObjectDefaults().body);
    if(!agentCreated || !SEAgentDestroy(world,"Agent Probe")) {
        puts("agent bridge create/delete failed");WorldDestroy(world);return 1;
    }
    SEObjectInfo bodyInfo;
    if(!SEInspectObject(world,body,&bodyInfo) || bodyInfo.body.type!=BODY_DYNAMIC ||
       bodyInfo.body.shape!=SE_CAPSULE || bodyInfo.mass<=0.0f || !info.visible) {
        puts("physics or visibility data missing");WorldDestroy(world);return 1;
    }
    char json[4096]; size_t required=SEInspectObjectJson(world,child,json,sizeof(json));
    if(!required || !strstr(json,"Player \\\"One\\\"") || !strstr(json,"Health") || !strstr(json,"capsule")) {
        printf("object JSON snapshot failed: %s\n",json);WorldDestroy(world);return 1;
    }
    SESceneInfo summary; SEObjectInfo objects[4];
    unsigned count=SEInspectScene(world,objects,4,&summary);
    if(count!=3 || summary.entityCount!=3 || summary.visibleCount!=2 || summary.bodyCount!=1 ||
       objects[0].entity!=parent || objects[1].entity!=child || objects[2].entity!=body) {
        puts("scene snapshot did not enumerate expected objects");WorldDestroy(world);return 1;
    }
    char sceneJson[8192];
    if(!SEInspectSceneJson(world,sceneJson,sizeof(sceneJson)) || !strstr(sceneJson,"\"objects\"") ||
       !strstr(sceneJson,"Player \\\"One\\\"")) {
        puts("scene JSON snapshot failed");WorldDestroy(world);return 1;
    }
    if(SEInspectObjectJson(world,0,json,sizeof(json))!=0) { puts("invalid entity should fail inspection");WorldDestroy(world);return 1; }
    puts("inspection passed: object fields, hierarchy, components, scene list and JSON");
    WorldDestroy(world); return 0;
}
