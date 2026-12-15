// Offline console regression for the native Windows player. No window,
// controller polling, device output or access to Journal::location().
#include "Input.h"
#include "Journal.h"
#include "PadFeel.h"
#include <array>
#include <cstdio>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

namespace {
using namespace roundpc;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// CreateDirectoryW must win the name. Never adopt an existing directory.
// The journal closes its own lock and stages. Leave unexpected files alone.
class TestSlot {
    std::set<std::string> written;
    bool open = false;

    static std::string read(File& file) {
        BY_HANDLE_FILE_INFORMATION info{};
        require(file && GetFileInformationByHandle(file.handle, &info) &&
                !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)),
                "Invalid checkpoint file");
        char data[2049];
        DWORD count = 0;
        require(ReadFile(file.handle, data, DWORD(sizeof data), &count, nullptr) &&
                count && count < sizeof data, "Unreadable checkpoint");
        return {data, count};
    }

    bool erase(const wchar_t* name) const {
        const auto path = directory + name;
        File file(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (!file) return GetLastError() == ERROR_FILE_NOT_FOUND;
        if (!written.count(read(file))) return false;
        file.close();
        return DeleteFileW(path.c_str()) != FALSE;
    }
public:
    std::wstring directory;

    TestSlot() {
        std::array<wchar_t,32768> temp{};
        DWORD size = GetTempPathW(DWORD(temp.size()), temp.data());
        require(size && size < temp.size(), "Cannot find a temporary directory");
        const auto prefix = std::wstring(temp.data(), size) + L"OneMoreRoundSeason-" +
                            std::to_wstring(GetCurrentProcessId()) + L"-" +
                            std::to_wstring(GetTickCount64()) + L"-";
        for (unsigned i = 0; i < 16; ++i) {
            directory = prefix + std::to_wstring(i);
            if (CreateDirectoryW(directory.c_str(), nullptr)) { open = true; return; }
            if (GetLastError() != ERROR_ALREADY_EXISTS) break;
        }
        throw std::runtime_error("Cannot create an isolated checkpoint folder");
    }
    TestSlot(const TestSlot&) = delete;
    TestSlot& operator=(const TestSlot&) = delete;
    ~TestSlot() { close(); }

    void remember(const std::string& bytes) { written.insert(bytes); }

    void verify(const std::string& expected) const {
        File main(CreateFileW((directory + L"\\career.sav").c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        require(read(main) == expected, "Primary checkpoint bytes differ from game state");
    }

    bool close() noexcept {
        if (!open) return true;
        open = false;
        try {
            const bool main = erase(L"\\career.sav");
            const bool backup = erase(L"\\career.bak");
            if (main && backup && RemoveDirectoryW(directory.c_str())) return true;
        } catch (...) {
            // An unreadable file is never removed.
        }
        std::fprintf(stderr, "Test folder retained at %ls\n", directory.c_str());
        return false;
    }
};

enum class Device { Keyboard, SimulatedPS };
const char* label(Device device) {
    return device == Device::Keyboard ? "keyboard" : "simulated-PS";
}

// The route uses virtual key names for both devices. On the controller pass
// only raw SDL-style buttons and axes enter the real Windows input adapter.
struct Driver {
    Device device;
    Input input;
    std::array<bool,256> keys{};
    tideway::pad_detail::Effects feedback;
    unsigned left = 0, right = 0, release = 0;

    explicit Driver(Device source) : device(source) {}
    bool ps() const { return device == Device::SimulatedPS; }
    void clear() { keys.fill(false); input.clear(); }
    void key(UINT code, bool down) {
        if (ps()) keys.at(code) = down;
        else input.key(code, down);
    }

    Controls sample(Page page, const Press& canvas) {
        if (!ps()) return input.sample(page, canvas, 1.f/60, nullptr);
        const bool fight = page == Page::Ring || page == Page::Lesson;
        const bool gym = page == Page::Gym || page == Page::District;
        const bool moving = gym || fight;
        std::array<bool,15> buttons{};
        std::array<int16_t,6> axes{};
        buttons[0] = keys[VK_RETURN] || keys[VK_SPACE] || keys['E'];
        buttons[1] = fight ? keys['L'] : keys[VK_ESCAPE];
        buttons[2] = keys['J'];
        buttons[3] = keys['K'];
        buttons[4] = keys['H'];
        buttons[6] = keys['P'] || (fight && keys[VK_ESCAPE]);
        buttons[9] = gym && keys[VK_LSHIFT];
        buttons[10] = gym ? keys['5'] : keys['I'];
        buttons[11] = gym ? keys['1'] : !moving && keys['W'];
        buttons[12] = gym ? keys['4'] : !moving && keys['S'];
        buttons[13] = gym ? keys['2'] : !moving && keys['A'];
        buttons[14] = gym ? keys['3'] : !moving && keys['D'];
        if (moving) {
            axes[0] = keys['D'] ? 32767 : keys['A'] ? -32768 : 0;
            axes[1] = keys['S'] ? 32767 : keys['W'] ? -32768 : 0;
        }
        axes[4] = !gym && (keys[VK_LSHIFT] || keys[VK_RSHIFT]) ? 32767 : 0;
        axes[5] = keys['U'] ? 32767 : 0;
        const auto raw = tideway::pad_detail::sample(
            [&](int i) { return buttons.at(i); }, [&](int i) { return axes.at(i); });
        const auto mapped = mapDualSense(raw);
        return input.sample(page, canvas, 1.f/60, &mapped, true);
    }

    void checkMappings(const Press& canvas) {
        auto press = [&](Page page, UINT code, uint32_t action) {
            key(code, true);
            const auto down = sample(page, canvas);
            const auto held = sample(page, canvas);
            key(code, false);
            const auto up = sample(page, canvas);
            require(down.pad == ps() && down.playStation == ps() &&
                    down.pressed == action && down.held == action, "Unexpected input mapping");
            require(!held.pressed && held.held == action && !up.pressed && !up.held,
                    "Input repeated or stuck on release");
        };
        press(Page::Title, VK_RETURN, Accept);
        press(Page::Title, VK_ESCAPE, ReturnTo);
        press(Page::Title, 'S', South);
        press(Page::Gym, 'E', Use);
        for (unsigned i = 0; i < 5; ++i) press(Page::Gym, '1' + i, Quick1 << i);
        press(Page::Lesson, 'A', West);
        press(Page::Lesson, 'D', East);
        press(Page::Lesson, 'W', North);
        press(Page::Lesson, 'S', South);
        press(Page::Ring, 'J', LightHit);
        press(Page::Ring, 'K', Straight);
        press(Page::Ring, 'I', Hook);
        press(Page::Ring, 'L', RoundKick);
        press(Page::Ring, 'U', Finish);
        press(Page::Ring, VK_SPACE, Slip);
        press(Page::Ring, VK_RSHIFT, ps() ? uint32_t(Cover) : Cover | Dash);
        press(Page::Ring, 'P', PauseGame);
        key('D', true);
        require(sample(Page::Ring, canvas).travel().x > .99f, "Ring movement mapping failed");
        clear();
        const auto empty = sample(Page::Ring, canvas);
        require(!empty.pressed && !empty.held && !len2(empty.travel()), "Input clear retained motion");
        clear();
    }

    void frame(const Game& game, unsigned steps) {
        require(game.padMode == ps() && game.playStation == ps(), "Device prompts changed");
        const auto request = resistance(game);
        if (!ps()) {
            require(!request.left && !request.right, "Keyboard requested trigger effects");
            return;
        }
        feedback.update(request.left, request.right, steps * 1000ull / 60,
            [&](const tideway::pad_detail::Packet& packet) {
                const bool l2 = request.left > 0, r2 = request.right > 0;
                require(packet[21] == (l2 ? 1 : 5) && packet[10] == (r2 ? 1 : 5) &&
                        packet[23] == tideway::pad_detail::force(request.left) &&
                        packet[12] == tideway::pad_detail::force(request.right),
                        "Synthetic trigger request and packet disagree");
                left += l2;
                right += r2;
                release += !l2 && !r2;
                return true;
            });
        if (game.page != Page::Ring && game.page != Page::Lesson)
            require(!request.left && !request.right && !feedback.active(), "Feedback outside play");
    }
};

struct Route {
    bool payRent, winFinal;
    unsigned branch, record;
    const char* ending;
};
constexpr Route routes[] = {
    {true,  false, 2, 31, "The new champion"},
    {false, false, 0,  0, "Under the railway"},
    {true,  true,  3, 63, "The key stays here"},
    {false, true,  1, 32, "A belt and a borrowed room"},
};
static_assert(nights == 6, "Review the route, purchases and expected win records for the new season");

struct Campaign {
    TestSlot slot; // Constructed first so cleanup follows journal destruction on failure.
    std::unique_ptr<Journal> journal;
    Game game;
    Press canvas;
    Driver driver;
    unsigned steps = 0, writes = 0, reloads = 0;

    explicit Campaign(Device device) : journal(std::make_unique<Journal>(slot.directory)), driver(device) {
        journal->load(game);
        require(!game.saveFailed && !game.career.has, "Test slot was not empty");
        canvas.viewport(1600, 900);
    }

    void advance() {
        game.advance(1./60, driver.sample(game.page, canvas));
        game.cues.clear();
        driver.frame(game, ++steps);
        if (!game.careerDirty && !game.configDirty) return;
        const auto expected = game.serialize();
        slot.remember(expected);
        journal->flush(game);
        require(!game.saveFailed && !game.careerDirty && !game.configDirty, "Checkpoint failed");
        slot.verify(expected);
        Game probe;
        require(probe.restore(expected), "Checkpoint failed game validation");
        ++writes;
    }

    void tap(UINT code) {
        driver.key(code, true);
        advance();
        driver.key(code, false);
        advance();
    }

    void walk(int station, Page destination) {
        require(game.page == Page::Gym, "Station route did not start in the gym");
        tap('1' + station);
        for (int frame = 0; frame < 900 && game.page == Page::Gym; ++frame) advance();
        require(game.page == destination, "Unable to reach station");
    }

    void drill(int station, int topic) {
        walk(station, Page::ClassSelect);
        if (station == 0) for (int i = 0; i < topic; ++i) tap('S');
        tap(VK_RETURN);
        require(game.page == Page::Lesson, "Lesson did not start");
        for (int n = 0; n < 1100 && game.page == Page::Lesson; ++n) {
            const auto& d = game.drill;
            if (d.index >= d.count || d.taken || d.timer < d.center() - .008f) {
                advance();
                continue;
            }
            switch (d.target()) {
                case West: tap('A'); break;
                case North: tap('W'); break;
                case South: tap('S'); break;
                case East: tap('D'); break;
                case Slip: tap(VK_SPACE); break;
                case Cover: tap(VK_RSHIFT); break;
                case RoundKick: tap('L'); break;
                case LightHit: tap('J'); break;
                case Straight: tap('K'); break;
                case Hook: tap('I'); break;
                default: throw std::runtime_error("Unrecognized drill cue");
            }
        }
        require(game.page == Page::Grade && game.drill.precise == game.drill.count,
                "Failed timed lesson");
        tap(VK_RETURN);
    }

    void reload() {
        const auto expected = game.serialize();
        slot.verify(expected);
        journal.reset();
        game = Game{};
        driver.clear();
        journal = std::make_unique<Journal>(slot.directory);
        journal->load(game);
        require(!game.saveFailed && !game.restored && game.serialize() == expected,
                "Cold reload missed the primary or changed checkpoint bytes");
        ++reloads;
        tap(VK_RETURN);
        require(game.page == (game.career.completed ? Page::AfterBell : Page::Gym),
                "Continue entered the wrong page");
    }

    void train(int day) {
        constexpr int lessons[nights][2] = {{0,1},{0,2},{1,2},{1,0},{0,2},{2,1}};
        for (int station : lessons[day]) drill(station, day % 3);
        if (day == 0) {
            walk(3, Page::Desk);
            for (int i = 0; i < 3; ++i) tap(VK_RETURN);
            require(game.career.bought == 7, "Desk purchases missing");
            tap(VK_ESCAPE);
        }
        if (day == 3) reload();
    }

    void fight(bool active, int retry) {
        UINT last = 0;
        for (int frame = 0; frame < 24000; ++frame) {
            if (game.page == Page::Break) { driver.clear(); tap(VK_RETURN); continue; }
            if (game.page != Page::Ring) break;
            if (active) {
                const auto& hero = game.bout.fighter[0];
                const auto& rival = game.bout.fighter[1];
                const float gap = len(hero.pos - rival.pos);
                if (last) { driver.key(last, false); last = 0; }
                driver.key('D', gap > 1.06f);
                driver.key(VK_LSHIFT, rival.attack() && rival.phase() > .14f && rival.phase() < .74f);
                if (!hero.busy() && hero.gas > 16 && gap < 1.50f &&
                    (!rival.attack() || rival.phase() < .18f || rival.phase() > .72f)) {
                    constexpr UINT buttons[] = {'J','K','I','J','L','K'};
                    last = hero.focus >= 50 ? 'U' : buttons[(hero.thrown + retry) % 6];
                    driver.key(last, true);
                }
            }
            advance();
        }
        driver.clear();
        require(game.page == Page::Verdict, "Bout failed to finish");
    }

    void night(bool win, bool final) {
        walk(4, Page::Card);
        tap(VK_RETURN);
        require(game.page == Page::Walkout, "Challenge did not reach walkout");
        tap(VK_RETURN);
        require(game.page == Page::Ring, "Walkout skip failed");
        for (int retry = 0; ; ++retry) {
            fight(win, retry);
            if (!(final && win && game.bout.winner == 1 && retry < 16)) break;
            tap(VK_RETURN);
            require(game.page == Page::Ring, "Rematch did not start");
        }
        require(game.bout.winner == (win ? 0 : 1), "Unexpected bout result");
        if (!win) tap('S');
        tap(VK_RETURN);
        require(game.page == Page::Receipt, "Missing bout receipt");
        tap(VK_RETURN);
    }

    unsigned run(const Route& route) {
        driver.checkMappings(canvas);
        if (route.payRent || route.winFinal) {
            for (int i = 0; i < 3; ++i) tap('S');
            tap(VK_RETURN);
            require(game.page == Page::Options, "Settings route failed");
            tap('A');
            require(game.prefs.difficulty == 0, "Story difficulty was not selected");
            tap(VK_ESCAPE);
            for (int i = 0; i < 3; ++i) tap('W');
        }
        tap(VK_RETURN);
        require(game.page == Page::Opening, "New career did not open");
        tap(VK_ESCAPE);
        for (int day = 0; day < nights; ++day) {
            require(game.page == Page::Morning, "Morning scene missing");
            tap(VK_ESCAPE);
            if (route.payRent) train(day);
            const bool final = day == nights - 1;
            night(final ? route.winFinal : route.payRent, final);
        }

        require(game.page == Page::AfterBell && game.career.completed, "Missing final morning");
        const unsigned branch = game.finishBranch();
        require(branch == route.branch && game.career.paid() == route.payRent &&
                game.finalWin() == route.winFinal && unsigned(game.career.record) == route.record &&
                std::string(game.ending()) == route.ending, "Wrong ending or six-night record");
        const auto recorded = game.serialize();
        for (int line = 0; line < 3; ++line) {
            require(game.page == Page::AfterBell && game.story == line &&
                    unsigned(game.finishBranch()) == branch, "Ending continuity failed");
            tap(VK_RETURN);
        }
        require(game.page == Page::Epilogue && game.serialize() == recorded, "Ending changed checkpoint");
        reload();
        require(unsigned(game.finishBranch()) == branch && game.story == 0, "Ending failed to resume");
        tap(VK_ESCAPE);
        require(game.page == Page::Epilogue, "Ending skip failed");
        tap(VK_RETURN);
        require(game.page == Page::Credits, "Credits did not open");
        tap(VK_ESCAPE);
        tap('S');
        tap(VK_RETURN);
        require(game.page == Page::Title, "Return to title failed");
        tap('S');
        tap(VK_RETURN);
        require(game.page == Page::Overwrite, "Overwrite confirmation missing");
        tap(VK_RETURN);
        require(game.page == Page::Title && game.career.completed && game.serialize() == recorded,
                "Cancel overwrite changed the completed career");
        require(writes && reloads == (route.payRent ? 2u : 1u), "Missing checkpoint coverage");
        slot.verify(recorded);
        journal.reset();
        require(slot.close(), "Isolated checkpoint cleanup failed");

        if (driver.ps()) {
            require(driver.left && driver.right && driver.release &&
                    !driver.feedback.active() && !driver.feedback.failed(), "Trigger coverage incomplete");
            std::printf("in-memory effects L2=%u R2=%u clear=%u\n",
                        driver.left, driver.right, driver.release);
        }
        std::printf("verified ending %s device=%s steps=%u writes=%u reloads=%u record=%u\n",
                    route.ending, label(driver.device), steps, writes, reloads, route.record);
        std::fflush(stdout);
        return branch;
    }
};
} // namespace

int main() {
    unsigned finishes = 0;
    try {
        for (Device device : {Device::Keyboard, Device::SimulatedPS}) {
            unsigned seen = 0;
            std::set<std::string> endings;
            for (const auto& route : routes) {
                std::printf("Running %s / %s\n", label(device), route.ending);
                std::fflush(stdout);
                const auto campaign = std::make_unique<Campaign>(device);
                const unsigned branch = campaign->run(route);
                require(branch < 4 && !(seen & (1u << branch)) && endings.insert(route.ending).second,
                        "Duplicate ending");
                seen |= 1u << branch;
                ++finishes;
            }
            require(seen == 15 && endings.size() == 4, "Device missed an ending");
        }
        require(finishes == 8, "Expected eight completed careers");
        std::printf("PASS %u careers across keyboard and simulated PS\n", finishes);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL after %u completed careers (%s)\n", finishes, error.what());
        return 1;
    }
}
