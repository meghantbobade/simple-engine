#include "se/agent.h"
#include "rlgl.h"
#include <math.h>

Entity SEAgentFind(World *w,const char *name) { return entity.find(w,name); }
bool SEAgentInspect(World *w,const char *name,SEObjectInfo *out) {
    Entity e=SEAgentFind(w,name); return e && SEInspectObject(w,e,out);
}
size_t SEAgentInspectJson(World *w,const char *name,char *out,size_t capacity) {
    Entity e=SEAgentFind(w,name); return e?SEInspectObjectJson(w,e,out,capacity):0;
}
size_t SEAgentSceneJson(World *w,char *out,size_t capacity) {
    return SEInspectSceneJson(w,out,capacity);
}
Entity SEAgentCreate(World *w,Shape shape,const char *name,SETransform t,Color color,BodySpec body) {
    ObjectSpec spec={name,t,color,body};
    switch(shape) {
        case SE_CUBE:return create.cube(w,spec);
        case SE_SPHERE:return create.sphere(w,spec);
        case SE_CYLINDER:return create.cylinder(w,spec);
        case SE_CAPSULE:return create.capsule(w,spec);
        default:return 0;
    }
}
bool SEAgentSetTransform(World *w,const char *name,SETransform t) {
    Entity e=SEAgentFind(w,name); return e && transform.set(w,e,t);
}
bool SEAgentSetVisible(World *w,const char *name,bool visible) {
    Entity e=SEAgentFind(w,name); if(!e) return false; EntitySetVisible(w,e,visible); return true;
}
bool SEAgentDestroy(World *w,const char *name) {
    Entity e=SEAgentFind(w,name); if(!e) return false; entity.destroy(w,e); return true;
}
bool SEAgentSaveScene(World *w,const char *path) { return scene.save(w,path); }
bool SEAgentCaptureScreenshot(const char *path) {
    return SEAgentCaptureViewportScreenshot(path,(Rectangle){0,0,(float)GetScreenWidth(),(float)GetScreenHeight()});
}
bool SEAgentCaptureViewportScreenshot(const char *path,Rectangle viewport) {
    if(!path||!path[0]||!IsWindowReady()||viewport.width<=0||viewport.height<=0) return false;
    int width=GetRenderWidth(),height=GetRenderHeight(),screenW=GetScreenWidth(),screenH=GetScreenHeight();
    if(width<=0||height<=0||screenW<=0||screenH<=0) return false;
    Image image={0}; image.data=rlReadScreenPixels(width,height); image.width=width; image.height=height;
    image.mipmaps=1; image.format=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    if(!image.data || image.width<=0 || image.height<=0) {
        if(image.data) UnloadImage(image);
        return false;
    }
    float sx=(float)width/screenW,sy=(float)height/screenH;
    int x0=(int)floorf(viewport.x*sx),y0=(int)floorf(viewport.y*sy);
    int x1=(int)ceilf((viewport.x+viewport.width)*sx),y1=(int)ceilf((viewport.y+viewport.height)*sy);
    x0=x0<0?0:x0; y0=y0<0?0:y0; x1=x1>width?width:x1; y1=y1>height?height:y1;
    if(x1<=x0||y1<=y0) { UnloadImage(image); return false; }
    if(x0||y0||x1!=width||y1!=height) ImageCrop(&image,(Rectangle){(float)x0,(float)y0,(float)(x1-x0),(float)(y1-y0)});
    bool saved=ExportImage(image,path);
    UnloadImage(image);
    return saved;
}
