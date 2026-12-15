#ifndef OMR_SAVE_STANDALONE
#include "RoundSession.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#else
#include "RoundSavePolicy.h"
#include "RoundGame.h"
#endif

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#ifdef _WIN32
#ifdef OMR_SAVE_STANDALONE
#define NOMINMAX
#include <windows.h>
#else
#include "Windows/WindowsHWrapper.h"
#endif
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace round_save {
namespace {
namespace fs = std::filesystem;
constexpr std::uint32_t Magic = 0x31524d4f;
constexpr std::uint64_t MaxSequence = 1000000000000ull;

// Preserve the original desktop envelope: magic, CRC-32, generation, game payload.
std::uint32_t checksum(const std::string& bytes) {
    std::uint32_t crc = 0xffffffffu;
    for (size_t i = 8; i < bytes.size(); ++i) {
        crc ^= static_cast<unsigned char>(bytes[i]);
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xedb88320u);
    }
    return ~crc;
}

std::string encode(const siraj::Game& game, std::uint64_t sequence) {
    std::string bytes(16, '\0');
    bytes += game.serialize();
    std::memcpy(bytes.data(), &Magic, 4);
    std::memcpy(bytes.data()+8, &sequence, 8);
    const auto crc = checksum(bytes);
    std::memcpy(bytes.data()+4, &crc, 4);
    return bytes;
}

enum class Status { Missing, Denied, Broken, Valid };
struct Snapshot {
    Status status = Status::Denied;
    std::string bytes;
    std::uint64_t sequence = 0;
    siraj::Preferences prefs;
    siraj::Career career;

    explicit Snapshot(const fs::path& path) {
        std::error_code error;
        auto type = fs::symlink_status(path, error).type();
        if (type == fs::file_type::not_found && (!error || error == std::errc::no_such_file_or_directory)) {
            status = Status::Missing;
            return;
        }
        if (error || type != fs::file_type::regular) return;
#ifdef _WIN32
        std::FILE* file = nullptr;
        if (_wfopen_s(&file, path.c_str(), L"rb") != 0) return;
#else
        auto* file = std::fopen(path.c_str(), "rb");
        if (!file) return;
#endif
        bytes.resize(4097);
        size_t count = std::fread(bytes.data(), 1, bytes.size(), file);
        bool failed = std::ferror(file) != 0;
        if (std::fclose(file) != 0 || failed) return;
        bytes.resize(count);
        status = Status::Broken;
        if (count < 24 || count > 4096) return;
        std::uint32_t magic, crc;
        std::uint64_t generation;
        std::memcpy(&magic, bytes.data(), 4);
        std::memcpy(&crc, bytes.data()+4, 4);
        std::memcpy(&generation, bytes.data()+8, 8);
        if (magic != Magic || !generation || generation > MaxSequence || checksum(bytes) != crc) return;
        siraj::Game decoded;
        if (!decoded.restore(bytes.substr(16))) return;
        prefs = decoded.prefs;
        career = decoded.career;
        sequence = generation;
        status = Status::Valid;
    }
};

struct Pair {
    fs::path paths[2];
    Snapshot slots[2];
    int newest;
    bool denied, broken, conflict;

    explicit Pair(const NativePath& prefix)
        : paths{fs::path(prefix) += "_A.sav", fs::path(prefix) += "_B.sav"},
          slots{Snapshot(paths[0]), Snapshot(paths[1])} {
        const auto& a = slots[0];
        const auto& b = slots[1];
        newest = b.sequence > a.sequence ? 1 : a.sequence ? 0 : -1;
        denied = a.status == Status::Denied || b.status == Status::Denied;
        broken = a.status == Status::Broken || b.status == Status::Broken;
        conflict = a.sequence && a.sequence == b.sequence && a.bytes != b.bytes;
    }
};

// Serialize the read/check/replace operation across running desktop sessions.
// A stale lock file is harmless. The OS releases the lock on process exit.
struct WriterLock {
#ifdef _WIN32
    HANDLE handle;
    explicit WriterLock(const fs::path& path)
        : handle(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                             OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)) {}
    bool held() const { return handle != INVALID_HANDLE_VALUE; }
    ~WriterLock() { if (held()) CloseHandle(handle); }
#else
    int fd;
    explicit WriterLock(const fs::path& path)
        : fd(open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600)) {
        if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0) { close(fd); fd = -1; }
    }
    bool held() const { return fd >= 0; }
    ~WriterLock() { if (held()) close(fd); }
