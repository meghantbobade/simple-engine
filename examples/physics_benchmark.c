#include "se/engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double Now(void) {
    struct timespec t;
    timespec_get(&t,TIME_UTC);
    return (double)t.tv_sec+(double)t.tv_nsec/1e9;
}
int main(int argc,char **argv) {
    int bodies=384,frames=120;
    for(int i=1;i+1<argc;i+=2) {
        if(!strcmp(argv[i],"--bodies")) bodies=atoi(argv[i+1]);
        else if(!strcmp(argv[i],"--frames")) frames=atoi(argv[i+1]);
        else return 2;
    }
    if(bodies<1 || bodies>1000 || frames<1 || frames>100000) {
        fprintf(stderr,"Usage: physics_benchmark [--bodies 1..1000] [--frames 1..100000]\n"); return 2;
    }
    World *w=WorldCreate(); if(!w) return 1;
    ObjectSpec s=ObjectDefaults(); s.body=StaticBody(SE_CUBE);
    s.transform.position=(Vector3){0,-0.5f,0}; s.transform.scale=(Vector3){40,1,40};
    if(!create.cube(w,s)) { WorldDestroy(w); return 1; }
    for(int i=0;i<bodies;i++) {
        s=ObjectDefaults(); s.body=DynamicBody(SE_CUBE,1);
        s.transform.position=(Vector3){(i%8-3.5f)*1.05f,0.55f+(i/64)*1.05f,((i/8)%8-3.5f)*1.05f};
        if(!create.cube(w,s)) { WorldDestroy(w); return 1; }
    }
    for(int i=0;i<30;i++) WorldStep(w,1.0f/60);
    double start=Now();
    for(int i=0;i<frames;i++) WorldStep(w,1.0f/60);
    double ms=(Now()-start)*1000;
    PhysicsMetrics m=PhysicsGetMetrics(w);
    printf("%s | %d bodies | %d frames | %.3f ms/frame | contacts %d | sleeping %d\n",
           PhysicsBackendName(),bodies,frames,ms/frames,m.contacts,m.sleepingBodies);
    WorldDestroy(w); return 0;
}
