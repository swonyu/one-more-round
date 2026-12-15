#pragma once

#include "Captured.h"

// This file is shared by the animation node and the standalone motion tests.
// Every vector below is in Unreal component axes, distances in centimetres.
namespace ringarm {
using siraj::V;
using siraj::clamp;
using siraj::mix;
using siraj::unit;
using siraj::dot;
using siraj::cross;
using siraj::len;
using siraj::len2;
using siraj::smooth;
constexpr float rad=siraj::pi/180.f;
constexpr V center{0,0,147};
constexpr int digits=5, joints=3;
enum Finger {Index,Middle,Ring,Little,Thumb};

inline bool finite(V p) {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
}
inline V reject(V a,V axis) {
    return a-axis*dot(a,axis);
}
inline V normalTo(V axis) {
    return unit(cross(axis,std::abs(axis.z)<.9f?siraj::up:V{0,1,0}),{1,0,0});
}
inline V ue(V v) {return {v.y,v.x,v.z};}

struct Basis {
    V x{1,0,0},y{0,1,0},z{0,0,1};
    V apply(V p) const {return x*p.x+y*p.y+z*p.z;}
    V unrotate(V p) const {return {dot(x,p),dot(y,p),dot(z,p)};}
};

inline Basis axes(V forward,V across) {
    V x=unit(forward,{1,0,0});
    V z=unit(cross(x,across),normalTo(x));
    return {x,cross(z,x),z};
}
inline Basis map(Basis a,Basis b) {
    return {b.apply(a.unrotate({1,0,0})),b.apply(a.unrotate({0,1,0})),b.apply(a.unrotate({0,0,1}))};
}
inline Basis turnAbout(Basis b,V axis,float radians) {
    const float c=std::cos(radians),s=std::sin(radians);
    auto spin=[&](V v){return v*c+cross(axis,v)*s+axis*(dot(axis,v)*(1-c));};
    return {spin(b.x),spin(b.y),spin(b.z)};
}
inline float angleAround(V axis,V from,V to) {
    V a=reject(from,axis),b=reject(to,axis);
    if(len2(a)<1.e-7f||len2(b)<1.e-7f) return 0;
    return std::atan2(dot(axis,cross(a,b)),dot(a,b));
}

// Shortest swing between two directions, preserving the preceding roll.
inline Basis aim(Basis prior,V bind,V target) {
    V from=unit(prior.apply(bind)),to=unit(target,from);
    float c=clamp(dot(from,to),-1.f,1.f);
    if(c<-.9999f) {
        V axis=unit(cross(from,to),normalTo(from));
        return turnAbout(prior,axis,std::acos(c));
    }
    V v=cross(from,to);
    auto swing=[&](V a) {V b=cross(v,a);return a+b+cross(v,b)/(1+c);};
    return axes(swing(prior.x),swing(prior.y));
}

struct Warp {
    Basis orientation;
    V offset;
    float size=1;
    V point(V p) const {return offset+orientation.apply(p)*size;}
};
inline Warp about(Basis rotation,V source,V target,float scale=1) {
    return {rotation,target-rotation.apply(source)*scale,scale};
}

struct Limb {
    V shoulder,elbow,wrist;
};
struct Target : Limb {
    V knuckles,palm;
    float closure=0;
};
struct Input {
    Target arm[2];
    V up;
    bool active=false,fitElbows=false;
};

// Keep actor translation separate. Solving in a small component frame
// avoids any precision loss from adding world distance to finger joints.
inline Input snapshot(const siraj::Skeleton& s,float size,int performer=-1) {
    Input out{};
    if(!(size>.1f && size<10.f)) return out;
    V base=(s.shoulders[0]+s.shoulders[1])*.5f;
    auto local=[&](V p) {return center+ue(p-base)*(100.f/size);};
    V spine=ue(s.neck-s.pelvis);
    V left=ue(s.shoulders[0]-s.shoulders[1]);
    if(!finite(spine)||!finite(left)||len2(cross(spine,left))<1.e-6f) return out;
    out.up=unit(spine,siraj::up);
    for(int i=0;i<2;++i) {
        auto& a=out.arm[i];
        a.shoulder=local(s.shoulders[i]);
        a.elbow=local(s.elbows[i]);
        a.wrist=local(s.wrists[i]);
        a.knuckles=local(s.knuckles[i]);
        a.palm=ue(s.palm[i]);
        if(!finite(a.shoulder)||!finite(a.elbow)||!finite(a.wrist)||!finite(a.knuckles)||
           !finite(a.palm)||!std::isfinite(s.closure[i])) return {};
        const float upper=len(a.elbow-a.shoulder),lower=len(a.wrist-a.elbow);
        if(upper<8||upper>68||lower<7||lower>65||len2(a.palm)<.15f||
           len2(cross(a.knuckles-a.wrist,a.palm))<1.f) return {};
        a.closure=clamp(s.closure[i]);
    }
    // Calibration covers the Daigo and Ren meshes.
    out.fitElbows=performer==0||performer==1;
    out.active=true;
    return out;
}

struct Bind : Limb {
    V finger[digits][joints]{};
    V distal[digits]{}; // Direction of each terminal phalanx in bind pose.
    V knuckles() const {
        return (finger[Index][0]+finger[Middle][0]+finger[Ring][0]+finger[Little][0])*.25f;
    }
    V radial() const {return finger[Index][0]-finger[Little][0];}
    bool valid() const {
        if(!(len(elbow-shoulder)>12&&len(wrist-elbow)>10&&len(knuckles()-wrist)>4&&len(radial())>2))
            return false;
        for(int i=0;i<digits;++i)
            if(!finite(finger[i][2])||len2(finger[i][1]-finger[i][0])<.1f||
               len2(finger[i][2]-finger[i][1])<.1f||len2(distal[i])<.1f) return false;
        return true;
    }
};

struct Solution {
    Warp shoulder,upper,fore,hand;
    Warp finger[digits][joints];
    Basis upperSwing,foreSwing;
    float roll=0,pronation=0;
    // Ease the sharp back and side ridges as the arm straightens.
    // Only these three local correctives move. Leave the wrist twist and
    // front control alone and return to the existing pose in flexion.
    Warp elbowSkin(bool tip,V point,const Bind& b,const Target& t) const {
        const float bend=dot(unit(t.elbow-t.shoulder),unit(t.wrist-t.elbow));
        const float weight=smooth((bend-.34f)/.49f);
        if(weight<=0) return fore;
        const V a=unit(b.elbow-b.shoulder),d=unit(b.wrist-b.elbow);
        const V mid=unit(a+d),front=unit(d-a,normalTo(mid));
        const V width=cross(front,mid),offset=point-b.elbow;
        const V inward=unit(-reject(offset,mid),front);
        const V normal=tip?front:unit(mix(front,inward,.6f),front);
        const V axis=fore.orientation.apply(cross(mid,normal));
        const float restBend=std::acos(clamp(dot(a,d),-1.f,1.f));
        const Basis q=turnAbout(fore.orientation,axis,-restBend*weight);
        const V pivot=b.elbow+mid*.6f-front*(tip?4.4f:2.3f)+width*dot(offset,width);
        return about(q,pivot,fore.point(pivot)-fore.orientation.apply(front)*(.3f*weight),fore.size);
    }
    // Twist helpers lie at different stations on different bodies. Their
    // rest offsets are preserved around the axis of the posed segment.
    Warp twist(bool below,V pivot,const Bind& b,const Target& t) const {
        V a=below?b.elbow:b.shoulder,d=(below?b.wrist:b.elbow)-a;
        V u=below?t.elbow:t.shoulder,v=below?t.wrist:t.elbow;
        float station=clamp(dot(pivot-a,d)/std::max(1.f,len2(d)));
        float spin=below ? pronation*(.08f+.92f*smooth(station)) : roll*(.22f+.78f*station);
        auto q=turnAbout(below?foreSwing:upperSwing,unit(v-u),spin);
        return about(q,a+d*station,mix(u,v,station),below?fore.size:upper.size);
    }
};

inline void poseDigits(Solution& result,const Bind& b,const Target& t,Basis grip,float side) {
    const V forward=grip.x,radial=grip.y,palm=grip.z*side;
    const float curl=t.closure;
    const float width=len(b.radial())*result.hand.size;
    const float reach=len(b.knuckles()-b.wrist)*result.hand.size;
    const float force=smooth(curl);
    for(int i=0;i<digits;++i) {
        const auto& jointsIn=b.finger[i];
        Warp preceding=result.hand;
        float angle=0;
        for(int j=0;j<joints;++j) {
            V start=preceding.point(jointsIn[j]);
            V original=j<2?jointsIn[j+1]-jointsIn[j]:b.distal[i];
            V target;
            if(i!=Thumb) {
                // Flexion at the MCP, PIP and DIP joints, respectively.
                // The little finger closes a little sooner than the index.
                float amount=clamp(curl+.04f*(i-1)*curl*(1-curl));
                float degrees=j==0?mix(5.f+1.5f*i,77.f+1.1f*i,amount):
                              j==1?mix(9.f,97.f,amount):mix(6.f,58.f,amount);
                angle+=degrees*rad;
                float spread=(1.35f-float(i))*(.072f-.062f*force);
                target=forward*std::cos(angle)+palm*std::sin(angle)+radial*spread;
            } else {
                // Oppose the thumb across the proximal finger pads, outside
                // the closed fist. Preserve the original open-hand splay.
                constexpr float offsets[joints][3]={{.49f,.68f,.36f},{.82f,.51f,.79f},{.76f,-.04f,.91f}};
                const auto& d=offsets[j];
                V mark=t.wrist+forward*(d[0]*reach)+radial*(d[1]*width)+palm*(d[2]*width);
                target=unit(mix(unit(preceding.orientation.apply(original)),unit(mark-start),force));
            }
            auto q=aim(preceding.orientation,original,target);
            result.finger[i][j]=about(q,jointsIn[j],start,result.hand.size);
            preceding=result.finger[i][j];
        }
    }
}

inline Solution solve(const Bind& b,const Target& t,Basis torso,int i,float mass) {
    Solution out{};
    float side=i==0?-1.f:1.f;
    V arm=unit(b.elbow-b.shoulder),fore=unit(b.wrist-b.elbow);
    V armNow=unit(t.elbow-t.shoulder),foreNow=unit(t.wrist-t.elbow);
    // Horizontal UE and game axes are interchanged. The radial side of the
    // hand is identified by the index and little MCPs, independent of mesh
    // handedness, bone axis conventions and the artist's initial A-pose.
    Basis palmBind=axes(b.knuckles()-b.wrist,b.radial());
    V through=unit(t.knuckles-t.wrist,foreNow);
    Basis grip=axes(through,cross(t.palm,through)*side);
    const Basis hand=map(palmBind,grip);
    const float handSize=clamp(len(t.knuckles-t.wrist)/len(b.knuckles()-b.wrist),.90f,1.095f);
    out.hand=about(hand,b.wrist,t.wrist,handSize);
    out.shoulder=about(torso,b.shoulder,t.shoulder,mass);

    out.upperSwing=aim(torso,arm,armNow);
    V restBend=reject(fore,arm);
    if(len2(restBend)<.003f) restBend=reject({0,1,0},arm);
    V bend=reject(foreNow,armNow);
    // When a punch straightens, reduce the elbow plane's leverage before
    // its cross product can change sign. The shoulder sets the neutral roll.
    float bendWeight=smooth((len(bend)-.035f)/.31f);
    out.roll=angleAround(armNow,out.upperSwing.apply(restBend),bend)*bendWeight;
    Basis upper=turnAbout(out.upperSwing,armNow,out.roll);
    out.upper=about(upper,b.shoulder,t.shoulder,mass);
    out.foreSwing=aim(upper,fore,foreNow);
    Basis aligned=aim(hand,palmBind.x,foreNow);
    out.pronation=angleAround(foreNow,out.foreSwing.apply(palmBind.y),aligned.apply(palmBind.y));
    Basis forearm=turnAbout(out.foreSwing,foreNow,.08f*out.pronation);
    out.fore=about(forearm,b.elbow,t.elbow,mix(1.f,mass,.48f));
    poseDigits(out,b,t,grip,side);
    return out;
}

inline Basis chest(V left,V up) {return axes(left,cross(up,left));}
inline Basis torsoRotation(const Bind (&bind)[2],const Input& input) {
    return map(chest(bind[0].shoulder-bind[1].shoulder,siraj::up),
               chest(input.arm[0].shoulder-input.arm[1].shoulder,input.up));
}
}