#endif
};

#ifndef _WIN32
bool flushDescriptor(int fd) {
#ifdef F_FULLFSYNC
    if (fcntl(fd, F_FULLFSYNC) == 0) return true;
#endif
    return fsync(fd) == 0;
}
bool flushDirectory(const fs::path& path) {
    int fd = open(path.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = flushDescriptor(fd);
    return close(fd) == 0 && ok;
}
#endif

bool stage(const fs::path& path, const std::string& bytes) {
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_WRITE_THROUGH, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    ::DWORD count = 0;
    bool ok = WriteFile(file, bytes.data(), static_cast<::DWORD>(bytes.size()), &count, nullptr)
           && count == bytes.size() && FlushFileBuffers(file);
    ok = CloseHandle(file) && ok;
#else
    int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    bool ok = write(fd, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size()) && flushDescriptor(fd);
    ok = close(fd) == 0 && ok;
#endif
    if (!ok) { std::error_code error; fs::remove(path, error); }
    return ok;
}

// Never truncate a live slot. Flush and decode a sibling file before replacing it.
// A damaged record gets its own non-overwriting recovery link before it leaves A/B.
bool publish(const fs::path& path, const Snapshot& prior, const std::string& bytes) {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    auto temp = path;
    temp += ".stage." + suffix;
    if (!stage(temp, bytes)) return false;
    std::error_code error;
    Snapshot candidate(temp);
    Snapshot existing(path);
    bool ok = candidate.status == Status::Valid && candidate.bytes == bytes
           && existing.status == prior.status && existing.bytes == prior.bytes;
    if (ok && prior.status == Status::Broken) {
        auto recovery = path;
        recovery += ".damaged." + suffix;
        fs::create_hard_link(path, recovery, error);
        ok = !error;
#ifndef _WIN32
        if (ok) ok = flushDirectory(path);
#endif
    }
#ifdef _WIN32
    if (ok) ok = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    if (ok) ok = std::rename(temp.c_str(), path.c_str()) == 0;
#endif
    if (!ok) fs::remove(temp, error);
    return ok;
}
}

void Journal::load(siraj::Game& game, const NativePath& slotPrefix) {
    *this = Journal{};
    prefix = slotPrefix;
    if (prefix.empty()) { game.saveFailed = true; return; }
    Pair pair(prefix);
    lastSlot = pair.newest;
    if (lastSlot >= 0) {
        const auto& saved = pair.slots[lastSlot];
        current = saved.bytes;
        sequence = saved.sequence;
        game.prefs = saved.prefs;
        game.career = saved.career;
    }
    protectedPair = lastSlot < 0 && (pair.broken || pair.denied);
    game.saveFailed = protectedPair || pair.denied || pair.conflict;
    game.restored = lastSlot >= 0 && pair.broken;
}

