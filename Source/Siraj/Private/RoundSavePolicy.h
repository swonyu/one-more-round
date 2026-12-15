#pragma once
#include <cstdint>
#include <string>

namespace siraj { struct Game; }

namespace round_save {
#ifdef _WIN32
using NativePath = std::wstring;
#else
using NativePath = std::string;
#endif

enum class Result { Skipped, Saved, Failed };

struct Journal {
    void load(siraj::Game& game, const NativePath& slotPrefix);
    Result flush(siraj::Game& game, double now, bool quitting);
    std::uint64_t sequence = 0;
    int lastSlot = -1;

private:
    NativePath prefix;
    std::string current, pending;
    int lastAttempt = -1;
    double retryAfter = 0;
    bool protectedPair = false;
    bool seedBoth = false;
    bool commit(const siraj::Game& game);
};
}
