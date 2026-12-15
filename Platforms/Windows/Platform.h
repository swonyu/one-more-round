#pragma once

#include "RoundGame.h"
#include "Press.h"
#include "Resources.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace roundpc {

using namespace siraj;

inline void check(HRESULT result, const char* operation) {
    if (FAILED(result)) {
        char status[24]{};
        std::snprintf(status, sizeof status, " (0x%08lX)", static_cast<unsigned long>(result));
        throw std::runtime_error(std::string(operation) + status);
    }
}

struct Bytes {
    const unsigned char* data = nullptr;
    DWORD size = 0;
};

inline Bytes asset(int number) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(number), RT_RCDATA);
    HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
    Bytes bytes;
    if (loaded) {
        bytes.data = static_cast<const unsigned char*>(LockResource(loaded));
        bytes.size = SizeofResource(nullptr, resource);
    }
    if (!bytes.data || !bytes.size) {
        throw std::runtime_error("The executable is missing asset " + std::to_string(number) + ".");
    }
    return bytes;
}

inline void loadStory(Game& game, Press& press) {
    const auto type = asset(ROUND_PRESS);
    if (type.size != sizeof(Fonts)) throw std::runtime_error("The type atlas has a different version.");
    std::memcpy(&press.fonts, type.data, sizeof(Fonts));
    auto motion = asset(ROUND_MOTION);
    if (!game.captures.load(motion.data, motion.size)) {
        throw std::runtime_error("The motion capture library could not be loaded.");
    }
#ifdef ROUND_HAS_TROPHY
    auto cup = asset(ROUND_TROPHY);
    if (!game.loadTrophy(cup.data, cup.size)) throw std::runtime_error("The trophy mesh is unreadable.");
#endif
}

// Some Windows installations omit optional game or media components. Resolve
// only the installed system libraries, and keep input and video usable if the
// controller or audio layer is absent.
class SystemLibrary {
    HMODULE library = nullptr;
public:
    SystemLibrary() = default;
    SystemLibrary(const SystemLibrary&) = delete;
    SystemLibrary& operator=(const SystemLibrary&) = delete;
    ~SystemLibrary() { if (library) FreeLibrary(library); }
    bool open(const wchar_t* name) {
        if (library) FreeLibrary(library);
        library = LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        return library != nullptr;
    }
    template<class Fn> Fn entry(const char* name) const {
        FARPROC raw = library ? GetProcAddress(library,name) : nullptr;
        Fn fn = nullptr;
        static_assert(sizeof(fn)==sizeof(raw));
        std::memcpy(&fn,&raw,sizeof(fn));
        return fn;
    }
};

struct File {
    HANDLE handle = INVALID_HANDLE_VALUE;
    File() = default;
    explicit File(HANDLE value) : handle(value) {}
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    explicit operator bool() const { return handle != INVALID_HANDLE_VALUE; }
    void close() {
        if (*this) CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
    }
    ~File() { close(); }
};

inline bool isAction(Page page) {
    return page == Page::Ring || page == Page::Lesson || page == Page::Gym || page == Page::District
        || page == Page::Opening || page == Page::Morning || page == Page::AfterBell;
}

} // namespace roundpc