bool Journal::commit(const siraj::Game& game) {
    if (prefix.empty()) return false;
    const bool starting = game.careerDirty && game.career.has;
    if (protectedPair && !starting) return false;
    std::error_code error;
    fs::create_directories(fs::path(prefix).parent_path(), error);
    if (error) return false;
    WriterLock guard(fs::path(prefix) += ".lock");
    if (!guard.held()) return false;
    Pair pair(prefix);
    if (pair.denied || pair.conflict) return false;

    // An earlier replace can have succeeded even when its verification read failed.
    // Never supersede a save made by another session or a newly readable career.
    if (pair.newest >= 0) {
        const auto& newest = pair.slots[pair.newest];
        if (newest.bytes != current && newest.bytes != pending) return false;
#ifndef _WIN32
        if (newest.bytes == pending && !flushDirectory(pair.paths[pair.newest])) return false;
#endif
        lastSlot = pair.newest;
        sequence = newest.sequence;
        current = newest.bytes;
        if (current == pending) {
            pending.clear();
            protectedPair = false;
            if (current == encode(game, sequence)) {
                // A retry verified the exact pending write. Keep the previous
                // generation unless a second initial copy still needs to land.
                if (!seedBoth && pair.slots[1 - lastSlot].status == Status::Valid) return true;
                seedBoth = false;
            }
        }
        if (starting && !newest.career.has) seedBoth = true;
    } else {
        if (lastSlot >= 0 || (pair.broken && !starting)) return false;
        seedBoth = true;
    }
    const int copies = seedBoth ? 2 : 1;
    if (sequence > MaxSequence - copies) return false;
    for (int i = 0; i < copies; ++i) {
        int target = lastSlot >= 0 ? 1 - lastSlot : pair.slots[0].status == Status::Broken ? 1 : 0;
        const auto& path = pair.paths[target];
        const auto bytes = encode(game, sequence + 1);
        if (!publish(path, pair.slots[target], bytes)) return false;
        pending = bytes;
#ifndef _WIN32
        // File flush alone does not make the rename durable. Finish one complete
        // generation before the old good slot can become a rotation target.
        if (!flushDirectory(path)) return false;
#endif
        Snapshot verified(path);
        if (verified.status != Status::Valid || verified.bytes != pending) return false;
        lastSlot = target;
        sequence = verified.sequence;
        current = verified.bytes;
        pending.clear();
        seedBoth = protectedPair = false;
    }
    return true;
}

Result Journal::flush(siraj::Game& game, double now, bool quitting) {
    if (!game.careerDirty && !game.configDirty) return Result::Skipped;
    if (!quitting && game.saveVersion == lastAttempt && now < retryAfter) return Result::Skipped;
    if (game.saveVersion != lastAttempt && game.careerDirty && game.career.has && game.page == siraj::Page::Opening)
        seedBoth = true;
    lastAttempt = game.saveVersion;
    retryAfter = now + 4.0;
    if (!commit(game)) {
        game.saveFailed = true;
        game.savedTime = 0;
        return Result::Failed;
    }
    if (game.saveFailed || game.careerDirty) game.savedTime = 1.8f;
    game.careerDirty = game.configDirty = game.saveFailed = game.restored = false;
    return Result::Saved;
}
}

#ifndef OMR_SAVE_STANDALONE
void FRoundSession::Load() {
    if (IsCheck && !Scenario.StartsWith(TEXT("Save"))) return;
    // Same filenames as UE's generic desktop SaveGameSystem, including isolated QA slots.
    const FString Base = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (IsCheck ? TEXT("OMR_Validation") : TEXT("Tideway"));
    const FString Absolute = IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Base);
#ifdef _WIN32
    Saves.load(Story, TCHAR_TO_WCHAR(*Absolute));
#else
    Saves.load(Story, TCHAR_TO_UTF8(*Absolute));
#endif
    UE_LOG(LogTideway, Display, TEXT("Loaded slot %d sequence %llu recovered %d"), Saves.lastSlot,
           static_cast<unsigned long long>(Saves.sequence), Story.restored ? 1 : 0);
    if (Story.saveFailed) UE_LOG(LogTideway, Warning, TEXT("Career save unavailable. Existing records protected."));
}

void FRoundSession::Save(bool Quitting) {
    if (!Story.configDirty && !Story.careerDirty) return;
    if (IsCheck && !Scenario.StartsWith(TEXT("Save"))) { Story.configDirty = Story.careerDirty = false; return; }
    auto Result = Saves.flush(Story, FPlatformTime::Seconds(), Quitting);
    if (Result == round_save::Result::Saved) {
        UE_LOG(LogTideway, Log, TEXT("Committed slot %d sequence %llu"), Saves.lastSlot, static_cast<unsigned long long>(Saves.sequence));
    } else if (Result == round_save::Result::Failed) {
        UE_LOG(LogTideway, Warning, TEXT("Career save deferred. Previous records retained."));
    }
}
#endif
