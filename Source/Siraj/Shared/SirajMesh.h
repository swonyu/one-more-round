#pragma once
#include "SirajMath.h"
namespace siraj {
enum class Surface : uint8_t {
    Default, Stone, Asphalt, Tile, Sand, Concrete, Metal, Brass, Glass, Fabric,
    Leather, Armor, Wood, Leaf, Skin, Rubber, Water, Light, Brick, Canvas, Face, Hair, Eye
};
struct Paint {
    Color color; float glow=0, gloss=0.12f; Surface surface=Surface::Default;
    constexpr Paint()=default;
    constexpr Paint(Color c,float g=0,float m=0.12f,Surface s=Surface::Default):color(c),glow(g),gloss(m),surface(s){}
    constexpr Paint(uint32_t hex,float g=0,float m=0.12f,Surface s=Surface::Default):color(rgb(hex)),glow(g),gloss(m),surface(s){}
    constexpr Paint as(Surface s)const{return Paint(color,glow,gloss,s);}
};
struct Vertex {
    V p,n; Paint ink;
    // Optional object-space texture anchor. Static geometry uses its world position.
    V uvw{};
    bool mapped=false;
    bool explicitUV=false;
};
struct Mesh {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    void clear(){v.clear();idx.clear();}
    void reserve(std::size_t tris){v.reserve(tris*2);idx.reserve(tris*3);}
    void tri(V a,V b,V c,Paint p);
    void quad(V a,V b,V c,V d,Paint p);
    void box(V center,V fullSize,Paint p,float heading=0);
    void obox(V center,V halfRight,V halfForward,V halfUp,Paint p);
    void tube(V a,V b,float ra,float rb,Paint p,int sides=8,bool caps=true);
    void ball(V center,V radii,Paint p,int sides=8,int rings=5,float heading=0);
    void ring(V center,float radius,float width,Paint p,int sides=32,V normal=up);
    void line(V a,V b,float radius,Paint p,int sides=4){tube(a,b,radius,radius,p,sides,false);}
    void append(const Mesh& m,V at={},float heading=0,float scale=1);
};
struct Light {V p; Color color; float radius=6,power=1;};
struct View {V eye,target; float fov=58;}; // Vertical degrees.
}
