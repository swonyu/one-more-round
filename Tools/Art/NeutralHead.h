#pragma once
// Rest-pose coordinates for the One More Round head texture bake.
// x,y,z and frontX,sideX use metres. 0,0,0 is at eye level inside the skull.
// frontX = -x when facing the subject, sideX = +y from their right side.
// frontU,sideU,frontV,sideV project to a 271 mm square crop (unmirrored).
// sample() takes the same [0,1] cylindrical UVs used by the actor mesh.
// u=.50 at the bridge of the nose, .75 at the subject's right ear.
// v=0 is .145 m above the eyes; v=1 is .126 m below the eyes.
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace cast_map {
constexpr float tau=6.283185307179586f;
struct V {float x,y,z;};
inline float sq(float x){return x*x;}
inline float clamp(float x,float lo=0,float hi=1){return std::max(lo,std::min(x,hi));}
inline float mix(float a,float b,float t){return a+(b-a)*t;}
inline float smooth(float x){x=clamp(x);return x*x*(3-2*x);}
inline float ramp(float x,float a,float b){return smooth((x-a)/(b-a));}
inline float bump(float a,float radius) {
    float q=a/radius;
    return std::exp(-q*q);
}

inline float bump2(float x,float z,float w,float h) {
    return std::exp(-sq(x/w)-sq(z/h));
}

enum class Cut { Crop, Quiff, Bun, Tousled, Shaved, Part, Crew, Curls, Sweep };
struct Look {
    uint32_t complexion, hair, shirt, pants, sash, binding;
    Cut cut;
    float height,bulk,shoulder,jaw,cheek,nose,stubble;
    int trim;
};

// Anatomical variation is independent of kit. Height is relative to a 1.81 m
// reference skeleton. Face widths and taper stay independent of body mass.
constexpr Look roster[]={
    // Daigo, Ren, Aya, Sota
    {0xc68e69,0x161518,0x242529,0x1b1e23,0xef681c,0xe95c19,Cut::Crop,1.f,1.07f,1.03f,1.026f,1.019f,1.095f,.681f,0},
    {0xdca27a,0x131720,0x087d77,0xe3d8bf,0x194143,0xf3eacf,Cut::Quiff,1.021f,.939f,1.01f,.936f,.989f,.884f,.035f,1},
    {0xd49872,0x281b1c,0x7f2a39,0x302932,0xd7ae67,0xc25649,Cut::Bun,.926f,.813f,.861f,.838f,.935f,.81f,0,2},
    {0xd5a07c,0x3f2921,0xcdd2cc,0x27446a,0x365985,0xf3f0dc,Cut::Tousled,.98f,.89f,.949f,.875f,.953f,.928f,.02f,1},
    // Imai, Shun, Okabe, Luis, Kuroda
    {0xad7357,0x27201f,0x672527,0x392328,0xe4aa50,0x2c2423,Cut::Shaved,.976f,1.27f,1.132f,1.15f,1.128f,1.17f,.54f,3},
    {0xe3ad87,0x573625,0x213850,0x182438,0xd7e1e3,0x4b98c9,Cut::Part,1.047f,.894f,1.049f,.894f,.94f,.996f,.06f,4},
    {0xbd8062,0x211d20,0xe0ddd1,0x29352e,0x667e55,0x282b2b,Cut::Crew,1.061f,1.162f,1.118f,1.08f,1.103f,1.074f,.207f,3},
    {0x955536,0x221910,0x235346,0x2c211d,0xdaa344,0xede1bb,Cut::Curls,1.009f,1.05f,1.015f,1.071f,1.102f,1.113f,.76f,4},
    {0xb47a58,0x383137,0x202022,0x692335,0xe0b874,0x9b3341,Cut::Sweep,1.084f,1.187f,1.11f,1.067f,1.07f,1.131f,.677f,2}
};
constexpr int castCount=int(sizeof(roster)/sizeof(*roster));

struct SkullSlice { float z,radius,front,back; };
constexpr SkullSlice skullRings[]={
    {-.117f,.009f,.074f,.056f},{-.113f,.028f,.087f,.028f},
    {-.104f,.046f,.091f,-.008f},{-.088f,.061f,.0875f,-.046f},
    {-.067f,.069f,.091f,-.073f},{-.044f,.073f,.093f,-.089f},
    {-.025f,.077f,.092f,-.098f},{-.007f,.076f,.091f,-.102f},
    {.012f,.075f,.093f,-.104f},{.04f,.076f,.091f,-.104f},
    {.064f,.073f,.084f,-.098f},{.084f,.064f,.07f,-.085f},
    {.101f,.048f,.049f,-.066f},{.113f,.029f,.024f,-.04f},
    {.118f,.013f,.007f,-.022f},{.1195f,.002f,-.006f,-.01f}
};

// Daigo's narrower jaw, deeper chin and broad brow break the generic
// proportions in the lower half of the head. The reference angles share the
// same eye-level height even when the profile is seen at a lower pitch.
constexpr SkullSlice daigoRings[]={
    {-.117f,.008f,.093f,.076f},{-.113f,.021f,.098f,.059f},
    {-.104f,.034f,.099f,.034f},{-.088f,.051f,.094f,-.003f},
    {-.067f,.061f,.0985f,-.047f},{-.044f,.068f,.096f,-.078f},
    {-.025f,.073f,.092f,-.095f},{-.007f,.075f,.0935f,-.102f},
    {.012f,.075f,.095f,-.103f},{.04f,.076f,.094f,-.104f},
    {.064f,.074f,.087f,-.099f},{.084f,.065f,.073f,-.085f},
    {.101f,.048f,.049f,-.065f},{.113f,.03f,.024f,-.042f},
    {.118f,.013f,.007f,-.022f},{.1195f,.002f,-.006f,-.01f}
};
static_assert(sizeof(daigoRings)==sizeof(skullRings),"matching facial topology");


struct Source {
    const Look& shape;
    int id;
};
struct Head {
    Source person;
    float eyeGap,age;
    explicit Head(int id):person{roster[unsigned(id)%9],id},eyeGap(id==0 ? .03054f : .031f*person.shape.cheek),
        age(id==0 ? .86f : id==8 ? .91f : id==4 ? .45f : .09f) {}
    SkullSlice profile(float z) const {
        constexpr int last=int(sizeof(skullRings)/sizeof(*skullRings))-1;
        const auto* rings=person.id==0 ? daigoRings : skullRings;
        int j=0;
        while (j<last-1 && rings[j+1].z<z) ++j;
        const auto &a=rings[j],&b=rings[j+1];
        const auto &prev=rings[std::max(j-1,0)],&next=rings[std::min(j+2,last)];
        float span=b.z-a.z,t=clamp((z-a.z)/span);
        auto hermite=[&](float SkullSlice::*member) {
            float s0=(b.*member-prev.*member)*span/(b.z-prev.z);
            float s1=(next.*member-a.*member)*span/(next.z-a.z);
            return mix(a.*member,b.*member,smooth(t))+t*(1-t)*(s0*(1-t)-s1*t);
        };
        float broad=mix(person.shape.jaw,person.shape.cheek,ramp(z,-.091f,-.035f));
        broad=person.id==0 ? 1 : mix(broad,1,ramp(z,.026f,.096f));
        return {z,hermite(&SkullSlice::radius)*broad,hermite(&SkullSlice::front),
                hermite(&SkullSlice::back)};
    }

    float relief(float x,float z) const {
        const float u=std::abs(x),eye=u-eyeGap,nose=person.shape.nose;
        bool hero=person.id==0;
        float upper=(hero ? .0087f : .0061f)*bump2(eye,z-.0118f,.025f,.009f);
        upper-=(hero ? .0051f : .0065f)*bump2(eye,z,.019f,.012f);
        upper+=.0069f*bump2(u-.047f,z+.023f,.023f,.017f);
        upper-=.0039f*bump2(u-.048f,z+.053f,.017f,.019f);
        float noseZ=hero ? z+.0042f : z;
        float bridge=.0136f*bump2(x,noseZ+.008f,.0096f*nose,.031f);
        bridge+=.0172f*bump2(x,noseZ+.0302f,.0105f*nose,.0109f);
        bridge+=.0083f*bump2(u-.0119f*nose,noseZ+.037f,.0059f,.0067f);
        bridge-=.0032f*bump2(x,noseZ+.045f,.018f,.0056f);
        if(hero) bridge+=.0024f*bump2(u-.011f,z-.017f,.004f,.012f);
        float lipZ=hero ? z+.0065f : z;
        float lower=.0049f*bump2(x,lipZ+.062f,.025f,.014f);
        lower+=.0041f*bump2(x,z+.098f,.027f,.013f);
        lower-=.0027f*bump2(x,lipZ+.081f,.02f,.0057f);
        lower-=.0017f*bump2(x,z+.051f,.0047f,.0074f);
        lower-=.0018f*age*bump2(u-(.017f-.39f*(z+.037f)),z+.054f,.003f,.019f);
        return upper+bridge*nose+lower;
    }

    V onRing(const SkullSlice& q,float s,float c) const {
        float x=q.radius*s;
        float y=mix(q.back,q.front,.5f+.5f*c);
        if(c>0) {
            float flat=ramp(q.z,-.112f,-.069f)*ramp(q.z,.096f,.05f);
            y+=(person.id==0 ? .035f : .026f)*sq(s)*c*flat;
            y+=ramp(c,0,.47f)*relief(x,q.z);
        }
        return {x,y,q.z};
    }

    V at(float x,float z,float offset=0) const {
        auto q=profile(z);
        float s=clamp(x/q.radius,-.999f,.999f);
        V v=onRing(q,s,std::sqrt(1-s*s));
        v.y+=offset;
        return v;
    }


};
struct Sample {
   float x,y,z,frontX,sideX,frontU,sideU,frontV,sideV;
   float facing; // +1 nose, 0 ear, -1 back of head
};
inline Sample sample(int id,float u,float v) {
   const Head h(id);
   float z=.145f-v*.271f;
   float a=tau*(u-.5f),c=std::cos(a),s=std::sin(a);
   auto q=h.profile(z);
   auto p=h.onRing(q,s,c);
   return {p.x,p.y,z,-p.x,p.y,.5f-p.x/.271f,.5f+p.y/.271f,v,v,c};
}
struct UV {float u,v;};
inline UV project(int id,float x,float y,float z) {
   const auto q=Head(id).profile(z);
   float a=std::asin(clamp(x/q.radius,-1.f,1.f));
   if(y<(q.front+q.back)*.5f) a=(x<0?-tau*.5f:tau*.5f)-a;
   return {.5f+a/tau,(.145f-z)/.271f};
}
}
