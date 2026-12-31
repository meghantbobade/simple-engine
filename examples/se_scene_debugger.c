#include "se/engine.h"
#include "raymath.h"
#include <stdio.h>
#include <string.h>

/* Small native editor shell demonstrating inspection, hierarchy, and two views. */
static const int W=1440,H=900;
static Color panel=(Color){32,36,44,255}, panel2=(Color){43,48,58,255};
static Camera3D MakeCamera(Vector3 p,Vector3 target) {
    Camera3D c={0}; c.position=p; c.target=target; c.up=(Vector3){0,1,0};
    c.fovy=45; c.projection=CAMERA_PERSPECTIVE; return c;
}
static void Label(const char *s,int x,int y,int size,Color c) { DrawText(s,x,y,size,c); }
static bool Hit(Rectangle r,Vector2 p) { return CheckCollisionPointRec(p,r); }
static void CreateDemo(World *w) {
    ObjectSpec o=ObjectDefaults();
    o.transform.position=(Vector3){0,-.55f,0}; o.transform.scale=(Vector3){14,1,12};
    o.color=(Color){90,107,119,255}; o.body=StaticBody(SE_CUBE); o.name="Ground"; create.cube(w,o);
    o=ObjectDefaults(); o.transform.position=(Vector3){-2,1,0}; o.color=(Color){230,105,65,255};
    o.body=DynamicBody(SE_CUBE,2); o.name="Physics Cube"; create.cube(w,o);
    o=ObjectDefaults(); o.transform.position=(Vector3){1,1,0}; o.color=(Color){65,155,225,255};
    o.name="Sphere"; create.sphere(w,o);
    o=ObjectDefaults(); o.transform.position=(Vector3){3,1,0}; o.color=(Color){110,205,130,255};
    o.name="Capsule"; create.capsule(w,o);
}
static void DrawObjectList(World *w,Entity *selected,Rectangle area) {
    DrawRectangleRec(area,panel); Label("SCENE HIERARCHY",area.x+12,area.y+12,16,RAYWHITE);
    Entity rows[128]; unsigned count=SEInspectScene(w,NULL,0,NULL); if(count>128) count=128;
    SEObjectInfo *items=(SEObjectInfo*)MemAlloc(sizeof(SEObjectInfo)*count);
    if(items) SEInspectScene(w,items,count,NULL);
    float y=area.y+42;
    for(unsigned i=0;items && i<count;i++) {
        Rectangle row={area.x+6,y,area.width-12,27};
        if(items[i].entity==*selected) DrawRectangleRec(row,(Color){66,87,112,255});
        Label(items[i].name[0]?items[i].name:"Object",row.x+8,row.y+5,15,items[i].visible?RAYWHITE:GRAY);
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && Hit(row,GetMousePosition())) *selected=items[i].entity;
        y+=29; rows[i]=items[i].entity;
    }
    (void)rows; if(items) MemFree(items);
}
static void DrawInspector(World *w,Entity selected,Rectangle area) {
    DrawRectangleRec(area,panel); Label("INSPECTOR",area.x+12,area.y+12,16,RAYWHITE);
    SEObjectInfo i;
    if(!SEInspectObject(w,selected,&i)) { Label("Select an object",area.x+12,area.y+42,15,GRAY); return; }
    char text[128]; float y=area.y+42;
#define LINE(fmt,...) do { snprintf(text,sizeof(text),fmt,__VA_ARGS__); Label(text,area.x+12,(int)y,14,(Color){210,215,224,255}); y+=21; } while(0)
    LINE("%s  [id %u]",i.name,(unsigned)i.entity);
    LINE("Shape: %d   Visible: %s",(int)i.shape,i.visible?"yes":"no");
    LINE("Position: %.2f, %.2f, %.2f",i.worldTransform.position.x,i.worldTransform.position.y,i.worldTransform.position.z);
    LINE("Rotation: %.1f, %.1f, %.1f",i.worldTransform.rotation.x,i.worldTransform.rotation.y,i.worldTransform.rotation.z);
    LINE("Scale: %.2f, %.2f, %.2f",i.worldTransform.scale.x,i.worldTransform.scale.y,i.worldTransform.scale.z);
    LINE("Body: %s   Mass: %.2f",i.hasBody?"yes":"no",i.mass);
    LINE("Velocity: %.2f, %.2f, %.2f",i.linearVelocity.x,i.linearVelocity.y,i.linearVelocity.z);
    LINE("Children: %u   Colliders: %u",i.childCount,i.colliderCount);
    LINE("Components: %u",i.componentCount);
    for(unsigned k=0;k<i.componentCount && y<area.y+area.height-160;k++) { Label(i.componentNames[k],area.x+20,(int)y,13,GRAY); y+=18; }
    DrawLine((int)area.x+10,(int)y+2,(int)(area.x+area.width-10),(int)y+2,(Color){70,76,88,255}); y+=12;
    Label("Transform controls",area.x+12,(int)y,14,RAYWHITE); y+=24;
    const char *names[]={"X-","X+","Y-","Y+","Z-","Z+","Yaw-","Yaw+"};
    for(int b=0;b<8;b++) {
        Rectangle r={area.x+10+(b%2)*112,y+(b/2)*34,102,27};
        DrawRectangleRec(r,panel2); DrawRectangleLinesEx(r,1,(Color){77,84,98,255});
        Label(names[b],r.x+34,r.y+5,14,RAYWHITE);
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&Hit(r,GetMousePosition())) {
            SETransform t=i.localTransform;
            if(b<6) { int axis=b/2; float d=(b%2)?0.25f:-0.25f; if(axis==0)t.position.x+=d; if(axis==1)t.position.y+=d; if(axis==2)t.position.z+=d; }
            else t.rotation.y+=(b%2)?15.0f:-15.0f;
            transform.set(w,selected,t);
        }
    }
