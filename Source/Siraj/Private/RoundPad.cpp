#include "RoundPad.h"
#include "PadFeel.h"
#include <cmath>

#if defined(_WIN32)
#if __has_include("Windows/WindowsHWrapper.h")
#include "Windows/WindowsHWrapper.h"
#endif
#include "../../../Platforms/Windows/TidewayPad.h"

namespace RoundPadDetail {
using FState = tideway::PadState;
struct FDevice { tideway::DualSense Pad; };
static bool Read(FDevice*& Device, FState& Out) {
    if (!Device) Device = new FDevice();
    return Device->Pad.poll(Out);
}
static void Feel(FDevice* Device, float Left, float Right) {
    if (Left > 0 || Right > 0) Device->Pad.feedback(Left,Right);
    else Device->Pad.silence();
}
static void Close(FDevice*& Device) {
    delete Device;
    Device = nullptr;
}
}
#elif !defined(__APPLE__)
namespace RoundPadDetail {
bool Read(FDevice*&, FState&) { return false; }
void Feel(FDevice*, float, float) {}
void Close(FDevice*&) {}
}
#endif

FRoundPad::FRoundPad() = default;
FRoundPad::~FRoundPad() { Reset(); }

bool FRoundPad::Native(siraj::Controls& Keys, const siraj::Game& Story, float Dt) {
    using namespace siraj;
    const bool Home = Story.page == Page::Gym || Story.page == Page::District;
    const bool Fight = Story.page == Page::Ring;
    const bool Live = Fight || Story.page == Page::Lesson;
    RoundPadDetail::FState Pad;
    if (!RoundPadDetail::Read(Device,Pad)) {
        if (Connected && Story.padMode && Story.playStation && (Home || Live || Story.inDialogue() ||
            Story.page == Page::Walkout || Story.page == Page::Break)) {
            Keys.pressed |= PauseGame;
        }
        LastButtons = LastAxis = 0;
        Connected = PendingPad = false;
        return false;
    }

    // At high refresh rates the shared fixed step can process a press on the
    // following frame. Retain the device family until that press is consumed.
    bool Active = (!Connected || (PendingPad && Story.pending)) &&
                  !Keys.held && !Keys.pressed && !Keys.mouseMoved;
    Connected = true;
    // Remember physical edges, not their meaning on the old screen. Holding
    // Cross on a page transition must never trigger a second action.
    std::uint32_t Held = 0, Mask = 1;
    auto Key = [&](bool Down, std::uint32_t Action) {
        if (Down) {
            Held |= Mask;
            Keys.held |= Action;
            if (!(LastButtons & Mask)) { Keys.pressed |= Action; Active = true; }
        }
        Mask <<= 1;
    };
    Key(Pad.cross,Live ? Slip : Home ? Use : Accept);
    Key(Pad.circle,Live ? RoundKick : ReturnTo);
    Key(Pad.square,LightHit);
    Key(Pad.triangle,Straight);
    Key(Pad.l2 > .12f,Cover);
    Key(Pad.r2 > .12f,Finish);
    Key(Pad.l1,Dash);
    Key(Pad.r1,Home ? Quick5 : Live ? Hook : TabNext);
    Key(Pad.options,PauseGame);
    Key(Pad.create,ViewHelp);
    Key(Pad.up,Home ? Quick1 : North);
    Key(Pad.left,Home ? Quick2 : West);
    Key(Pad.right,Home ? Quick3 : East);
    Key(Pad.down,Home ? Quick4 : South);
    LastButtons = Held;

    auto Axis = [](float Value) {
        if (!std::isfinite(Value)) return 0.f;
        const float Amount = clamp((std::abs(Value) - .18f) / .82f);
        return Value < 0 ? -Amount : Amount;
    };
    const float X = Axis(Pad.lx), Y = Axis(Pad.ly);
    std::uint32_t Direction = 0;
    if (std::abs(X) > .57f || std::abs(Y) > .57f) {
        if (std::abs(X) > std::abs(Y)) Direction = X > 0 ? East : West;
        else Direction = Y > 0 ? North : South;
    }
    if (Home || Fight) {
        Keys.axisX = X;
        Keys.axisY = Y;
        Active |= X != 0 || Y != 0;
    } else {
        const auto Pressed = Direction & ~LastAxis;
        Keys.pressed |= Pressed;
        Keys.held |= Direction;
        Active |= Pressed != 0;
    }
    LastAxis = Direction;
    if (Home) {
        const float Turn = Axis(Pad.rx);
        Keys.lookX += Turn * clamp(Dt,0,.1f) * 790.f;
        Active |= Turn != 0;
    }
    if (Active) Keys.pad = Keys.playStation = true;
    PendingPad = Active;
    return true;
}

void FRoundPad::Feedback(const siraj::Game& Story, bool Foreground) {
    if (!Device) return;
    const auto Desired = Foreground && Connected ? siraj::resistance(Story) : siraj::Resistance{};
    RoundPadDetail::Feel(Device,Desired.left,Desired.right);
}

void FRoundPad::Reset() {
    if (Device) RoundPadDetail::Close(Device);
    LastButtons = LastAxis = 0;
    Connected = PendingPad = false;
}
