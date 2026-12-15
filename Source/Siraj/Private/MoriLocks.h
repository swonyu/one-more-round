#pragma once

// Daigo Mori. Dimensions are centimetres in the neutral MetaHuman face space.
// This file is independent of Unreal so the same curves can be inspected offline.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace morilocks {

struct Vec
{
    float x, y, z;
    Vec operator+(Vec b) const {return {x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b) const {return {x-b.x,y-b.y,z-b.z};}
    Vec operator*(float k) const {return {x*k,y*k,z*k};}
};
inline float dot(Vec a,Vec b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b) {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float length(Vec a) {return std::sqrt(dot(a,a));}
inline float sq(float a) {return a*a;}
inline float mix(float a,float b,float t) {return a+(b-a)*t;}
inline float ease(float t) {return t*t*(3.f-2.f*t);}
inline float clamp(float t,float lo,float hi) {return std::max(lo,std::min(hi,t));}
constexpr float Pi=3.14159265358979323846f;
constexpr float Deg=Pi/180.f;
constexpr Vec Center{0,2.9f,170.6f};

inline Vec direction(float bearing,float elevation)
{
    float v=std::cos(elevation*Deg);
    return {std::sin(bearing*Deg)*v,std::cos(bearing*Deg)*v,std::sin(elevation*Deg)};
}

// Ray casting against the assembled mesh avoids assuming the source wardrobe's
// head shape. Cache a two-degree radial field for strand samples. At each root
// a precise hit on the source triangle keeps the binding on the skin.
class Scalp
{
    struct Triangle { Vec a,u,v,n; };
    std::vector<Triangle> triangles;
    std::vector<float> radii=std::vector<float>(180*81);
    float radius(int i,int j)
    {
        i=((i%180)+180)%180;
        float& r=radii[j*180+i];
        if(r==0.f) r=trace(direction(2.f*i,2.f*j-70.f));
        return r;
    }

public:
    void add(Vec a,Vec b,Vec c)
    {
        if(std::max({a.z,b.z,c.z})<155.f) return;
        const Vec u=b-a,v=c-a;
        triangles.push_back({a-Center,u,v,cross(u,v)});
    }

    float trace(Vec ray) const
    {
        float radiusCm=0;
        for(const Triangle& tri:triangles) {
            const float det=dot(ray,tri.n);
            if(std::abs(det)<1.e-7f) continue;
            const float t=dot(tri.a,tri.n)/det;
            if(t<=radiusCm||t>17.f) continue;
            const Vec q=cross(ray,tri.a);
            const float u=dot(tri.v,q)/det,v=-dot(tri.u,q)/det;
            if(u<=1.e-5f && v<=1.e-5f && u+v>=-1.00001f) radiusCm=t;
        }
        return radiusCm;
    }

    Vec point(float az,float el,float lift,bool root=false)
    {
        if(el>90.f){el=180.f-el;az+=180.f;}
        el=clamp(el,-69.f,89.9999f);
        const Vec d=direction(az,el);
        float r;
        if(root) r=trace(d);
        else {
            const float u=az*.5f,v=(el+70.f)*.5f;
            const int i=int(std::floor(u)),j=int(v);
            const float a=mix(radius(i,j),radius(i+1,j),u-i);
            const float b=mix(radius(i,j+1),radius(i+1,j+1),u-i);
            r=mix(a,b,v-j);
        }
        if(r<5.f) ++misses;
        return Center+d*(r+lift);
    }
    int misses=0;
};

struct Random
{
    uint32_t seed=19860927u;
    float unit()
    {
        seed=seed*1664525u+1013904223u;
        return float(seed>>8)*(1.f/16777216.f);
    }
    float noise() {return 2.f*unit()-1.f;}
};

enum Zone { Fringe, Forelock, Temple, Sideburn, Crown, Nape, Total };
struct Lock
{
    Zone zone;
    Vec a,b,c,d; // cubic handles in bearing, elevation, lift
    float spread;
    int fibers;
    float silver=0;
    bool overTop=false;
};

struct Strand
{
    static constexpr int Count=15;
    Vec xyz[Count];
    float width[Count];
    int group=0, bundle=0;
    Zone zone=Fringe;
};

inline Vec spline(const Lock& k,float t)
{
    const float u=1.f-t;
    return k.a*(u*u*u)+k.b*(3*u*u*t)+k.c*(3*t*t*u)+k.d*(t*t*t);
}

// A handful of deliberate asymmetric foreground locks break the hairline.
// The part sits to viewer right. Longer wisps bend over the left brow.
inline std::vector<Lock> comb()
{
    std::vector<Lock> locks{
        {Fringe,{  5,40,0},{-12,39,4.2f},{-30,19,2.9f},{-19, 6,1.10f},2.3f,125},
        {Fringe,{  1,35,0},{-20,37,4.2f},{-29,16,2.56f},{-22, 3, .95f},1.8f, 58},
        {Fringe,{ -8,33,0},{-18,30,4.8f},{-18,11,1.7f},{-12, 6, .71f},1.5f, 42},
        {Fringe,{ -5,40,0},{-28,42,4.6f},{-37,22,2.61f},{-28, 9, .85f},2.8f, 93},
        {Fringe,{-14,36,0},{-35,34,4.1f},{-38,14,1.8f},{-31, 7, .78f},1.6f, 47},
        {Fringe,{-11,38,0},{-20,33,4.3f},{-12,23,2.7f},{ -9,14, .46f},1.2f, 32},
        {Fringe,{ 18,36,0},{  8,33,5.0f},{ 23,17,2.0f},{ 17, 8, .61f},1.4f, 64},
        {Fringe,{ 13,35,0},{  7,31,4.1f},{ 19,25,2.4f},{ 19,14, .59f},1.1f, 40},
        {Fringe,{ 20,32,0},{ 25,29,3.6f},{ 32,16,1.5f},{ 39,19, .54f},1.7f, 42}
    };
    Random rng{534209u};
    // Overlapping brows of hair fold into the temples in two uneven banks.
    for(float sign:{-1.f,1.f}) {
        for(int i=0;i<16;++i) {
            const float f=float(i)/15.f;
            const float a=15.f+sign*(f*17.f+4.f*rng.noise());
            const float e=33.f+f*21.f+3.f*rng.noise();
            const float end=sign*(43.f+f*31.f+6.f*rng.noise());
            const float height=19.f+f*18.f+5.f*rng.noise();
            const float lift=3.2f+1.3f*rng.unit()+(sign<0.f?.38f:0.f);
            locks.push_back({Forelock,{a,e,0},{a+sign*16,e+3.f+6.f*rng.noise(),lift},
                {end-sign*10,height-7.f+5.f*rng.noise(),lift*.73f},
                {end,height,.91f+.8f*rng.unit()},3.7f,86});
        }
        // Sweep the temple back, above the pinna. Silver is sparse and local.
        for(int i=0;i<24;++i) {
            const float f=float(i)/23.f;
            const float a=sign*(45.f+29.f*rng.unit());
            const float e=23.f+26.f*f+5.f*rng.noise();
            const float end=sign*(116.f+22.f*rng.unit()+10.f*f);
            const float height=5.9f+17.f*f+3.6f*rng.noise();
            locks.push_back({Temple,{a,e,0},{a+sign*15,e-10.f,1.39f+1.12f*rng.unit()},
                {end-sign*17,height+9.f+6.5f*rng.noise(),1.39f+.63f*rng.noise()},
                {end,height,.47f+.42f*rng.unit()},3.2f,76,i<12?.046f:.009f});
        }
        for(int i=0;i<9;++i) {
            const float a=sign*(54.f+i*2.34f);
            const float e=17.f+7.f*rng.unit();
            const float end=sign*(74.5f+i*.8f+1.42f*rng.noise());
            const float low=-9.5f-9.4f*rng.unit();
            locks.push_back({Sideburn,{a,e,0},{a+sign*6,e-9.f,1.6f},
                {end-sign*3,low+8.f,1.11f},{end,low,.28f+.24f*rng.unit()},2.13f,51,.064f});
        }
        // A changing direction through the crown softens the stock high fade.
        for(int i=0;i<28;++i) {
            const float f=float(i)/27.f;
            const float a=sign*(41.f+f*95.f+7.f*rng.noise());
            const float e=54.f+22.f*rng.unit();
            const float end=sign*(110.f+f*76.f+11.f*rng.noise());
            const float h=18.f+25.f*rng.unit();
            locks.push_back({Crown,{a,e,0},{a+sign*21,e+4.f,3.f+rng.unit()},
                {end-sign*22,h-4.f+15.f*rng.unit(),3.5f+1.f*rng.noise()},
                {end,h,1.3f+.9f*rng.unit()},4.f,76});
        }
    }
    // Polar coordinates collapse at the pole. Lay the crown out on a tangent
    // plane so the strands can cross the top of the skull at different points.
    for(int i=0;i<35;++i) {
        const float x=-36.f+i*2.14f;
        const float y=28.f+16.f*rng.unit();
        const float bend=8.2f*rng.noise();
        const float height=1.49f+1.22f*rng.unit();
        locks.push_back({Crown,{x,y,0},
            {x-9.f+bend,y-24.f,height+.54f},{x+8.f+bend,-14.f,height+.40f*rng.noise()},
            {x+7.f,-42.f+10.f*rng.noise(),.92f+rng.unit()},3.2f,61,0,true});
    }
    // Vary direction and density from the crown to the tapered ends. Three
    // rows of overlapping locks avoid an exposed band over the occipital bone.
    for(int row=0;row<3;++row) {
        const int count=row==2?42:36;
        for(int i=0;i<count;++i) {
            const float f=float(i)/(count-1);
            const float a=122.f+116.f*f+2.1f*rng.noise();
            const float side=(f-.5f)*2.f;
            const float turn=std::sin(float(i)*.64f+row)*7.4f;
            const float e=49.f-23.f*row+7.5f*rng.noise();
            const float end=clamp(a+turn+11.f*rng.noise()-side*5.f,118.f,242.f);
            const float low=1.f-24.f*row+11.f*sq(side)+5.4f*rng.noise();
            const float bend=turn+6.f*rng.noise();
            const float lift=1.3f+.86f*rng.unit();
            locks.push_back({Nape,{a,e,0},{a-bend,e-17.f,lift+.78f},
                {clamp(end+bend,117.f,243.f),low+13.f,lift*1.22f},
                {end,low,(row==2?.48f:.97f)+.87f*rng.unit()},3.84f,row==2?103:85});
        }
    }
    // The upper rear has a clockwise whorl seen with the camera behind him.
    for(int i=0;i<18;++i) {
        const float a=153.f+i*3.1f;
        const float e=72.f+8.f*rng.noise();
        const float turn=7.f*rng.noise();
        locks.push_back({Crown,{a,e,0},{a+19.f,e-17.f,3.5f+.8f*rng.noise()},
            {a+4.f+turn,32.f,2.85f+.59f*rng.noise()},
            {a-4.f+turn,13.f+7.f*rng.noise(),.98f+rng.unit()},3.9f,73});
    }
    for(float sign:{-1.f,1.f}) {
        // Feather the front bank into the swept hair over the ear.
        for(int i=0;i<11;++i) {
            const float f=i*.1f;
            const float a=sign*(26.f+13.f*f+3.1f*rng.noise());
            const float e=30.f+19.f*f+3.5f*rng.noise();
            const float end=sign*(97.f+24.f*rng.unit());
            const float h=13.f+9.f*f+2.2f*rng.noise();
            locks.push_back({Temple,{a,e,0},{a+sign*27,e-17.f,2.6f+.77f*rng.noise()},
                {end-sign*23,h+7.f*rng.noise(),2.42f+.6f*rng.noise()},
                {end,h,.8f+.45f*rng.unit()},3.3f,62,.02f});
        }
    }
    return locks;
}

template<class Emit>
inline void style(Scalp& scalp,Emit emit)
{
    Random rng;
    int bundle=0;
    for(const auto& k:comb()) {
        ++bundle;
        for(int f=0;f<k.fibers;++f) {
            Strand hair;
            hair.group=rng.unit()<k.silver?1:0;
            hair.bundle=bundle;
            hair.zone=k.zone;
            const bool loose=rng.unit()<.058f;
            const float rootA=k.spread*rng.noise(),rootE=k.spread*rng.noise();
            const float amplitude=loose?.67f:.23f;
            const float scatter=loose?3.8f:1.35f;
            const float tipA=rng.noise()*scatter,tipE=rng.noise()*scatter;
            const float wave=2.f*Pi*rng.unit(),twist=2.f*Pi*rng.unit();
            const float width=(loose?.0072f:.0103f)*(.86f+.25f*rng.unit());
            const float reach=.865f+.16f*rng.unit();
            for(int i=0;i<Strand::Count;++i) {
                const float t=float(i)/(Strand::Count-1);
                const float fade=ease(t);
                const float arch=std::sin(t*Pi);
                const Vec p=spline(k,t*reach);
                const float x=p.x+mix(rootA,tipA,fade)+arch*(.74f*std::sin(8.f*t+wave));
                const float y=p.y+mix(rootE,tipE,fade)+arch*(.52f*std::sin(10.f*t+twist));
                const float az=k.overTop?std::atan2(x,y)/Deg:x;
                float el=k.overTop?90.f-std::sqrt(x*x+y*y):y;
                if(k.zone==Temple) {
                    // Comb over the helix and let ends fall behind the ear.
                    const float arc=clamp(1.f-sq((std::abs(az)-99.f)/25.f),0.f,1.f);
                    el+=std::max(0.f,11.5f-el)*ease(arc)*.83f;
                }
                const float lift=p.z+amplitude*(.58f*std::sin(t*8.f+wave)+.64f*(loose?1.f:0.f))*(1.f-sq(1.f-t));
                hair.xyz[i]=scalp.point(az,el,lift,i==0);
                if(k.zone==Temple && i>0) {
                    // Stroke the highest tips in towards the ear, avoiding a
                    // sudden flare where the underlying surface widens.
                    float& side=hair.xyz[i].x;
                    const float excess=std::abs(side)-9.04f;
                    if(excess>0.f) side=std::copysign(9.04f+.95f*excess/(.95f+excess),side);
                }
                hair.width[i]=width*(1.f-.92f*sq(t)*t);
            }
            emit(hair);
        }
    }
}
}
