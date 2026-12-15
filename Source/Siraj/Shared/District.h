#pragma once
#include "Harbor.h"
#include <array>

namespace siraj {
struct Stop {
    Place place;
    const char *speaker,*title,*ask,*favor,*claim,*afterFavor,*afterClaim;
};
extern const Stop visits[6];

struct Outing {
    Harbor block;
    std::vector<V> path;
    // Cache the route preview while the map is open. Never search once per frame.
    std::vector<V> preview;
    Place previewPlace=Place::Count;
    int leg=0;
    Place target=Place::Gym,near=Place::Count;
    bool marked=false,assisted=false,late=false;
    float elapsed=0,stuck=0,remaining=0,turnDelay=0,navAge=0;
    int race=-1;
    double clock=0;
    int lastHundredths=0,sundayBest=0; // Sunday times end when the walk does.
    float resultTime=0;
    bool personalBest=false,earnedStamina=false;
    void clearResult(){lastHundredths=0;resultTime=0;personalBest=earnedStamina=false;}
    // Index 0 starts on the waterfront. Finish at the gym.
    static constexpr std::array<Place,5> gates{
        Place::Lookout,Place::Store,Place::Garage,Place::Repair,Place::Gym};
    bool timed() const {return race>0&&race<int(gates.size());}
    Place gate() const {return timed()?gates[race]:Place::Lookout;}
    V waypoint()const{
        return leg<int(path.size())?path[leg]:landmark(target).door;
    }
    void clearPath(){path.clear();leg=0;marked=false;assisted=false;stuck=remaining=0;}
};
} // namespace siraj
