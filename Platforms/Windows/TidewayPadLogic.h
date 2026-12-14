#pragma once

// Device-independent portions of the Windows adapter. The same translation
// and effect queue are used by the live controller and the offline checks.
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace tideway {

struct PadState {
    bool cross = false, circle = false, square = false, triangle = false;
    bool l1 = false, r1 = false, create = false, options = false;
    bool up = false, down = false, left = false, right = false;
    float lx = 0, ly = 0, rx = 0, ry = 0, l2 = 0, r2 = 0;
};

namespace pad_detail {

using Model = std::uint16_t;
constexpr Model sony = 0x054c, standard = 0x0ce6, edge = 0x0df2;
constexpr int ps5 = 6; // SDL_GAMEPAD_TYPE_PS5 in SDL 3

inline bool isSonyPad(Model vendor, Model product, int type, bool simulated) {
    return !simulated && type == ps5 && vendor == sony && (product == standard || product == edge);
}

// SDL stick endpoints are asymmetric. Negate AFTER normalization, so the
// signed minimum (fully up) never overflows into a downward movement.
inline float stick(std::int16_t value) {
    return value / (value < 0 ? 32768.f : 32767.f);
}
inline float trigger(std::int16_t value) {
    return value > 0 ? value / 32767.f : 0.f;
}

template<class Button, class Axis>
PadState sample(Button button, Axis axis) {
    // SDL_GamepadButton / SDL_GamepadAxis order, including unused Guide and
    // thumb-click slots. Sticks remain unfiltered for each host's dead zone.
    PadState pad;
    pad.cross = button(0);
    pad.circle = button(1);
    pad.square = button(2);
    pad.triangle = button(3);
    pad.create = button(4);
    pad.options = button(6);
    pad.l1 = button(9);
    pad.r1 = button(10);
    pad.up = button(11);
    pad.down = button(12);
    pad.left = button(13);
    pad.right = button(14);
    pad.lx = stick(axis(0));
    pad.ly = -stick(axis(1));
    pad.rx = stick(axis(2));
    pad.ry = -stick(axis(3));
    pad.l2 = trigger(axis(4));
    pad.r2 = trigger(axis(5));
    return pad;
}

// Convert only conventional Windows HID interface names to PnP instance IDs.
// Other transports still work for input. They cannot qualify for feedback.
inline std::wstring upperId(std::wstring id) {
    for (wchar_t& c : id) if (c >= L'a' && c <= L'z') c = wchar_t(c - L'a' + L'A');
    return id;
}

inline std::wstring deviceId(const char* path) {
    if (!path) return {};
    std::wstring name;
    for (; *path; ++path) {
        if (static_cast<unsigned char>(*path) > 127 || name.size() >= 1024) return {};
        name += wchar_t(*path);
    }
    name = upperId(name);
    if (name.compare(0, 8, L"\\\\?\\HID#") != 0) return {};
    const auto suffix = name.find(L"#{", 8);
    if (suffix == std::wstring::npos || name.back() != L'}') return {};
    name = name.substr(4, suffix - 4);
    int separators = 0;
    for (wchar_t& c : name) {
        if (c == L'\\' || c == L'/') return {};
        if (c == L'#') { ++separators; c = L'\\'; }
    }
    if (separators != 2 || name.back() == L'\\') return {};
    return name;
}

inline bool identifies(std::wstring_view id, Model model) {
    if (model != standard && model != edge) return false;
    const auto slash = id.find(L'\\');
    if (slash == id.npos) return false;
    auto hardware = id.substr(slash+1);
    hardware = hardware.substr(0, hardware.find(L'\\'));
    const wchar_t* usb = model == standard ? L"VID_054C&PID_0CE6" : L"VID_054C&PID_0DF2";
    const wchar_t* bt = model == standard ? L"VID&0002054C_PID&0CE6" : L"VID&0002054C_PID&0DF2";
    const wchar_t* radio = model == standard ? L"VID&0001054C_PID&0CE6" : L"VID&0001054C_PID&0DF2";
    for (const auto* marker : {usb,bt,radio}) {
        const auto offset = hardware.find(marker);
        if (offset == hardware.npos) continue;
        const auto end = offset + std::char_traits<wchar_t>::length(marker);
        if ((offset == 0 || hardware[offset-1] == L'_') &&
            (end == hardware.size() || hardware[end] == L'&' || hardware[end] == L'_')) return true;
    }
    return false;
}

// Require an actual parent bus. A platform mapping or a VID/PID by itself
// doesn't distinguish a virtual pad from the user's DualSense.
inline bool physicalParent(std::wstring_view id, Model model) {
    if (id.substr(0,4) != L"USB\\" && id.substr(0,8) != L"BTHENUM\\") return false;
    return identifies(id, model);
}

inline bool supportsEffects(bool physical, bool mapped, bool rgb, bool rumble) {
    // SDL advertises these two features for the enhanced DualSense driver.
    // Its trigger-rumble property describes independent vibration motors on
    // other controllers. It is NOT the adaptive trigger capability.
    return physical && !mapped && rgb && rumble;
}

using Packet = std::array<std::uint8_t,47>;

inline std::uint8_t force(float amount) {
    if (!std::isfinite(amount) || amount <= 0) return 0;
    // Max 107/255. No hard-stop or vibration modes.
    return static_cast<std::uint8_t>((amount < .42f ? amount : .42f) * 255.f + .5f);
}

inline Packet packet(std::uint8_t left, std::uint8_t right) {
    // SDL's PS5 driver owns the USB and Bluetooth transport framing and CRC.
    // Same effect layout as SDL's testcontroller sample. Modify only the two
    // 11-byte trigger records. 0x05 releases, 0x01 gives smooth resistance.
    Packet result{};
    result[0] = 0x0c;
    auto set = [&](int at, std::uint8_t value) {
        result[at] = value ? 0x01 : 0x05;
        if (value) {
            result[at+1] = 32; // Free initial travel, no impediment at rest.
            result[at+2] = value > 107 ? 107 : value;
        }
    };
    set(10, right);
    set(21, left);
    return result;
}

class Effects {
    std::uint8_t appliedLeft = 0, appliedRight = 0;
    std::uint64_t nextChange = 0;
    bool unavailable = false;
public:
    bool active() const { return appliedLeft || appliedRight; }
    bool failed() const { return unavailable; }

    template<class Send>
    void stop(Send send) {
        if (!active()) return;
        if (send(packet(0,0))) {
            appliedLeft = appliedRight = 0;
            nextChange = 0;
        } else {
            unavailable = true;
        }
    }

    template<class Send>
    void update(float l, float r, std::uint64_t now, Send send) {
        if (unavailable) {
            if (active() && now >= nextChange) {
                stop(send);
                nextChange = now + 250;
            }
            return;
        }
        const auto left = force(l);
        const auto right = force(r);
        if (appliedLeft == left && appliedRight == right) return;
        if (!left && !right) { stop(send); return; }
        // Never throttle a release, even if only one side goes slack.
        const bool release = (!left && appliedLeft) || (!right && appliedRight);
        if (!release && now < nextChange) return;
        if (!send(packet(left,right))) {
            unavailable = true;
            stop(send);
            return;
        }
        appliedLeft = left;
        appliedRight = right;
        nextChange = now + 25;
    }
};

} // namespace pad_detail
} // namespace tideway
