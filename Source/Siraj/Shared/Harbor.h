#pragma once
#include "SirajWorld.h"

namespace siraj {

enum class Place : uint8_t {
    Gym, Garage, Highline, Arena, Station, Repair, Baths, Noodles, Store, Lookout, Count
};

struct Landmark {
    const char* name;
    V door;       // Reachable interaction point just outside the threshold
    V spawn;      // Arrival from an interior, looking along outward
    V outward;    // Wall normal in XY, north is +Y
    V npc;        // Reserved beside the threshold, facing the street
};
const Landmark& landmark(Place place);

// Render height only. Navigation and camera remain on the original plane.
float streetHeight(V p,float blend);

struct Harbor {
    Mesh fixed;
    std::vector<Solid> solids;
    std::vector<Light> lights;
    bool evening=false;

    void build(bool dusk,bool fullTrees=false);
    void animate(Mesh& out,float time,V eye)const;

    // World units are metres. All exterior walking positions are on z=0.
    bool clear(V p,float radius=.36f)const;
    bool visible(V a,V b,float radius=.02f)const;
    V move(V from,V delta,float radius=.36f)const;
    V camera(V focus,V desired)const;
    // Excludes from, includes to. Unreachable endpoints give an empty path.
    std::vector<V> route(V from,V to,float radius=.36f)const;

    static constexpr int pedestrianCount=12;
    V pedestrian(int index,float time,float& heading)const;
};

} // namespace siraj
