#include "Journal.h"
#include <shlobj.h>

namespace roundpc {
namespace {
bool ensureDirectory(const std::wstring& path) {
    if (CreateDirectoryW(path.c_str(), nullptr)) return true;
    DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

enum class Status { Absent, Invalid, Valid, Denied };
struct Snapshot {
    Status status = Status::Absent;
    std::string bytes;

    explicit Snapshot(const std::wstring& name) {
        File file(CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
        if (!file) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND) status = Status::Denied;
            return;
        }
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file.handle, &size)) { status = Status::Denied; return; }
        if (size.QuadPart < 32 || size.QuadPart > 2048) { status = Status::Invalid; return; }
        bytes.resize(static_cast<size_t>(size.QuadPart));
        DWORD count = 0;
        if (!ReadFile(file.handle, bytes.data(), DWORD(bytes.size()), &count, nullptr) || count != bytes.size()) {
            status = Status::Denied;
            return;
        }
        Game checkGame;
        status = checkGame.restore(bytes) ? Status::Valid : Status::Invalid;
    }
    bool valid() const { return status == Status::Valid; }
};

// Stage on the same volume, flush the bytes, then re-open and parse using the
// game's real decoder. Neither user file changes until the candidate passes.
class Staged {
    std::wstring path;
public:
    Staged() = default;
    Staged(const Staged&) = delete;
    Staged& operator=(const Staged&) = delete;
    ~Staged() { if (!path.empty()) DeleteFileW(path.c_str()); }

    bool prepare(const std::wstring& destination, const std::string& contents) {
        const auto base = destination + L".stage." + std::to_wstring(GetCurrentProcessId())
                        + L"." + std::to_wstring(GetTickCount64());
        File file(CreateFileW(base.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr));
        if (!file) return false;
        path = base;
        DWORD written = 0;
        if (!WriteFile(file.handle, contents.data(), DWORD(contents.size()), &written, nullptr)
            || written != contents.size() || !FlushFileBuffers(file.handle)) return false;
        file.close();
        Snapshot verify(path);
        return verify.valid() && verify.bytes == contents;
    }

    bool publish(const std::wstring& destination) {
        if (!MoveFileExW(path.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return false;
        path.clear();
        return true;
    }
};
} // namespace

std::wstring Journal::location() {
    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &folder))) return {};
    std::wstring root = std::wstring(folder) + L"\\OneMoreRound";
    CoTaskMemFree(folder);
    if (!ensureDirectory(root)) return {};
    return root + L"\\Native";
}

Journal::Journal(std::wstring target) : directory(std::move(target)) {
    if (directory.empty() || !ensureDirectory(directory)) return;
    std::wstring filename = directory + L"\\session.lock";
    lock.handle = CreateFileW(filename.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (!lock && GetLastError() == ERROR_SHARING_VIOLATION)
        throw std::runtime_error("One More Round is already running. Return to the open window to continue.");
}

void Journal::load(Game& game) {
    if (!lock) { game.saveFailed = true; return; }
    Snapshot main(directory + L"\\career.sav");
    Snapshot backup(directory + L"\\career.bak");
    readError = main.status == Status::Denied || backup.status == Status::Denied;
    if (main.valid()) {
        game.restore(main.bytes);
    } else if (backup.valid()) {
        game.restore(backup.bytes);
        game.restored = true;
        game.configDirty = true; // Repair from the backup without rotating a corrupt primary.
    } else if (main.status == Status::Invalid || backup.status == Status::Invalid) {
        // Changing an option must not destroy both unreadable files. Wait for New Career.
        preserveBrokenSlot = true;
    }
    game.saveFailed = preserveBrokenSlot || readError;
    if (!game.hasHardwareRT && game.prefs.quality == 3) game.prefs.quality = 2;
}

bool Journal::commit(const Game& game) {
    if (!lock || readError || (preserveBrokenSlot && !game.career.has)) return false;
    const auto primary = directory + L"\\career.sav";
    const auto backup = directory + L"\\career.bak";
    const auto bytes = game.serialize();

    Staged candidate;
    if (!candidate.prepare(primary, bytes)) return false;
    Snapshot current(primary);
    Snapshot previous(backup);
    if (current.status == Status::Denied || previous.status == Status::Denied) return false;
    // The initial save gets two intact copies. A recovery keeps the only good
    // backup in place. Ordinary commits rotate the last validated primary.
    const auto& safe = current.valid() ? current.bytes : bytes;
    const bool rotate = !previous.valid() || (current.valid() && previous.bytes != safe);
    Staged fallback;
    if (rotate && !fallback.prepare(backup, safe)) return false;
    if (!candidate.publish(primary)) return false;
    Snapshot published(primary);
    if (!published.valid() || published.bytes != bytes) return false;
    if (rotate && !fallback.publish(backup)) return false;
    preserveBrokenSlot = false;
    return true;
}

void Journal::flush(Game& game, bool quitting) {
    if (!game.careerDirty && !game.configDirty) return;
    if (!quitting && game.saveVersion == lastAttempt && game.global < retryAfter) return;
    lastAttempt = game.saveVersion;
    retryAfter = game.global + 4.0;
    if (commit(game)) {
        game.careerDirty = game.configDirty = false;
        if (game.saveFailed) game.savedTime = 1.8f;
        game.saveFailed = false;
    } else {
        game.saveFailed = true;
        game.savedTime = 0;
    }
}

} // namespace roundpc