#undef LINE
}
static bool InView(Rectangle r,Vector2 p) { return Hit(r,p); }
static void PickObject(World *w,Entity *selected,Rectangle view,Camera3D cam) {
    Vector2 m=GetMousePosition(); if(!InView(view,m) || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    float nx=2.0f*(m.x-view.x)/view.width-1.0f, ny=1.0f-2.0f*(m.y-view.y)/view.height;
    float f=0.41421356f, aspect=view.width/view.height; /* tan(45 degrees / 2) */
    Vector3 forward=Vector3Normalize(Vector3Subtract(cam.target,cam.position));
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,cam.up));
    Vector3 up=Vector3CrossProduct(right,forward);
    Vector3 dir=Vector3Normalize(Vector3Add(forward,Vector3Add(Vector3Scale(right,nx*f*aspect),Vector3Scale(up,ny*f))));
    Ray ray={cam.position,dir}; unsigned n=SEInspectScene(w,NULL,0,NULL); if(n>256)n=256;
    SEObjectInfo *items=(SEObjectInfo*)MemAlloc(sizeof(SEObjectInfo)*n); float best=1e30f;
    if(items) { SEInspectScene(w,items,n,NULL); for(unsigned k=0;k<n;k++) {
        RayCollision hit=GetRayCollisionBox(ray,items[k].bounds);
        if(hit.hit && hit.distance<best) { best=hit.distance; *selected=items[k].entity; }
    } MemFree(items); }
}
int main(int argc,char **argv) {
    bool test=(argc>1 && strcmp(argv[1],"--test")==0);
    SetConfigFlags(test?FLAG_WINDOW_HIDDEN:FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(test?640:W,test?480:H,test?"SE Editor Test":"Simple Engine 5.5 | Scene Editor"); SetTargetFPS(60);
    Renderer *renderer=RenderCreate(RenderDefaults()); World *world=WorldCreate();
    if(!renderer||!world) { WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 2; }
    CreateDemo(world); Entity selected=entity.find(world,"Physics Cube");
    Camera3D sceneCam=MakeCamera((Vector3){8,7,10},(Vector3){0,1,0});
    Camera3D gameCam=MakeCamera((Vector3){7,5,8},(Vector3){0,1,0}); bool playing=false;
    unsigned objectSerial=1;
    if(test) {
        SEObjectInfo info; if(!SEInspectObject(world,selected,&info)) return 3;
        RenderSun(renderer,(SunSpec){{-0.5f,-1.0f,-0.4f},(Color){255,238,215,255},1.6f});
        RenderAmbient(renderer,(Color){185,205,230,255},0.55f);
        BeginDrawing(); ClearBackground(RAYWHITE);
        RenderBegin(renderer,sceneCam); RenderWorld(renderer,world,sceneCam); RenderEnd(renderer);
        bool captured=SEAgentCaptureScreenshot("editor_test.png"); EndDrawing();
        if(!captured) { WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 4; }
        WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
    }
    while(!WindowShouldClose()) {
        float dt=GetFrameTime(); if(playing) WorldStep(world,dt);
        RenderSun(renderer,(SunSpec){{-0.5f,-1.0f,-0.4f},(Color){255,238,215,255},1.6f});
        RenderAmbient(renderer,(Color){185,205,230,255},0.55f);
        if(IsKeyPressed(KEY_SPACE)) playing=!playing;
        int sw=GetScreenWidth(),sh=GetScreenHeight();
        Rectangle hierarchy={0,42,220,(float)sh-42}, inspector={(float)sw-280,42,280,(float)sh-42};
        float gap=8, viewX=228, viewW=(sw-220-280-24-gap)/2.0f, viewH=(float)sh-76;
        Rectangle sceneView={viewX,42,viewW,viewH}, gameView={viewX+viewW+gap,42,viewW,viewH};
        PickObject(world,&selected,sceneView,sceneCam);
        BeginDrawing(); ClearBackground((Color){20,23,29,255});
        DrawRectangle(0,0,sw,36,(Color){25,29,36,255});
        Label("SE 5.5     FILE  EDIT  VIEW",12,10,15,RAYWHITE);
        Rectangle play={250,5,84,26}; DrawRectangleRec(play,playing?(Color){125,72,55,255}:(Color){53,103,74,255});
        Label(playing?"PAUSE [SPACE]":"PLAY [SPACE]",play.x+7,play.y+6,13,RAYWHITE);
        Rectangle buttons[5]={{344,5,54,26},{402,5,68,26},{474,5,72,26},{550,5,80,26},{634,5,56,26}};
        const char *buttonText[5]={"SAVE","+ CUBE","+ SPHERE","DUPLICATE","DELETE"};
        for(int b=0;b<5;b++) { DrawRectangleRec(buttons[b],panel2); DrawRectangleLinesEx(buttons[b],1,(Color){77,84,98,255}); Label(buttonText[b],buttons[b].x+6,buttons[b].y+6,12,RAYWHITE); }
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 mp=GetMousePosition();
            if(Hit(buttons[0],mp)) scene.save(world,"editor_scene.se");
            if(Hit(buttons[1],mp) || Hit(buttons[2],mp)) {
                ObjectSpec o=ObjectDefaults(); o.transform.position=(Vector3){(float)(objectSerial%3)*1.3f,2.5f,0};
                o.color=Hit(buttons[1],mp)?(Color){230,130,65,255}:(Color){90,160,230,255};
                char name[48]; snprintf(name,sizeof(name),"Added %u",objectSerial++); o.name=name;
                selected=Hit(buttons[1],mp)?create.cube(world,o):create.sphere(world,o);
            }
            if(Hit(buttons[3],mp) && entity.alive(world,selected)) selected=entity.duplicate(world,selected);
            if(Hit(buttons[4],mp) && entity.alive(world,selected)) { entity.destroy(world,selected); selected=0; }
        }
        Label("SCENE",sceneView.x+8,23,12,GRAY); Label("GAME",gameView.x+8,23,12,GRAY);
        DrawRectangleRec(sceneView,(Color){50,67,80,255});
        RenderBeginViewport(renderer,sceneCam,sceneView); RenderWorld(renderer,world,sceneCam); RenderEnd(renderer);
        DrawRectangleRec(gameView,(Color){71,98,116,255});
        RenderBeginViewport(renderer,gameCam,gameView); RenderWorld(renderer,world,gameCam); RenderEnd(renderer);
        DrawRectangleLinesEx(sceneView,1,(Color){93,106,123,255}); DrawRectangleLinesEx(gameView,1,(Color){93,106,123,255});
        DrawObjectList(world,&selected,hierarchy); DrawInspector(world,selected,inspector);
        Label("Click scene to select  |  Space: play/pause  |  Scene and Game show the live world",238,sh-24,13,GRAY);
        EndDrawing();
    }
    WorldDestroy(world); RenderDestroy(renderer); CloseWindow(); return 0;
}
