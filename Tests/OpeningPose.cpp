// Sample the call used by the game, including camera timing, foot placement,
// arm chains and head attachment. No editor or third party assets required.
#include "RoundGame.h"
#include "Captured.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
using namespace siraj;
namespace {
void require(bool ok,const char* what){
    if(!ok){std::fprintf(stderr,"opening pose failure: %s\n",what);std::exit(1);}
}
void opening(bool native,bool large){
    Game g{};
    g.page=Page::Opening;g.story=0;g.worldLive=true;g.prefs.hud=large;
    const float duration=g.shotDuration();
    require(duration>1.f,"duration");
    constexpr int steps=40;
    V first[2]{},previous[2]{};
    float minHip=1,maxHip=-1,maxSlope=-1,minSlope=1,minDown=90,maxDown=-90;
    float farthest=0,bend=0,scale=0;
    for(int k=0;k<=steps;++k){
        float previousAge=g.age;
        g.age=duration*float(k)/steps;g.sceneTime=g.age+1.f/60.f;
        Pose lead,other;g.positionCast(lead,other);
        require(lead.move==Move::Intro&&!lead.fighting&&!lead.captured,"shot or pose");
        HeadFrame head;lead.headFrame=&head;
        lead.hideHead=lead.nativeArms=native;
        Skeleton s{};Mesh model;drawActor(model,lead,&s);
        require(!model.v.empty()&&!model.idx.empty(),"missing costume");
        require(head.scale>.85f&&head.scale<1.2f&&len(head.origin-s.eyes)<1.e-5f,"face attachment");
        require(dot(head.y,unit(s.gaze-s.eyes))>.9999f,"skull direction");
        scale=head.scale;
        // Reserve a spherical allowance around the skull and both ends
        // of the receiving hand. Test the same vertical lens as the game.
        const View lens=g.shot();
        const V front=unit(lens.target-lens.eye),vertical=cross(unit(cross(front,up)),front);
        auto edge=[&](V pos,float radius){
            const float x=dot(pos-lens.eye,front),y=dot(pos-lens.eye,vertical);
            const float tangent=std::atan2(y,x)+std::asin(radius*scale/std::sqrt(x*x+y*y));
            return 540.f*(1-std::tan(tangent)/std::tan(lens.fov*pi/360.f));
        };
        const V hair=head.origin+(-.082f*head.y+.022f*head.z)*scale;
        require(edge(hair,.126f)>92.f,"head under title bar");
        const float captions=large?781.f:824.f;
        const V thumb=mix(s.wrists[0],s.knuckles[0],.71f);
        require(std::max(edge(s.wrists[0],-.051f),edge(thumb,-.049f))<captions-15.f,"wrist in subtitle");
        auto toActor=[&](V q){return local(q-lead.pos,-lead.angle)/scale;};
        V pelvis=toActor(s.pelvis);
        float shoulderSlope=(s.shoulders[1].z-s.shoulders[0].z)/scale;
        float down=std::asin(clamp(-head.y.z,-1,1))*180/pi;
        require(std::isfinite(down)&&std::isfinite(shoulderSlope)&&std::isfinite(pelvis.x),"nonfinite motion");
        minDown=std::min(minDown,down);maxDown=std::max(maxDown,down);
        minHip=std::min(minHip,pelvis.x);maxHip=std::max(maxHip,pelvis.x);
        minSlope=std::min(minSlope,shoulderSlope);maxSlope=std::max(maxSlope,shoulderSlope);
        for(int i=0;i<2;++i){
            if(!k)first[i]=s.ankles[i];
            require(len(first[i]-s.ankles[i])<.00001f,"shoe slide");
            V fore=s.wrists[i]-s.elbows[i],hand=s.knuckles[i]-s.wrists[i];
            require(std::abs(len(s.elbows[i]-s.shoulders[i])/scale-.307f)<.0001f&&
                    std::abs(len(fore)/scale-.274f)<.0001f,"arm stretch");
            require(len(s.eyes-s.knuckles[i])>.185f*scale,"hand against face");
            if(k)farthest=std::max(farthest,len(s.wrists[i]-previous[i])/(g.age-previousAge)/scale);
            previous[i]=s.wrists[i];
            float angle=std::acos(clamp(dot(unit(fore),unit(hand)),-1,1))*180/pi;
            require(std::isfinite(angle),"wrist axis");
            bend=std::max(bend,angle);
        }
    }
    std::printf("opening %s %s hip %.1f mm shoulder %.1f mm down %.1f to %.1f wrist %.2f m/s bend %.1f deg\n",
        native?"native":"fallback",large?"large":"normal",1000*(maxHip-minHip),1000*(maxSlope-minSlope),minDown,maxDown,farthest,bend);
    require(minHip<-.02f&&maxHip>.012f&&maxHip-minHip<.13f,"support transfer");
    require(minSlope<-.01f&&maxSlope>.03f&&maxSlope-minSlope<.13f,"shoulder follow through");
    require(minDown<13.f&&maxDown>25.f&&maxDown<38.f,"follow tape and release");
    require(farthest<.36f,"wrist jump");
    if(native)require(bend<27,"wrist bend");
}
}
int main(){
    for(bool large:{false,true})for(bool native:{true,false})opening(native,large);
    return 0;
}
