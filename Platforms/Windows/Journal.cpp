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
        File file(CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (!file) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND) status = Status::Denied;
            return;
        }
        status = Status::Denied;
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(file.handle, &info) ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return;
        // Read one byte beyond the decoder's limit. Archiving uses the original file.
        bytes.resize(info.nFileSizeHigh ? 2049u : std::min<DWORD>(info.nFileSizeLow, 2049u));
        DWORD count = 0;
        if (!bytes.empty() && (!ReadFile(file.handle, bytes.data(), DWORD(bytes.size()), &count, nullptr)
                               || count != bytes.size())) return;
        Game checkGame;
        if (checkGame.restore(bytes)) { status = Status::Valid; return; }
        // Never "repair" a slot owned by a later version of the game.
        if (bytes.size() >= 4 && bytes.compare(0, 3, "OMR") == 0 && bytes[3] >= '0' && bytes[3] <= '9'
            && (bytes[3] > '6' || (bytes.size() > 4 && bytes[4] >= '0' && bytes[4] <= '9'))) return;
        status = Status::Invalid;
    }
    bool valid() const { return status == Status::Valid; }
    bool matches(const std::string& observed) const {
        return status != Status::Denied && (valid() ? bytes == observed : observed.empty());
    }
};

// Stage on the same volume, flush the bytes, then re-open and parse using the
// game's real decoder. Neither user file changes until the candidate passes.
class Staged {
    std::wstring path, recovery;
public:
    Staged() = default;
    Staged(const Staged&) = delete;
    Staged& operator=(const Staged&) = delete;
    ~Staged() {
        if (!path.empty()) DeleteFileW(path.c_str());
        // A blocked replacement leaves the original intact. Do not consume
        // another copy's worth of free space on every automatic retry.
        if (!recovery.empty()) DeleteFileW(recovery.c_str());
    }

    bool archive(const std::wstring& source) {
        const auto base = source + L".damaged." + std::to_wstring(GetCurrentProcessId())
                        + L"." + std::to_wstring(GetTickCount64()) + L".";
        for (unsigned i = 0; ; ++i) {
            const auto name = base + std::to_wstring(i);
            if (CopyFileW(source.c_str(), name.c_str(), TRUE)) {
                recovery = name;
                File copy(CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr));
                return copy && FlushFileBuffers(copy.handle);
            }
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return false;
        }
    }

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

    bool publish(const std::wstring& destination, const Snapshot& prior) {
        Snapshot existing(destination);
        if (existing.status != prior.status || existing.bytes != prior.bytes) return false;
        DWORD flags = MOVEFILE_WRITE_THROUGH;
        if (prior.status != Status::Absent) flags |= MOVEFILE_REPLACE_EXISTING;
        if (!MoveFileExW(path.c_str(), destination.c_str(), flags)) return false;
        path.clear();
        recovery.clear(); // The original has now been replaced. Its archive must remain.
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
    seedBoth = false;
    pendingBackup.clear();
    lastAttempt = -1;
    retryAfter = 0;
    game.restored = false;
    Snapshot main(directory + L"\\career.sav");
    Snapshot backup(directory + L"\\career.bak");
    const bool readError = main.status == Status::Denied || backup.status == Status::Denied;
    observed[0] = main.valid() ? main.bytes : std::string{};
    observed[1] = backup.valid() ? backup.bytes : std::string{};
    preserveBrokenSlot = !main.valid() && !backup.valid() &&
        (readError || main.status == Status::Invalid || backup.status == Status::Invalid);
    if (main.valid()) {
        game.restore(main.bytes);
        if (!backup.valid()) game.configDirty = true;
    } else if (backup.valid()) {
        game.restore(backup.bytes);
        game.restored = true;
        game.configDirty = true; // Repair from the backup without rotating a corrupt primary.
    }
    hasCareer = game.career.has;
    game.saveFailed = preserveBrokenSlot || readError;
    if (!game.hasHardwareRT && game.prefs.quality == 3) game.prefs.quality = 2;
}

bool Journal::commit(const Game& game) {
    if (!lock || (preserveBrokenSlot && !seedBoth)) return false;
    const auto primary = directory + L"\\career.sav";
    const auto backup = directory + L"\\career.bak";
    const auto bytes = game.serialize();

    Snapshot current(primary);
    Snapshot previous(backup);
    if (!current.matches(observed[0]) || !previous.matches(observed[1])) return false;
    if (!seedBoth && !current.valid() && !previous.valid() &&
        (current.status == Status::Invalid || previous.status == Status::Invalid)) return false;

    // Restart replaces both careers. A repair keeps its surviving backup. If a
    // previous publish succeeded but verification failed, finish that rotation.
    const bool replace = !current.valid() || current.bytes != bytes;
    std::string safe = bytes;
    if (!seedBoth) {
        if (replace && current.valid()) safe = current.bytes;
        else if (!pendingBackup.empty()) safe = pendingBackup;
        else if (previous.valid()) safe = previous.bytes;
    }
    const bool rotate = !previous.valid() || previous.bytes != safe;
    Staged candidate, fallback;
    if (replace && !candidate.prepare(primary, bytes)) return false;
    if (rotate && !fallback.prepare(backup, safe)) return false;
    if (current.status == Status::Invalid && !candidate.archive(primary)) return false;
    if (previous.status == Status::Invalid && !fallback.archive(backup)) return false;
    if (replace) {
        if (!candidate.publish(primary, current)) return false;
        observed[0] = bytes;
        pendingBackup = safe;
        if (!Snapshot(primary).matches(bytes)) return false;
    }
    if (rotate) {
        if (!fallback.publish(backup, previous)) return false;
        observed[1] = safe;
        if (!Snapshot(backup).matches(safe)) return false;
    }
    pendingBackup.clear();
    preserveBrokenSlot = seedBoth = false;
    hasCareer = game.career.has;
    return true;
}

void Journal::flush(Game& game, bool quitting) {
    if (!game.careerDirty && !game.configDirty) return;
    if (!quitting && game.saveVersion == lastAttempt && game.global < retryAfter) return;
    if (game.careerDirty && game.career.has && (!hasCareer || game.page == Page::Opening))
        seedBoth = true; // Retain intent across failed writes and leaving the opening scene.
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
