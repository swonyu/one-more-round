// Compile with RoundSave.cpp and Shared/RoundGame.cpp, OMR_SAVE_STANDALONE,
// and dead-code elimination. Pass a nonexistent scratch directory.
#include "RoundSavePolicy.h"
#include "RoundGame.h"
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace {
namespace fs = std::filesystem;
using round_save::Journal;
using round_save::Result;
using siraj::Game;

void require(bool passed, const char* note) {
    if (!passed) { std::fprintf(stderr, "Save failure: %s\n", note); std::exit(1); }
}
void put(const fs::path& file, const std::string& data) {
    std::ofstream out(file, std::ios::binary);
    out.write(data.data(), data.size());
    out.close();
    require(out.good(), "fixture write");
}
std::string get(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    require(in.good(), "fixture read");
    return {std::istreambuf_iterator<char>(in), {}};
}
bool archived(const fs::path& file, const std::string& bytes) {
    for (const auto& item : fs::directory_iterator(file.parent_path())) {
        if (item.path().string().find(file.string() + ".damaged.") == 0 && get(item.path()) == bytes)
            return true;
    }
    return false;
}
struct Session {
    Game game;
    Journal journal;
    fs::path prefix, a, b, lock;
    explicit Session(const fs::path& base)
        : prefix(base), a(base.string()+"_A.sav"), b(base.string()+"_B.sav"), lock(base.string()+".lock") {}
    void load() { journal.load(game, prefix.native()); }
    void options() { game.prefs.hud ^= 1; game.configDirty = true; ++game.saveVersion; }
    void start() {
        game.page = siraj::Page::Opening;
        game.career = {}; game.career.has = true;
        game.careerDirty = true; ++game.saveVersion;
    }
    Result save(double when = 0, bool quit = false) { return journal.flush(game, when, quit); }
};
void ordinary(const fs::path& root) {
    Session s(root / "first");
    s.load();
    require(!s.game.saveFailed && s.save() == Result::Skipped && !fs::exists(s.a), "idle first run");
    s.options();
    require(s.save() == Result::Saved && s.journal.sequence == 2, "first settings");
    s.start();
    require(s.save() == Result::Saved && s.journal.sequence == 4, "new career after options");
    require(get(s.a).substr(16) == s.game.serialize() && get(s.b).substr(16) == s.game.serialize(), "both backups contain career");
    Session partial(root / "interrupted");
    put(partial.a, get(s.a));
    put(partial.b.string()+".stage.test", get(s.b).substr(0, 30));
    partial.load();
    require(partial.journal.sequence == 3 && partial.game.career.has, "restart between initial copies");
    partial.options();
    require(partial.save() == Result::Saved && partial.journal.sequence == 4 && get(partial.a) == get(s.a),
            "replacement after interrupted first save retained the only valid copy");
    const auto backup = get(s.b);
    s.game.page = siraj::Page::Gym;
    s.game.career.cash = 97;
    s.game.careerDirty = true; ++s.game.saveVersion;
    require(s.save() == Result::Saved && s.journal.sequence == 5 && get(s.b) == backup, "alternate copies");
    Session other(s.prefix);
    other.load();
    require(other.game.career.cash == 97 && other.game.prefs.hud == 1, "newest on restart");
    other.options();
    require(other.save() == Result::Saved && other.journal.sequence == 6, "concurrent advance");
    const auto latest = get(s.b);
    s.options();
    require(s.save() == Result::Failed && s.game.configDirty && get(s.b) == latest, "stale writer prevented");
    other.start();
    require(other.save() == Result::Saved && other.journal.sequence == 8 && get(s.a).substr(16) == get(s.b).substr(16),
            "confirmed restart replaces both old generations");
}
void broken(const fs::path& root) {
    Session s(root / "broken");
    const std::string big(8000, 'x');
    put(s.a, "bad"); put(s.b, big);
    s.load(); s.options();
    require(s.game.saveFailed && !s.game.restored && s.save() == Result::Failed, "protected damaged pair");
    require(s.save(1, true) == Result::Failed && get(s.a) == "bad" && get(s.b) == big, "options on quit kept both files");
    s.start();
    require(s.save(1) == Result::Saved && !s.game.saveFailed && !s.game.configDirty && !s.game.careerDirty, "explicit start recovers");
    require(archived(s.a, "bad") && archived(s.b, big), "damaged bytes retained");
    require(get(s.a).substr(16) == s.game.serialize() && get(s.b).substr(16) == s.game.serialize(), "redundancy restored");
    put(s.a, "interrupted");
    put(s.b.string()+".stage.leftover", "partial");
    Session recovered(s.prefix);
    recovered.load();
    require(recovered.game.restored && recovered.game.career.has && !recovered.game.saveFailed, "surviving backup selected");
    auto prior = get(s.b);
    recovered.options();
    require(recovered.save() == Result::Saved && get(s.b) == prior && archived(s.a, "interrupted"), "repair preserves surviving copy");
    Session only(root / "single");
    put(only.a, "");
    only.load(); only.options();
    require(only.save() == Result::Failed && get(only.a).empty() && !fs::exists(only.b), "single damaged file protected");
}
void retry(const fs::path& root) {
    Session s(root / "retry");
    s.load(); s.start();
    fs::create_directory(s.lock);
    require(s.save() == Result::Failed && s.game.careerDirty && s.game.saveFailed && !s.game.savedTime, "write failure kept dirty flag");
    fs::remove(s.lock);
    require(s.save(3.9) == Result::Skipped && !fs::exists(s.a), "write backoff");
    require(s.save(4.1) == Result::Saved && !s.game.saveFailed && s.game.savedTime > 0, "timed retry");
    s.options();
    auto backup = get(s.b);
    fs::rename(s.b, s.b.string()+".hold");
    fs::create_directory(s.b);
    require(s.save(5) == Result::Failed && s.game.configDirty, "unreadable slot denied");
    fs::remove(s.b);
    fs::rename(s.b.string()+".hold", s.b);
    require(s.save(5.1, true) == Result::Saved && get(s.b) == backup, "forced retry retained good slot");
    Session hidden(root / "hidden");
    fs::create_directory(hidden.a); fs::create_directory(hidden.b);
    hidden.load(); hidden.options();
    require(hidden.save() == Result::Failed && hidden.game.saveFailed, "unreadable pair");
    hidden.start();
    require(hidden.save(1) == Result::Failed && fs::is_directory(hidden.a) && fs::is_directory(hidden.b), "denied paths never replaced");
    fs::remove(hidden.a); fs::remove(hidden.b);
    put(hidden.a, backup);
    require(hidden.save(2, true) == Result::Failed && get(hidden.a) == backup && !fs::exists(hidden.b), "newly readable career retained");
    Session oneDenied(root / "oneDenied");
    put(oneDenied.b, backup);
    fs::create_directory(oneDenied.a);
    oneDenied.load();
    require(oneDenied.game.career.has && oneDenied.game.saveFailed, "intact career still available on partial read failure");
    oneDenied.options();
    require(oneDenied.save() == Result::Failed && get(oneDenied.b) == backup, "unknown generation blocked");
    fs::remove(oneDenied.a);
    require(oneDenied.save(5) == Result::Saved && get(oneDenied.b) == backup, "save resumes after temporary denial");
}
void legacy(const fs::path& root) {
    // Precomputed original CRC-32 envelope. The payload has its own independent checksum.
    const std::string payload = "OMR6 1 64 82 2 1 1 1 0 0 0 1 0 1 0 0 32 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0#4240148778\n";
    std::string bytes("OMR1\x00\x82\x78\xe6\x11\x00\x00\x00\x00\x00\x00\x00", 16);
    bytes += payload;
    Session s(root / "legacy");
    put(s.a, bytes);
    bytes[8] ^= 1;
    put(s.b, bytes);
    s.load();
    require(s.journal.sequence == 17 && s.game.career.has && s.game.restored && s.game.serialize() == payload, "legacy envelope and sequence CRC");
    auto valid = get(s.a);
    s.game.career.cash = 100000;
    s.game.careerDirty = true;
    require(s.save() == Result::Failed && get(s.a) == valid && get(s.b) == bytes, "invalid new payload rejected before rotation");
    Session limit(root / "limit");
    const std::uint64_t maximum = 1000000000000ull;
    const std::uint32_t crc = 0xa0fc49c9;
    std::memcpy(bytes.data()+4, &crc, 4);
    std::memcpy(bytes.data()+8, &maximum, 8);
    put(limit.b, bytes);
    limit.load(); limit.options();
    require(limit.journal.sequence == maximum && limit.save() == Result::Failed && get(limit.b) == bytes && !fs::exists(limit.a), "sequence cannot wrap");
}
}
int main(int argc, char** argv) {
    require(argc == 2 && fs::create_directory(argv[1]), "pass one new scratch directory");
    fs::path root(argv[1]);
    ordinary(root); broken(root); retry(root); legacy(root);
    std::puts("Save policy passed: first run, A/B rotation, conflicts, recovery, retries, legacy CRC and sequence limit.");
}
