#include "../RoundPad.h"
#if __has_include("Mac/MacSystemIncludes.h")
// Import Carbon through Unreal's scoped FVector alias before GameController.
#include "Mac/MacSystemIncludes.h"
#include <GameController/GameController.h>
#else
#pragma push_macro("FVector")
#define FVector RoundAppleNumberVector
#import <GameController/GameController.h>
#pragma pop_macro("FVector")
#endif
#include <cmath>

namespace RoundPadDetail {

// Keep a reference to this exact profile until its effects are cleared.
// Never take ownership of the engine's connection or event callbacks.
struct FDevice {
    GCDualSenseGamepad* Profile;
    float Left = 0, Right = 0;
    bool Adaptive;
    FDevice(GCDualSenseGamepad* Pad, bool Supports) : Profile(Pad), Adaptive(Supports) {
#if !__has_feature(objc_arc)
        [Profile retain];
#endif
    }
    ~FDevice() {
#if !__has_feature(objc_arc)
        [Profile release];
#endif
    }
};

static FState Sample(GCExtendedGamepad* Pad) {
    FState State;
    State.cross = Pad.buttonA.isPressed;
    State.circle = Pad.buttonB.isPressed;
    State.square = Pad.buttonX.isPressed;
    State.triangle = Pad.buttonY.isPressed;
    State.l1 = Pad.leftShoulder.isPressed;
    State.r1 = Pad.rightShoulder.isPressed;
    State.options = Pad.buttonMenu.isPressed;
    State.create = Pad.buttonOptions.isPressed;
    State.up = Pad.dpad.up.isPressed;
    State.left = Pad.dpad.left.isPressed;
    State.right = Pad.dpad.right.isPressed;
    State.down = Pad.dpad.down.isPressed;
    State.lx = Pad.leftThumbstick.xAxis.value;
    State.ly = Pad.leftThumbstick.yAxis.value;
    State.rx = Pad.rightThumbstick.xAxis.value;
    State.ry = Pad.rightThumbstick.yAxis.value;
    State.l2 = Pad.leftTrigger.value;
    State.r2 = Pad.rightTrigger.value;
    return State;
}

static void Trigger(GCDualSenseAdaptiveTrigger* Control, float Request, float& Last) {
    const float Value = !std::isfinite(Request) || Request <= 0 ? 0 : Request > .42f ? .42f : Request;
    if (Last == Value) return;
    if (Value > 0) [Control setModeFeedbackWithStartPosition:.125f resistiveStrength:Value];
    else [Control setModeOff];
    Last = Value;
}

void Feel(FDevice* Device, float Left, float Right) {
    if (!Device || !Device->Adaptive || (Left == Device->Left && Right == Device->Right)) return;
    @autoreleasepool {
        Trigger(Device->Profile.leftTrigger,Left,Device->Left);
        Trigger(Device->Profile.rightTrigger,Right,Device->Right);
    }
}

void Close(FDevice*& Device) {
    if (!Device) return;
    Feel(Device,0,0);
    delete Device;
    Device = nullptr;
}

bool Read(FDevice*& Device, FState& Out) {
    @autoreleasepool {
        NSArray<GCController*>* Connected = GCController.controllers;
        GCController* Current = GCController.current;
        if (!Current || [Connected indexOfObjectIdenticalTo:Current] == NSNotFound)
            Current = Connected.count == 1 ? Connected.firstObject : nil;
        GCExtendedGamepad* Input = Current.extendedGamepad;
        if (!Current || Current.isSnapshot || ![Input isKindOfClass:[GCDualSenseGamepad class]]) {
            Close(Device);
            return false;
        }
        if (Device && Device->Profile != Input) {
            Close(Device);
            return false;
        }
        if (!Device) {
            bool Supports = false;
            if (@available(macOS 12.0, *))
                Supports = [Current.productCategory isEqualToString:GCProductCategoryDualSense];
            Device = new FDevice((GCDualSenseGamepad*)Input, Supports);
        }
        Out = Sample(Input);
        return true;
    }
}

} // namespace RoundPadDetail
