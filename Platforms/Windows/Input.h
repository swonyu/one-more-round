#pragma once
#include "Platform.h"
#include "TidewayPad.h"
#include <xinput.h>

namespace roundpc {

XINPUT_GAMEPAD mapDualSense(const tideway::PadState& pad);
void verifyDualSense();

class Input {
    std::array<bool, 256> keys{};
    uint32_t downEvents = 0;
    uint32_t previousButtons = 0;
    uint32_t stickDirection = 0;
    uint32_t navigation = 0;
    float repeat = 0;
    int pointerX = -1, pointerY = -1, deltaX = 0;
    bool usingPad = false, previousSony = false;
    struct InitialState {
        bool sample = false, stick = false;
        uint32_t buttons = 0;
    };
    InitialState reconnect[2]{};
    bool moved = false;
    bool leftDown = false, leftTap = false, dragging = false;
    uint32_t rightAction = 0;
public:
    void key(UINT code, bool down);
    void pointer(int x, int y);
    void click(bool down);
    void drag(bool down);
    void secondary(Page page, bool down);
    void wheel(int amount);
    void clear();
    void interrupt();
    bool captured() const { return dragging || leftDown || rightAction; }
    bool looking() const { return dragging; }
    bool padActive() const { return usingPad; }
    Controls sample(Page page, const Press& canvas, float dt,
                    const XINPUT_GAMEPAD* pad, bool sony = false);
};

class Controller {
    tideway::DualSense dualSense;
    SystemLibrary library;
    decltype(&XInputGetState) getState = nullptr;
    bool probed = false, sony = false;
    DWORD user = XUSER_MAX_COUNT;
    ULONGLONG nextProbe = 0;
    XINPUT_STATE state{};
public:
    bool connected() const { return sony || user < XUSER_MAX_COUNT; }
    bool playStation() const { return sony; }
    const XINPUT_GAMEPAD* poll();
    void feedback(const Game& game);
    void silence() { dualSense.silence(); }
};

} // namespace roundpc
