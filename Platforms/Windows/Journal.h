#pragma once
#include "Platform.h"

namespace roundpc {

// The desktop player has its own slot. An Unreal build can use its own save version.
class Journal {
    std::wstring directory;
    File lock;
    bool preserveBrokenSlot = false;
    bool readError = false;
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
