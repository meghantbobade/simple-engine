#include "se/asset.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int Compare(const void *a,const void *b) {
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}
static int Option(int argc,char **argv,const char *name,int fallback,int lo,int hi) {
    for(int i=1;i+1<argc;i++) if(!strcmp(argv[i],name)) {
        int v=atoi(argv[i+1]); return v<lo?lo:v>hi?hi:v;
    }
    return fallback;
}
int main(int argc,char **argv) {
    int frames=Option(argc,argv,"--frames",300,1,10000);
    int warmup=Option(argc,argv,"--warmup",60,0,10000);
    int width=Option(argc,argv,"--width",1280,320,3840);
    int height=Option(argc,argv,"--height",720,240,2160);
    bool instances=true;
    for(int i=1;i<argc;i++) if(!strcmp(argv[i],"--no-instances")) instances=false;
    double *times=calloc((size_t)frames,sizeof(*times));
    if(!times) return 1;
    InitWindow(width,height,"SE 3.9 - Rendering benchmark");
    SetTargetFPS(0); SetExitKey(KEY_ESCAPE);
    Renderer *r=RenderCreate(RenderDefaults()); World *world=WorldCreate();
    if(!r || !world) { WorldDestroy(world); RenderDestroy(r); CloseWindow(); free(times); return 1; }
    RenderSetInstancing(r,instances);
    ObjectSpec floor=ObjectDefaults(); floor.transform.position=(Vector3){0,-0.5f,0};
    floor.transform.scale=(Vector3){48,1,48}; floor.color=(Color){75,85,95,255}; create.cube(world,floor);
    for(int x=0;x<20;x++) for(int z=0;z<20;z++) {
        ObjectSpec s=ObjectDefaults();
        s.transform.position=(Vector3){(x-9.5f)*2,0.5f+(float)((x+z)%4)*0.16f,(z-9.5f)*2};
        s.transform.scale=(Vector3){0.85f,1+(float)((x+z)%4)*0.32f,0.85f};
        s.color=(Color){95,155,205,255}; create.cube(world,s);
    }
    GLBReport report; GLBAssetID model=RenderLoadGLB(r,"assets/sample.glb",&report);
    if(!model) { fprintf(stderr,"Benchmark asset: %s\n",report.message); WorldDestroy(world); RenderDestroy(r); CloseWindow(); free(times); return 1; }
    Camera3D cam={(Vector3){28,23,30},(Vector3){0,0,0},(Vector3){0,1,0},50,CAMERA_PERSPECTIVE};
    Color bg={40,55,70,255}; RenderBackground(r,bg);
    int done=0,step=0;
    while(!WindowShouldClose() && done<frames) {
        double start=GetTime();
        BeginDrawing(); ClearBackground(bg); RenderBegin(r,cam);
        RenderWorld(r,world,cam);
        for(int i=0;i<8;i++) {
            SETransform t=TransformIdentity(); t.position=(Vector3){-14+i*4,1,-22};
            RenderDrawGLB(r,model,t);
        }
        RenderEnd(r);
        DrawText(TextFormat("%s | %s | %d / %d",RenderBackendName(),instances?"instances enabled":"instances disabled",done,frames),12,12,18,WHITE);
        EndDrawing();
        double elapsed=(GetTime()-start)*1000;
        if(step++>=warmup) times[done++]=elapsed;
    }
    if(done) {
        double sum=0; for(int i=0;i<done;i++) sum+=times[i];
        qsort(times,(size_t)done,sizeof(*times),Compare);
        int p95=(int)ceil(0.95*done)-1;
        RenderStats s=RenderGetStats(r);
        printf("backend=%s resolution=%dx%d instances=%s frames=%d avg_ms=%.3f fps=%.2f p50_ms=%.3f p95_ms=%.3f submits=%d culled=%d\n",
            RenderBackendName(),width,height,RenderSupportsInstancing()?(instances?"on":"off"):"unsupported",done,sum/done,1000.0/(sum/done),
            times[(done-1)/2],times[p95],s.drawCalls,s.culled);
    }
    RenderReleaseGLB(r,model); WorldDestroy(world); RenderDestroy(r); CloseWindow(); free(times); return 0;
}
