#include "Input.h"
#include "PadFeel.h"

namespace roundpc {
namespace {
uint32_t keyboard(UINT code) {
    switch (code) {
        case 'W': case VK_UP: return North;
        case 'S': case VK_DOWN: return South;
        case 'A': case VK_LEFT: return West;
        case 'D': case VK_RIGHT: return East;
        case VK_RETURN: return Accept;
        case VK_ESCAPE: return ReturnTo;
        case 'P': return PauseGame;
        case VK_SPACE: return Slip;
        case 'H': return ViewHelp;
        case 'E': return Use;
        case 'Q': return TurnLeft;
        case 'R': return TurnRight;
        case 'J': return LightHit;
        case 'K': return Straight;
        case 'I': return Hook;
        case 'L': return RoundKick;
        case 'U': return Finish;
        case VK_TAB: return TabNext;
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return Dash | Cover;
        default:
            if (code >= '1' && code <= '5') return Quick1 << (code - '1');
            if (code >= VK_NUMPAD1 && code <= VK_NUMPAD5) return Quick1 << (code - VK_NUMPAD1);
            return 0;
    }
}

constexpr uint32_t axisLT = 1u << 16, axisRT = 1u << 17;

uint32_t padButtons(Page page, uint32_t bits) {
    const bool gym = (page == Page::Gym || page == Page::District);
    const bool fight = page == Page::Ring || page == Page::Lesson;
    uint32_t result = 0;
    if (bits & XINPUT_GAMEPAD_DPAD_UP) result |= gym ? Quick1 : North;
    if (bits & XINPUT_GAMEPAD_DPAD_LEFT) result |= gym ? Quick2 : West;
    if (bits & XINPUT_GAMEPAD_DPAD_RIGHT) result |= gym ? Quick3 : East;
    if (bits & XINPUT_GAMEPAD_DPAD_DOWN) result |= gym ? Quick4 : South;
    if (bits & XINPUT_GAMEPAD_RIGHT_SHOULDER) result |= gym ? Quick5 : fight ? Hook : TabNext;
    if (bits & XINPUT_GAMEPAD_LEFT_SHOULDER) result |= Dash;
    if (bits & XINPUT_GAMEPAD_A) result |= gym ? Use : fight ? Slip : Accept;
    if (bits & XINPUT_GAMEPAD_B) result |= fight ? RoundKick : ReturnTo;
    if (bits & XINPUT_GAMEPAD_X) result |= LightHit;
    if (bits & XINPUT_GAMEPAD_Y) result |= Straight;
    if (bits & axisLT) result |= Cover;
    if (bits & axisRT) result |= Finish;
    if (bits & XINPUT_GAMEPAD_START) result |= PauseGame;
    if (bits & XINPUT_GAMEPAD_BACK) result |= ViewHelp;
    return result;
}

V stick(SHORT x, SHORT y) {
    auto axis = [](SHORT raw) {
        const float amount = clamp((std::abs(float(raw)) / 32767.f - .18f) / .82f);
        return raw < 0 ? -amount : amount;
    };
    return {axis(x),axis(y)};
}

uint32_t cardinal(V axis) {
    // A diagonal should still produce exactly one direction during a timing drill.
    float x = std::abs(axis.x), y = std::abs(axis.y);
    if (std::max(x, y) <= .57f) return 0;
    if (x > y) return axis.x > 0 ? East : West;
    return axis.y > 0 ? North : South;
}
} // namespace

XINPUT_GAMEPAD mapDualSense(const tideway::PadState& pad) {
    // Normalize both backends to one set of button edges and stick dead zones.
    // This is a local data layout only. Nothing is sent through XInput.
    XINPUT_GAMEPAD result{};
    auto bit = [&](bool held, WORD value) { if (held) result.wButtons |= value; };
    bit(pad.cross,XINPUT_GAMEPAD_A);
    bit(pad.circle,XINPUT_GAMEPAD_B);
    bit(pad.square,XINPUT_GAMEPAD_X);
    bit(pad.triangle,XINPUT_GAMEPAD_Y);
    bit(pad.create,XINPUT_GAMEPAD_BACK);
    bit(pad.options,XINPUT_GAMEPAD_START);
    bit(pad.l1,XINPUT_GAMEPAD_LEFT_SHOULDER);
    bit(pad.r1,XINPUT_GAMEPAD_RIGHT_SHOULDER);
    bit(pad.up,XINPUT_GAMEPAD_DPAD_UP);
    bit(pad.down,XINPUT_GAMEPAD_DPAD_DOWN);
    bit(pad.left,XINPUT_GAMEPAD_DPAD_LEFT);
    bit(pad.right,XINPUT_GAMEPAD_DPAD_RIGHT);
    auto thumb = [](float v) { return SHORT(std::lround(clamp(v,-1,1) * 32767.f)); };
    result.sThumbLX = thumb(pad.lx);
    result.sThumbLY = thumb(pad.ly);
    result.sThumbRX = thumb(pad.rx);
    result.sThumbRY = thumb(pad.ry);
    result.bLeftTrigger = BYTE(std::lround(clamp(pad.l2) * 255.f));
    result.bRightTrigger = BYTE(std::lround(clamp(pad.r2) * 255.f));
    return result;
}

void Input::key(UINT code, bool down) {
    if (code >= keys.size() || keys[code] == down) return;
    keys[code] = down;
    if (down && keyboard(code)) {
        downEvents |= keyboard(code);
        usingPad = false;
    }
}

void Input::pointer(int x, int y) {
    if (pointerX == x && pointerY == y) return;
    if (dragging) deltaX += x - pointerX;
    if (std::abs(x-pointerX) + std::abs(y-pointerY) > 1 || dragging) usingPad = false;
    pointerX = x;
    pointerY = y;
    moved = true;
}
void Input::click(bool down) {
    leftTap |= down && !leftDown;
    leftDown = down;
    if (down) usingPad = false;
}
void Input::drag(bool down) {
    if (down) usingPad = false;
    dragging = down;
}
void Input::secondary(Page page, bool down) {
    drag(down && (page == Page::Gym || page == Page::District));
    if (!down) { rightAction = 0; return; }
    usingPad = false;
    if ((page == Page::Gym || page == Page::District) || page == Page::Lesson) return;
    rightAction = page == Page::Ring ? Cover : ReturnTo;
    downEvents |= rightAction;
}
void Input::wheel(int amount) {
    if (amount) { downEvents |= amount > 0 ? North : South; usingPad = false; }
}
void Input::clear() { *this = Input{}; }
void Input::interrupt() {
    clear();
    reconnect[0].sample = reconnect[1].sample = true;
}

Controls Input::sample(Page page, const Press& canvas, float dt,
                       const XINPUT_GAMEPAD* pad, bool sony) {
    Controls out;
    for (UINT key = 0; key < keys.size(); ++key) if (keys[key]) out.held |= keyboard(key);
    out.pressed = downEvents;
    out.held |= rightAction;
    auto pointer = canvas.toGame(float(pointerX), float(pointerY));
    out.pointerX = pointer.x;
    out.pointerY = pointer.y;
    out.lookX = float(deltaX) * 1.6f;
    const uint32_t clickAction = page == Page::Ring || page == Page::Lesson ? LightHit : Mouse;
    if (leftDown) out.held |= clickAction;
    if (leftTap) out.pressed |= clickAction;

    if (pad) {
        if (sony != previousSony) {
            previousButtons = stickDirection = navigation = 0;
            if (sony && !out.pressed && !out.held) usingPad = true;
            previousSony = sony;
        }
        uint32_t bits = pad->wButtons;
        if (pad->bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) bits |= axisLT;
        if (pad->bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) bits |= axisRT;
        V left = stick(pad->sThumbLX, pad->sThumbLY);
        const V right = stick(pad->sThumbRX, pad->sThumbRY);
        // A virtual Xbox pad can appear before the Sony pad reconnects. Each
        // source must release its own initial inputs before generating edges
        // or engaging menu repeat. Unrelated fresh presses still work.
        auto& initial = reconnect[sony ? 1 : 0];
        if (initial.sample) {
            initial.buttons = bits;
            initial.stick = cardinal(left) != 0;
            initial.sample = false;
        }
        initial.buttons &= bits;
        bits &= ~initial.buttons;
        initial.stick &= cardinal(left) != 0;
        if (initial.stick) left = {};
        const uint32_t direction = cardinal(left);
        const uint32_t newPress = padButtons(page, bits & ~previousButtons);
        const uint32_t flick = direction & ~stickDirection;
        if (newPress || flick || ((page == Page::Gym || page == Page::District) && right.x) ||
            (((page == Page::Gym || page == Page::District) || page == Page::Ring) && len2(left) > 0)) usingPad = true;
        out.held |= padButtons(page, bits);
        out.pressed |= newPress;
        if ((page == Page::Gym || page == Page::District) || page == Page::Ring) {
            out.axisX = left.x;
            out.axisY = left.y;
            if ((page == Page::Gym || page == Page::District)) out.lookX += right.x * clamp(dt,0,.1f) * 790.f;
        } else {
            out.held |= direction;
            out.pressed |= flick;
        }
        previousButtons = bits;
        stickDirection = direction;
    } else {
        if (usingPad) usingPad = false;
        previousSony = false;
        previousButtons = stickDirection = 0;
    }

    // Only repeat menu navigation. Never repeat techniques or drill cues.
    uint32_t direction = out.held & (West | East | South | North);
    if (!direction || isAction(page) || direction != navigation) {
        repeat = 0.37f;
        navigation = isAction(page) ? 0 : direction;
    } else if ((repeat -= dt) <= 0) {
        out.pressed |= direction;
        repeat = 0.116f;
    }
    out.pad = usingPad;
    out.playStation = usingPad && sony;
    out.mouseMoved = moved && !usingPad;
    downEvents = 0;
    leftTap = moved = false;
    deltaX = 0;
    return out;
}

const XINPUT_GAMEPAD* Controller::poll() {
    tideway::PadState input;
    if (dualSense.poll(input)) {
        // An input mapper may also expose the very same controller as an
        // Xbox pad. Always prefer the directly connected Sony device.
        user = XUSER_MAX_COUNT;
        sony = true;
        state.Gamepad = mapDualSense(input);
        return &state.Gamepad;
    }
    if (sony) {
        sony = false;
        nextProbe = 0;
        return nullptr; // Pause before accepting a fallback on a later frame.
    }
    if (!probed) {
        probed = true;
        for (const auto* module : {L"xinput1_4.dll",L"xinput9_1_0.dll"}) {
            if (!library.open(module)) continue;
            getState = library.entry<decltype(getState)>("XInputGetState");
            if (getState) break;
        }
    }
    if (!getState) return nullptr;
    auto now = GetTickCount64();
    if (connected()) {
        if (getState(user, &state) == ERROR_SUCCESS) return &state.Gamepad;
        user = XUSER_MAX_COUNT;
    }
    if (now >= nextProbe) {
        nextProbe = now + 1150;
        for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
            if (getState(slot, &state) == ERROR_SUCCESS) {
                user = slot;
                return &state.Gamepad;
            }
        }
    }
    return nullptr;
}

void Controller::feedback(const Game& game) {
    if (!sony) return;
    const auto desired = resistance(game);
    dualSense.feedback(desired.left,desired.right);
}

} // namespace roundpc
