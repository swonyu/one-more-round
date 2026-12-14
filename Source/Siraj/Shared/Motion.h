#pragma once
#include "Captured.h"
#include "SirajActors.h"
namespace siraj {
// Millimetre precision samples in a canonical local skeleton, shared by all fighters.
class MotionLibrary {
public:
    struct Clip {
        int samples=0;
        float impact=0,blend=1;
        std::vector<Skeleton> poses;
    };
    std::array<Clip,24> clips;
    bool load(const unsigned char* bytes,std::size_t size);
    bool sample(Pose& pose,Skeleton& baked)const;
};
}
