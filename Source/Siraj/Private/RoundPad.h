#pragma once
#include <cstdint>

namespace siraj { struct Controls; struct Game; }

namespace RoundPadDetail {
struct FDevice;
#if !defined(_WIN32)
struct FState {
    bool cross=false, circle=false, square=false, triangle=false;
    bool l1=false, r1=false, create=false, options=false;
    bool up=false, down=false, left=false, right=false;
    float lx=0, ly=0, rx=0, ry=0, l2=0, r2=0;
};
bool Read(FDevice*& Device, FState& Out);
void Feel(FDevice* Device, float Left, float Right);
void Close(FDevice*& Device);
#endif
}

// Construction has no hardware side effects. The first focused Native call
// opens the platform adapter, keeping noninteractive reviews fully isolated.
class FRoundPad final {
    RoundPadDetail::FDevice* Device = nullptr;
    std::uint32_t LastButtons = 0, LastAxis = 0;
    bool Connected = false, PendingPad = false, Baseline = false, Lost = false;
public:
    FRoundPad();
    ~FRoundPad();
    FRoundPad(const FRoundPad&) = delete;
    FRoundPad& operator=(const FRoundPad&) = delete;
    bool Native(siraj::Controls& Keys, const siraj::Game& Story, float Dt);
    void Feedback(const siraj::Game& Story, bool Foreground);
    void Reset();
    void Suspend() { Baseline = true; PendingPad = false; }
    bool Interrupted() const { return Lost; }
};
