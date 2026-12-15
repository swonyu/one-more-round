#pragma once
#include "SirajMesh.h"
namespace siraj {
enum class Venue : uint8_t { Gym, Garage, Rooftop, Arena };
constexpr float matZ=.60f;
constexpr float ringHalf=4.f;
constexpr V entrance{0,-6,0};
constexpr std::array<V,5> stations={V{-5.9f,-3.7f},V{-5.9f,3.2f},V{5.9f,1},V{5.9f,-5},V{0,-8}};
struct Solid { V center, half; }; // Axis aligned half extents
struct Hall {
    Venue venue=Venue::Gym;
    bool paid=false;
    int lastMorning=-1;
    void finish(int branch);
    Mesh fixed;
    std::vector<Solid> solids;
    std::vector<Light> lights;
    void build(Venue location);
    // eye controls near-rope culling. 0..1 crowd reaction, time in seconds
    void animate(Mesh& out,float time,V eye,float excitement,bool match) const;
    void solid(V center,V fullSize){solids.push_back({center,fullSize*.5f});}
};
}
