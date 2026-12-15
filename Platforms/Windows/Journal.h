#pragma once
#include "Platform.h"

namespace roundpc {

// The desktop player has its own slot. An Unreal build can use its own save version.
class Journal {
    std::wstring directory;
    File lock;
    bool preserveBrokenSlot = false;
    bool hasCareer = false, seedBoth = false;
    // The Windows format has no generation counter. Compare the exact validated
    // payload at each path, including any replacement still awaiting a reread.
    std::string observed[2], pendingBackup;
    int lastAttempt = -1;
    double retryAfter = 0;
    bool commit(const Game& game);
public:
    static std::wstring location();
    explicit Journal(std::wstring directory);
    void load(Game& game);
    void flush(Game& game, bool quitting = false);
};

} // namespace roundpc
