#include "se/render.h"
#include "rlgl.h"
#include <stdio.h>
#include <stdlib.h>

/* Windowed check of batched and individual transforms on the same scene. */
int main(void) {
    InitWindow(800,500,"SE 3.7 - Rendering parity check");
    SetTargetFPS(0);
    Renderer *r=RenderCreate(RenderDefaults());
    World *w=WorldCreate();
    if(!r || !w) { WorldDestroy(w); RenderDestroy(r); CloseWindow(); return 1; }
    for(int i=0;i<12;i++) {
        ObjectSpec s=ObjectDefaults();
        s.transform.position=(Vector3){(i%4-1.5f)*2.2f,0.8f,(i/4-1)*2.2f};
        s.transform.scale=(Vector3){1.3f,1.6f,0.65f};
        s.transform.rotation=(Vector3){i*7.0f,i*23.0f,i*3.0f};
        s.color=(Color){105,164,210,255};
        create.cube(w,s);
    }
    ObjectSpec s=ObjectDefaults(); s.transform.position=(Vector3){0,0,-5};
    create.capsule(w,s); create.cylinder(w,s);
    Camera3D cam={(Vector3){10,9,13},(Vector3){0,0.5f,0},(Vector3){0,1,0},48,CAMERA_PERSPECTIVE};
    Color bg={40,55,70,255}; RenderBackground(r,bg);
    unsigned char *images[2]={NULL,NULL};
    int frame=0;
    while(frame<8 && !WindowShouldClose()) {
        int mode=frame<4?0:1;
        RenderSetInstancing(r,mode==0);
        BeginDrawing(); ClearBackground(bg); RenderBegin(r,cam);
        RenderWorld(r,w,cam); RenderEnd(r); EndDrawing();
        if(frame==3 || frame==7) images[mode]=rlReadScreenPixels(GetScreenWidth(),GetScreenHeight());
        frame++;
    }
    int result=1;
    if(images[0] && images[1]) {
        int pixels=GetScreenWidth()*GetScreenHeight(),different=0,covered=0;
        for(int i=0;i<pixels;i++) {
            int j=4*i;
            int error=abs(images[0][j]-images[1][j])+abs(images[0][j+1]-images[1][j+1])+
                      abs(images[0][j+2]-images[1][j+2]);
            if(error>18) different++;
            int contrast=abs(images[0][j]-images[0][0])+abs(images[0][j+1]-images[0][1])+
                         abs(images[0][j+2]-images[0][2]);
            if(contrast>18) covered++;
        }
        double ratio=(double)different/pixels;
        printf("%s: %.3f%% of pixels differ significantly, %d scene pixels\n",RenderBackendName(),ratio*100,covered);
        result=ratio>0.03 || covered<pixels/100?1:0;
    }
    for(int i=0;i<2;i++) if(images[i]) MemFree(images[i]);
    WorldDestroy(w); RenderDestroy(r); CloseWindow(); return result;
}
