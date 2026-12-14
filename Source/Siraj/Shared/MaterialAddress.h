#pragma once
#include "SirajMesh.h"
namespace siraj {
// UV0 samples the local surface or neutral face. UV1 identifies the texture
// and reflectance. UV2 carries light and a coarse material classification.
struct Address {
    float u,v,layer,gloss,emission,kind;
    bool skin()const{return kind==14||kind==20;}
};
inline Address address(const Vertex& point,V dominant) {
    using S=Surface;
    S m=point.ink.surface;
    auto a=point.mapped?point.uvw:point.p;
    if(m==S::Face||m==S::Eye||m==S::Hair)
        return {a.x,a.y,clamp(std::round(a.z),0,8),point.ink.gloss,point.ink.glow,float(m)};
    int tile=15;float s=1;
    switch(m) {
    case S::Stone:case S::Tile:case S::Sand:case S::Concrete:tile=0;s=.42f;break;
    case S::Asphalt:tile=1;s=.42f;break;
    case S::Brick:tile=2;s=.32f;break;
    case S::Metal:tile=3;s=.79f;break;
    case S::Brass:case S::Armor:tile=4;s=1.25f;break;
    case S::Fabric:tile=5;s=2.8f;break;
    case S::Leather:tile=6;s=2.35f;break;
    case S::Wood:tile=7;s=.50f;break;
    case S::Rubber:tile=8;s=1.36f;break;
    case S::Canvas:tile=9;s=1.34f;break;
    case S::Skin:tile=10;s=3.1f;break;
    case S::Leaf:tile=11;s=1.2f;break;
    case S::Glass:case S::Water:tile=3;s=.143f;break;
    default:break;
    }
    float x=std::abs(dominant.x),y=std::abs(dominant.y),z=std::abs(dominant.z);
    float u=x>y&&x>z?a.y:a.x;
    float v=z>std::max(x,y)?a.y:a.z;
    if(point.explicitUV){u=a.x;v=a.y;}
    return {u*s,-v*s,float(tile),point.ink.gloss,point.ink.glow,float(m)};
}
inline V uvTangent(V n) {
    V axis=std::abs(n.x)>std::max(std::abs(n.y),std::abs(n.z))?V{0,1,0}:V{1,0,0};
    return unit(axis-n*dot(n,axis),{0,1,0});
}
}
