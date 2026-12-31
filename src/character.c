#include "internal.h"
#include <math.h>

static bool Blocked(World *w,Entity e,BoundingBox a) {
    Slot *self=GetSlot(w,e);
    for(int i=0;i<CAP;i++) {
        Slot *s=&w->slots[i]; Entity other=MakeId(w,i);
        if(!s->used || other==e || s->body.type==BODY_NONE || s->body.trigger ||
           !(self->body.mask&s->body.layer) || !(s->body.mask&self->body.layer)) continue;
        BoundingBox b=BodyBounds(w,other);
        if(a.min.x<b.max.x && a.max.x>b.min.x && a.min.y<b.max.y && a.max.y>b.min.y &&
           a.min.z<b.max.z && a.max.z>b.min.z) return true;
    }
    return false;
}
static bool TryMove(World *w,Entity e,Vector3 d) {
    Slot *s=GetSlot(w,e); Vector3 old=s->local.position;
    s->local.position=Vector3Add(old,d);
    if(Blocked(w,e,BodyBounds(w,e))) { s->local.position=old; return false; }
    return true;
}
static Entity CreateCharacter(World *w,Vector3 p,CharacterSpec c) {
    if(!isfinite(c.radius)||!isfinite(c.height)||!isfinite(c.speed)||!isfinite(c.jumpSpeed)||!isfinite(c.stepHeight)||!isfinite(c.maxSlopeDegrees)||
       c.radius<=0 || c.height<2*c.radius || c.speed<0 || c.jumpSpeed<0 || c.stepHeight<0 ||
       (c.maxSlopeDegrees!=0&&(c.maxSlopeDegrees<=0||c.maxSlopeDegrees>=89))) return 0;
    ObjectSpec s=ObjectDefaults();
    s.transform.position=p; s.transform.scale=(Vector3){2*c.radius,c.height,2*c.radius};
    s.body=KinematicBody(SE_CAPSULE);
    Entity e=create.capsule(w,s);
    Slot *v=GetSlot(w,e); if(v) { v->hasCharacter=true; v->character=c; }
    return e;
}
static Entity CreateCharacterAtFeet(World *w,Vector3 feet,CharacterSpec c) {
    if(!isfinite(feet.x)||!isfinite(feet.y)||!isfinite(feet.z)) return 0;
    feet.y+=c.height*0.5f;
    return CreateCharacter(w,feet,c);
}
static bool FeetPosition(World *w,Entity e,Vector3 *out) {
    Slot *s=GetSlot(w,e);
    if(!s||!s->hasCharacter||!out) return false;
    *out=Vector3Transform((Vector3){0,-0.5f,0},WorldMatrix(w,e));
    return isfinite(out->x)&&isfinite(out->y)&&isfinite(out->z);
}
static void MoveCharacter(World *w,Entity e,Vector3 input,bool jump,float dt) {
    Slot *s=GetSlot(w,e);
    if(!s || !s->hasCharacter || !isfinite(dt) || dt<=0) return;
    dt=fminf(dt,0.05f);
    input.y=0;
    if(Vector3LengthSqr(input)>1) input=Vector3Normalize(input);
    Vector3 d=Vector3Scale(input,s->character.speed*dt);
#ifdef SE_PHYSICS_BOX3D
    Entity support=0; Vector3 platformVelocity={0};
    bool supported=BoxCharacterSupport(w,e,&support,&platformVelocity);
    if(supported && s->charVelocity<0) s->charVelocity=0;
    if(jump && supported) { s->charVelocity=s->character.jumpSpeed; supported=false; }
    s->charVelocity+=w->gravity.y*dt;
    Vector3 carry=supported?Vector3Scale(platformVelocity,dt):(Vector3){0};
    Vector3 horizontal=Vector3Add(d,(Vector3){carry.x,0,carry.z});
    Vector3 desired=Vector3Add(horizontal,(Vector3){0,s->charVelocity*dt+carry.y,0});
    Vector3 moved={0},groundNormal={0};
    if(!BoxCharacterMove(w,e,desired,&moved,&groundNormal)) return;
    /* Try one bounded step-up when horizontal motion was clipped. */
    if(supported && s->character.stepHeight>0 &&
       Vector3LengthSqr(Vector3Subtract((Vector3){moved.x,0,moved.z},horizontal))>0.0004f) {
        Vector3 upMove={0},forwardMove={0},downMove={0},stepNormal={0};
        float step=s->character.stepHeight;
        if(BoxCharacterMove(w,e,(Vector3){0,step,0},&upMove,&stepNormal) && upMove.y>step*0.8f &&
           BoxCharacterMove(w,e,Vector3Add(horizontal,(Vector3){0,0.02f,0}),&forwardMove,&stepNormal) &&
           Vector3LengthSqr(Vector3Subtract((Vector3){forwardMove.x,0,forwardMove.z},horizontal))<0.0025f &&
           BoxCharacterMove(w,e,(Vector3){0,-step-0.08f,0},&downMove,&stepNormal) &&
           stepNormal.y>=cosf((s->character.maxSlopeDegrees>0?s->character.maxSlopeDegrees:50.0f)*DEG2RAD)) {
            moved=Vector3Add(upMove,Vector3Add(forwardMove,downMove));
            groundNormal=stepNormal;
        }
    }
    s->local.position=Vector3Add(s->local.position,moved);
    float slope=s->character.maxSlopeDegrees>0?s->character.maxSlopeDegrees:50.0f;
    s->grounded=(groundNormal.y>=cosf(slope*DEG2RAD) || (supported && s->charVelocity<=0)) && s->charVelocity<=0;
    if(s->grounded) s->charVelocity=0;
    return;
#endif
    bool ground=!TryMove(w,e,(Vector3){0,-0.025f,0});
    if(!ground) s->local.position.y+=0.025f;
    if(jump && ground) s->charVelocity=s->character.jumpSpeed;
    s->charVelocity+=w->gravity.y*dt;
    int steps=(int)fmaxf(1,ceilf(fmaxf(fabsf(d.x),fmaxf(fabsf(d.z),fabsf(s->charVelocity*dt)))/0.08f));
    if(steps>128) steps=128;
    for(int i=0;i<steps;i++) {
        Vector3 delta={d.x/steps,0,0};
        for(int axis=0;axis<2;axis++) {
            if(axis) delta=(Vector3){0,0,d.z/steps};
            if(TryMove(w,e,delta)) continue;
            float step=s->character.stepHeight;
            if(ground && step>0 && TryMove(w,e,(Vector3){0,step,0})) {
                if(!TryMove(w,e,delta)) s->local.position.y-=step;
                else {
                    float down=step;
                    while(down>0) {
                        float part=fminf(down,0.025f);
                        if(!TryMove(w,e,(Vector3){0,-part,0})) break;
                        down-=part;
                    }
                }
            }
        }
        float dy=s->charVelocity*dt/steps;
        if(!TryMove(w,e,(Vector3){0,dy,0})) { if(dy<0) ground=true; s->charVelocity=0; }
    }
    s->grounded=ground && !TryMove(w,e,(Vector3){0,-0.025f,0});
    if(!s->grounded && ground) s->local.position.y+=0.025f;
}
static bool Grounded(World *w,Entity e) { Slot *s=GetSlot(w,e); return s && s->hasCharacter && s->grounded; }
const CharacterModule character={CreateCharacter,CreateCharacterAtFeet,MoveCharacter,Grounded,FeetPosition};





