#pragma once

// Windows-only, header-only gamepad adapter shared by both players. SDL3 is
// private to this process. No installed driver, registry or Steam changes.
#include "TidewayPadLogic.h"
#include <cstring>
#ifndef _WINDOWS_
#include <windows.h>
#endif

namespace tideway {
namespace pad_detail {

template<class Proc>
bool bind(HMODULE module, Proc& proc, const char* name) {
    FARPROC entry = GetProcAddress(module, name);
    static_assert(sizeof(proc) == sizeof(entry));
    std::memcpy(&proc, &entry, sizeof(proc));
    return proc != nullptr;
}

// Read Windows PnP metadata only. Input works even if this check fails or
// an unfamiliar transport is encountered. Effects fail closed in that case.
inline bool physical(const char* path, Model model) {
    auto id = deviceId(path);
    if (!identifies(id, model)) return false;
    HMODULE cfg = LoadLibraryExW(L"cfgmgr32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!cfg) return false;
    DWORD (WINAPI *locate)(DWORD*, wchar_t*, DWORD) = nullptr;
    DWORD (WINAPI *parent)(DWORD*, DWORD, DWORD) = nullptr;
    DWORD (WINAPI *name)(DWORD, wchar_t*, DWORD, DWORD) = nullptr;
    DWORD node = 0;
    bool verified = false;
    if (bind(cfg, locate, "CM_Locate_DevNodeW") &&
        bind(cfg, parent, "CM_Get_Parent") && bind(cfg, name, "CM_Get_Device_IDW") &&
        !locate(&node, id.data(), 0)) {
        for (int depth = 0; depth != 6; ++depth) {
            DWORD next = 0;
            wchar_t raw[512]{};
            if (parent(&next, node, 0) || name(next, raw, 512, 0)) break;
            const auto ancestor = upperId(raw);
            if (physicalParent(ancestor, model)) { verified = true; break; }
            if (ancestor.compare(0, 4, L"HID\\") != 0) break;
            node = next;
        }
    }
    FreeLibrary(cfg);
    return verified;
}

// The x64 C entry points below are the only SDL ABI used by the adapter.
// Resolving them here keeps SDL optional on Windows, with no SDL entry point,
// window, audio, renderer or event loop taking ownership from the host.
struct SDL {
    using ID = std::uint32_t;
    struct Gamepad;
    HMODULE library = nullptr;
    int (*version)() = nullptr;
    void (*ready)() = nullptr;
    std::uint32_t (*started)(std::uint32_t) = nullptr;
    bool (*hint)(const char*, const char*) = nullptr;
    bool (*init)(std::uint32_t) = nullptr;
    void (*quit)(std::uint32_t) = nullptr;
    void (*padEvents)(bool) = nullptr;
    void (*stickEvents)(bool) = nullptr;
    void (*update)() = nullptr;
    ID* (*list)(int*) = nullptr;
    void (*release)(void*) = nullptr;
    bool (*simulated)(ID) = nullptr;
    Model (*vendor)(ID) = nullptr;
    Model (*model)(ID) = nullptr;
    int (*type)(ID) = nullptr;
    Gamepad* (*open)(ID) = nullptr;
    void (*close)(Gamepad*) = nullptr;
    bool (*connected)(Gamepad*) = nullptr;
    const char* (*path)(Gamepad*) = nullptr;
    std::uint64_t (*steam)(Gamepad*) = nullptr;
    std::uint32_t (*properties)(Gamepad*) = nullptr;
    bool (*flag)(std::uint32_t, const char*, bool) = nullptr;
    bool (*button)(Gamepad*, int) = nullptr;
    std::int16_t (*axis)(Gamepad*, int) = nullptr;
    bool (*effect)(Gamepad*, const void*, int) = nullptr;

    SDL() = default;
    SDL(const SDL&) = delete;
    SDL& operator=(const SDL&) = delete;
    ~SDL() { if (library) FreeLibrary(library); }

    bool load() {
        // An explicit path beside the running binary avoids loading a random
        // copy from the working directory, PATH or other applications.
        std::wstring location(32768, L'\0');
        const auto size = GetModuleFileNameW(nullptr, location.data(), 32768);
        if (!size || size >= location.size()) return false;
        location.resize(size);
        const auto slash = location.rfind(L'\\');
        if (slash == location.npos) return false;
        location.replace(slash + 1, location.npos, L"SDL3.dll");
        library = LoadLibraryExW(location.c_str(), nullptr,
                                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        return library && bind(library, version, "SDL_GetVersion") &&
            version() >= 3004022 && version() < 4000000 &&
            bind(library, ready, "SDL_SetMainReady") &&
            bind(library, started, "SDL_WasInit") &&
            bind(library, hint, "SDL_SetHint") &&
            bind(library, init, "SDL_InitSubSystem") &&
            bind(library, quit, "SDL_QuitSubSystem") &&
            bind(library, padEvents, "SDL_SetGamepadEventsEnabled") &&
            bind(library, stickEvents, "SDL_SetJoystickEventsEnabled") &&
            bind(library, update, "SDL_UpdateGamepads") &&
            bind(library, list, "SDL_GetGamepads") &&
            bind(library, release, "SDL_free") &&
            bind(library, simulated, "SDL_IsJoystickVirtual") &&
            bind(library, vendor, "SDL_GetGamepadVendorForID") &&
            bind(library, model, "SDL_GetGamepadProductForID") &&
            bind(library, type, "SDL_GetRealGamepadTypeForID") &&
            bind(library, open, "SDL_OpenGamepad") &&
            bind(library, close, "SDL_CloseGamepad") &&
            bind(library, connected, "SDL_GamepadConnected") &&
            bind(library, path, "SDL_GetGamepadPath") &&
            bind(library, steam, "SDL_GetGamepadSteamHandle") &&
            bind(library, properties, "SDL_GetGamepadProperties") &&
            bind(library, flag, "SDL_GetBooleanProperty") &&
            bind(library, button, "SDL_GetGamepadButton") &&
            bind(library, axis, "SDL_GetGamepadAxis") &&
            bind(library, effect, "SDL_SendGamepadEffect");
    }
};

inline bool foreground() {
    DWORD owner = 0;
    const HWND window = GetForegroundWindow();
    return window && !IsIconic(window) &&
        GetWindowThreadProcessId(window, &owner) && owner == GetCurrentProcessId();
}
} // namespace pad_detail

class DualSense {
    static constexpr std::uint32_t gamepadSubsystem = 0x00002000u;
    static constexpr std::uint32_t joystickSubsystem = 0x00000200u;
    pad_detail::SDL api;
    pad_detail::SDL::Gamepad* pad = nullptr;
    pad_detail::Effects effects;
    bool attempted = false, running = false, supported = false;
    std::uint64_t nextScan = 0;

    bool start() {
        if (attempted) return running;
        attempted = true;
        if (!api.load()) return false;
        if (!api.started(0)) api.ready();
        const bool own = !api.started(gamepadSubsystem | joystickSubsystem);
        if (own) {
            // Keep the host's existing XInput, Raw Input and other backends
            // in charge. Only ask the enhanced Bluetooth mode for an effect.
            api.hint("SDL_JOYSTICK_ENHANCED_REPORTS", "auto");
            api.hint("SDL_JOYSTICK_HIDAPI_PS5", "1");
            api.hint("SDL_JOYSTICK_HIDAPI_XBOX", "0");
            api.hint("SDL_JOYSTICK_RAWINPUT", "0");
            api.hint("SDL_XINPUT_ENABLED", "0");
            api.hint("SDL_JOYSTICK_GAMEINPUT", "0");
            api.hint("SDL_JOYSTICK_DIRECTINPUT", "0");
            api.hint("SDL_JOYSTICK_WGI", "0");
        }
        running = api.init(gamepadSubsystem);
        if (running && own) {
            api.padEvents(false);
            api.stickEvents(false);
        }
        return running;
    }

    void scan() {
        int count = 0;
        auto* ids = api.list(&count);
        if (!ids) return;
        for (int i = 0; i < count; ++i) {
            const auto id = ids[i];
            const auto product = api.model(id);
            if (!pad_detail::isSonyPad(api.vendor(id), product, api.type(id), api.simulated(id))) continue;
            auto* candidate = api.open(id);
            if (!candidate) continue;
            if (!api.connected(candidate) || api.steam(candidate)) {
                api.close(candidate);
                continue;
            }
            pad = candidate;
            const auto props = api.properties(pad);
            supported = pad_detail::supportsEffects(
                pad_detail::physical(api.path(pad), product), api.steam(pad) != 0,
                api.flag(props, "SDL.joystick.cap.rgb_led", false),
                api.flag(props, "SDL.joystick.cap.rumble", false));
            break;
        }
        api.release(ids);
    }

    bool send(const pad_detail::Packet& data) {
        return supported && pad && api.connected(pad) && !api.steam(pad) &&
            api.effect(pad, data.data(), static_cast<int>(data.size()));
    }

    void close() {
        if (!pad) return;
        silence();
        api.close(pad);
        pad = nullptr;
        effects = {};
        supported = false;
        nextScan = 0;
    }

public:
    DualSense() = default;
    DualSense(const DualSense&) = delete;
    DualSense& operator=(const DualSense&) = delete;
    ~DualSense() {
        close();
        if (running) api.quit(gamepadSubsystem);
    }

    bool poll(PadState& out) {
        out = {};
        if (!pad_detail::foreground()) { silence(); return false; }
        if (!start()) return false;
        api.update();
        if (pad && (!api.connected(pad) || api.steam(pad))) {
            // Let the host observe a lost connection and pause play before
            // switching devices. A detached pad cannot receive an off packet.
            close();
            return false;
        }
        if (!pad) {
            const auto now = GetTickCount64();
            if (now < nextScan) return false;
            nextScan = now + 800;
            scan();
            if (!pad) return false;
        }
        out = pad_detail::sample([&](int b) { return api.button(pad,b); },
                                 [&](int a) { return api.axis(pad,a); });
        return true;
    }

    // Hosts pass siraj::resistance(game). Stop immediately when the host
    // loses focus or suspends rendering, including native resize loops.
    void feedback(float left, float right) {
        if (!supported || !pad) return;
        if (!pad_detail::foreground()) { silence(); return; }
        effects.update(left, right, GetTickCount64(),
                       [&](const auto& bytes) { return send(bytes); });
    }
    void silence() {
        effects.stop([&](const auto& bytes) { return send(bytes); });
    }
    bool canResist() const { return supported && !effects.failed(); }
};

} // namespace tideway
