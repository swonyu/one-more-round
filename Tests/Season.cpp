// Link Shared/*.cpp and Private/RoundSave.cpp with OMR_SAVE_STANDALONE.
// Arguments are Content/Runtime and a new, nonexistent scratch directory.
// This drives the shared input boundary. It never opens a platform save path.
#include "RoundGame.h"
#include "RoundSavePolicy.h"
#include "Press.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string_view>

namespace {
using namespace siraj;
namespace fs = std::filesystem;
using round_save::Journal;
using round_save::Result;
static_assert(nights == 6 && rent == 340, "Revisit the season scenarios if the economy changes");

void check(bool pass, const char* message) {
    if (!pass) {
        std::fprintf(stderr, "Season failed: %s\n", message);
        std::exit(1);
    }
}

struct Assets {
    MotionLibrary captures;
    Press print;
    explicit Assets(const fs::path& runtime) {
        std::ifstream motion(runtime / "Motion.bin", std::ios::binary);
        std::vector<unsigned char> bytes(std::istreambuf_iterator<char>{motion}, {});
        check(captures.load(bytes.data(), bytes.size()) && captures.clips[4].samples, "motion capture unavailable");
        std::ifstream font(runtime / "Press.bin", std::ios::binary);
        check(bool(font.read(reinterpret_cast<char*>(&print.fonts), sizeof print.fonts)), "font load");
    }
};

// Fixed historical payloads with independent CRC-32 values. Each represents
// two completed nights and one finished class on the morning of day three.
void migration() {
    const std::string former[] = {
        "OMR4 0 39 62 1 1 0 1 0 1 1 0 1 0 2 103 1 6 3 0 3 3 0 1 1 1 3 4 24 2 1 16 9 0#982384262\n",
        "OMR5 0 39 62 1 1 0 1 0 1 1 0 2 1 0 2 103 1 6 3 0 3 3 0 1 1 1 3 4 24 2 1 16 9 0#2341645556\n"
    };
    const std::string current = "OMR6 0 39 62 1 1 0 1 0 1 1 0 2 1 0 2 103 1 6 3 0 3 3 0 1 1 1 3 4 24 2 1 16 9 0 ";
    const std::string expected[] = {
        "OMR6 0 39 62 1 1 0 1 0 1 1 0 0 1 0 2 103 1 6 3 0 3 3 0 1 1 1 3 4 24 2 1 16 9 0 0 0 0 0#4091131862\n",
        current + "0 0 0 0#3263959838\n"
    };
    for (int i=0; i<2; ++i) {
        Game g;
        check(g.restore(former[i]) && g.serialize() == expected[i], "legacy conversion changed fields");
        Controls enter;
        enter.held = enter.pressed = Accept;
        g.advance(2.0 * Game::step, enter);
        check(g.page == Page::Gym && g.day() == 2 && g.career.taughtToday(0), "legacy continue");
        auto damaged = former[i];
        damaged[9] ^= 1;
        for (const auto& bad : {damaged, former[i].substr(0, 42), expected[i] + "garbage",
                                current+"0 0 8 4000#3537711046\n", current+"2 2 0 0#802378071\n",
                                current+"0 0 1 0#3276699945\n", current+"0 0 0 0 7#1008676831\n"}) {
            check(!g.restore(bad) && g.serialize() == expected[i], "bad restore accepted or modified career");
        }
    }
    std::puts("OMR4 + OMR5 to OMR6: continue, checksum, truncation, extra fields and invalid street history passed");
}

struct Season {
    Assets& assets;
    const fs::path slot;
    const bool pad, paid, finalVictory;
    Game game;
    Journal journal;
    uint32_t last = 0;
    int frames = 0, saves = 0, receipts = 0, rounds = 0, remembered = 0;

    Season(Assets& data, const fs::path& root, int scenario)
        : assets(data), slot(root / ("career-" + std::to_string(scenario))),
          pad(scenario & 4), paid(scenario & 2), finalVictory(scenario & 1) {
        game.captures = assets.captures;
        journal.load(game, slot.native());
        check(!game.saveFailed && !game.career.has && !journal.sequence, "scratch slot already occupied");
    }

    void frame(uint32_t held=0, float x=0, float y=0) {
        Controls c;
        if (!pad && (held & (Cover | Dash))) held |= Cover | Dash;
        c.held = held;
        c.pressed = held & ~last;
        last = held;
        c.axisX = x;
        c.axisY = y;
        c.pad = pad && (c.pressed || x || y);
        c.playStation = c.pad;
        game.advance(2.0 * Game::step, c);
        game.cues.clear();
        ++frames;
        if (game.careerDirty || game.configDirty) {
            check(journal.flush(game, frames/60.0, false) == Result::Saved && !game.saveFailed, "checkpoint rejected");
            ++saves;
        }
    }
    void tap(uint32_t button) { frame(button); frame(); }
    void expect(Page where, const char* label) const {
        if (game.page != where)
            std::fprintf(stderr, "day=%d frame=%d page=%d expected=%d\n",
                         game.day()+1, frames, int(game.page), int(where));
        check(game.page == where, label);
    }
    void dialogue() {
        const Page shot = game.page;
        check(shot == Page::Opening || shot == Page::Morning, "dialogue expected");
        const int day = game.day();
        if (shot == Page::Morning) {
            check(game.speaker() == game.morningCast() &&
                  std::string_view(game.subtitle()) == season[day].line, "morning cast or line");
        }
        if (pad && (shot == Page::Opening || day%2)) {
            tap(ReturnTo);
        } else {
            tap(LightHit);
            check(game.holdDialogue, "dialogue hold");
            for (int i=0; i<800; ++i) frame();
            check(game.page == shot && game.story == 0, "held shot advanced");
            tap(Accept);
            check(game.page == shot && game.story == 1, "single line advance");
            if (shot == Page::Morning)
                check(game.speaker() == 0 && std::string_view(game.subtitle()) == season[day].response, "Mori response");
            tap(LightHit);
            check(!game.holdDialogue, "resume auto");
            for (int i=0; i<1500 && game.page == shot; ++i) frame();
        }
        expect(shot == Page::Opening ? Page::Morning : Page::Gym, "dialogue exit");
    }

    void station(int index, Page destination) {
        expect(Page::Gym, "station start");
        tap(Quick1 << index);
        for (int i=0; i<900 && game.page == Page::Gym && game.waypoint >= 0; ++i) frame();
        expect(destination, "station arrival");
        check(game.nearby == index, "wrong gym destination");
    }

    void lesson(int pupil, int topic) {
        station(pupil, Page::ClassSelect);
        if (!pupil) for (int i=0; i<topic; ++i) tap(South);
        const int before = game.career.cash, count = game.career.students;
        tap(Accept);
        expect(Page::Lesson, "start drill");
        const auto& d = game.drill;
        check(d.pupil == pupil && d.topic == (pupil ? pupil+2 : topic), "wrong drill");
        for (int i=0; i<1000 && game.page == Page::Lesson; ++i)
            frame(d.index < d.count && !d.taken && d.timer >= d.center()-.008f ? d.target() : 0);
        expect(Page::Grade, "lesson complete");
        check(d.precise == d.count && d.stars == 3 && game.career.students == count+1 &&
              game.career.taughtToday(pupil) && game.career.cash == before + d.fee, "drill marks and payment");
        tap(Accept);
        expect(Page::Gym, "return from grade");
    }

    void classroom(int day) {
        if (day < 3) lesson(0, day);
        if (!paid) return;
        if (day >= 3) lesson(1, 0);
        lesson(day == 1 ? 1 : 2, 0);
        check(game.career.classes() == 2, "two class limit");
        if (day != 0) return;
        station(1, Page::Gym);
        check(game.career.students == 2 && !game.career.taughtToday(1), "third class not blocked");
        station(3, Page::Desk);
        for (int i=0; i<3; ++i) tap(Accept);
        check(game.career.bought == 7 && game.career.cash == 4, "repair purchases");
        tap(ReturnTo);
    }

    void roadwork() {
        check(pad && game.street.near == Place::Lookout, "quay start location");
        tap(Use);
        expect(Page::Visit, "quay visit");
        tap(Accept);
        check(game.trainingRoute(), "start roadwork");
        for (int i=0; i<10000 && game.trainingRoute(); ++i) {
            check(game.street.marked && !game.street.assisted, "timed route assistance");
            V direction = unit(game.street.waypoint() - game.walking);
            frame(Dash, dot(direction, right(game.viewAngle)), dot(direction, fwd(game.viewAngle)));
        }
        check(!game.trainingRoute() && game.career.ran(game.day()) && game.career.bestRun > 0 &&
              game.street.earnedStamina, "roadwork reward");
        frame();
    }

    void reach(Place where) {
        for (int i=0; i<4500 && game.street.assisted; ++i) frame();
        check(!game.street.assisted && game.street.near == where, "walk to harbor stop");
        tap(Use);
    }
    void explore(int day) {
        tap(pad ? Straight : TabNext);
        expect(Page::District, "leave gym");
        if (pad) {
            tap(Straight);
            expect(Page::Chart, "open chart");
            check(game.selection == 1 && game.orderStop(1) == visits[day].place, "today's route");
            tap(LightHit);
        } else tap(Quick2);
        reach(visits[day].place);
        expect(Page::Visit, "arrival at visit");
        const bool claim = (day%2 == 0) == paid;
        const int cashBefore = game.career.cash;
        if (claim) tap(South);
        tap(Accept);
        check(game.career.visited(day) && game.career.helped(day) != claim &&
              game.career.cash == cashBefore + (claim ? 6 : 0), "street reward mismatch");
        const auto first = game.serialize();
        tap(Accept);
        expect(Page::District, "close reward");
        tap(Use);
        expect(Page::Visit, "revisit");
        tap(ReturnTo);
        check(game.serialize() == first, "revisit changed progress");
        if (pad && day == 3) roadwork();
        tap(Quick5);
        reach(game.venueStop());
        expect(Page::Card, "venue door");
    }
    // Read the displayed windup, guard and approach with a stick or D.
    // No calls to fight, impact, conclude, pay, or edits to game state.
    enum class Style { Patient, Pressure, Open };
    void box(Style style, int tick, int attempt) {
        const auto& me = game.bout.fighter[0];
        const auto& rival = game.bout.fighter[1];
        const float gap = len(rival.pos-me.pos);
        const bool danger = rival.attack() && rival.phase()>.14f && rival.phase()<.74f;
        uint32_t buttons = 0;
        bool approach = gap > 1.04f;
        if (style == Style::Patient && (me.thrown > 0 || game.bout.round > 1)) {
            approach = false;
            if (rival.attack() && !rival.contact
                && (contactPhases[rival.technique]-rival.phase())*rival.duration < .074f)
                buttons |= Cover;
        } else if (style == Style::Open) {
            if (tick%150 == 0) buttons |= LightHit;
            if (tick%380 > 300) buttons |= Cover;
        } else if (danger) {
            buttons |= Cover;
        } else if (!me.busy() && me.gas > 16 && gap < 1.5f) {
            constexpr uint32_t combo[] = {LightHit,Straight,Hook,LightHit,RoundKick,Straight};
            buttons |= me.focus >= 50 && me.gas >= 25 ? Finish : combo[(me.thrown+attempt)%6];
        }
        if (!pad && approach) buttons |= East;
        frame(buttons, pad && approach ? 1.f : 0.f);
        // Ren can abandon a learned idea for a counter or a different move.
        // Count the chosen technique only after the attack actually starts.
        if (rival.actor == 1 && rival.attack()) {
            if (rival.spotted == 1 && rival.technique == (rival.beat-1)%3) remembered |= 1;
            if (rival.spotted == 2 && (rival.technique == 1 || rival.technique == 2)) remembered |= 2;
            if (rival.spotted == 3 && rival.technique == 3) remembered |= 4;
        }
    }

    void bout(Style style, int attempt) {
        expect(Page::Ring, "ring entry");
        int previous = 0;
        bool warned = false;
        for (int i=0; i<24000 && game.page != Page::Verdict; ++i) {
            if (game.page == Page::Break) {
                check(game.bout.remaining == 0 && warned, "round ended early or missing ten-second warning");
                tap(Accept);
                warned = false;
            }
            expect(Page::Ring, "boxing");
            if (game.bout.round != previous) {
                ++rounds;
                ++previous;
                check(game.bout.round == previous && previous <= 3 && game.bout.remaining == 75,
                      "round count or duration");
            }
            warned |= game.bout.warned && game.bout.remaining <= 10;
            box(style, i, attempt);
        }
        frame();
        expect(Page::Verdict, "bout did not end");
        const auto& b = game.bout;
        check(b.winner == 0 || b.winner == 1, "missing winner");
        if (b.knockout) check(b.fighter[1-b.winner].hp == 0, "knockout without count");
        else check((b.winner ? b.opponentRounds : b.playerRounds) == 2 && b.remaining == 0, "judges' decision");
        if (style == Style::Patient) check(!b.knockout && b.round >= 2, "full timed rounds");
    }

    void fight(int day) {
        constexpr int foes[] = {4,5,6,7,8,1};
        check(game.foe() == foes[day] && game.career.night == day, "fight card order");
        const int startCash = game.career.cash, fees = game.career.feesToday;
        const int record = game.career.record, wins = game.career.wins, attempts = game.career.attempts;
        tap(Accept);
        expect(Page::Walkout, "walkout");
        const auto& c = game.career;
        const auto& b = game.bout;
        const auto& me = b.fighter[0];
        check(!game.outside && !game.exhibition && !b.practice && b.fighter[1].actor == foes[day],
              "wrong opponent or mode");
        check(me.focus == (paid ? 20 : 0) + (c.helped(day) ? 15 : 0) &&
              me.maxGas == 100 + 3*c.skill(1) + (paid ? 12 : 0) + (c.ran(day) ? 8 : 0), "bout rewards");
        if (day == nights-1)
            for (int topic=0; topic<3; ++topic)
                check(c.taught[topic] == 3 && b.echo[topic] == 3, "Ren did not carry the three lessons");
        if (day%2) tap(Accept);
        else for (int i=0; i<255 && game.page == Page::Walkout; ++i) frame();
        const bool competitive = day == nights-1 ? finalVictory : (paid || day == 0);
        int retry = 0;
        while (true) {
            Style style = competitive ? Style::Pressure : Style::Open;
            if (!day && !retry) style = paid ? Style::Patient : Style::Open;
            if (day == nights-1 && pad && finalVictory && !retry) style = Style::Patient;
            bout(style, retry);
            check(c.night == day && c.cash == startCash && c.record == record &&
                  c.attempts == attempts+retry+1, "verdict or retry paid early");
            if (!b.winner || !competitive) break;
            check(retry < 5, "rematch limit reached");
            ++retry;
            tap(Accept);
        }
        const bool won = b.winner == 0;
        check(won == competitive, "unexpected earned result");
        const int purse = won ? season[day].purse : season[day].purse/4;
        const int bonus = won ? (b.knockout ? 5 : 0) + (me.slips >= 3 ? 3 : 0) : 0;
        if (!won) tap(South);
        tap(Accept);
        expect(Page::Receipt, "collect");
        check(c.night == day+1 && c.completed == (day == nights-1) &&
              c.record == (record | (int(won)<<day)) && c.wins == wins+int(won), "result history");
        check(c.lastPay == purse && c.lastBonus == bonus && game.lastFee == fees &&
              c.cash == startCash+purse+bonus && !c.classMask && !c.feesToday, "receipt balance");
        assets.print.frame(game, 1600, 900);
        check(!assets.print.points.empty() && game.hotspots.size() == 1, "receipt layout");
        std::printf("  night=%d %s %s rounds=%d attempts=%d cash=%d classes=%d\n", day+1,
                    won ? "win" : "loss", b.knockout ? "KO" : "points", b.round, retry+1, c.cash, c.students);
    }

    void resume(int day) {
        const auto saved = game.serialize();
        Game fresh;
        fresh.captures = assets.captures;
        Journal disk;
        disk.load(fresh, slot.native());
        check(!fresh.saveFailed && !fresh.restored && disk.sequence == journal.sequence &&
              fresh.serialize() == saved, "cold reload differs from receipt");
        const bool done = day == nights-1;
        check(fresh.menu().front().name == (done ? "LAST CHAPTER" : "CONTINUE"), "title resume option");
        Controls enter;
        enter.pressed = enter.held = Accept;
        enter.pad = enter.playStation = pad;
        fresh.advance(2.0*Game::step, enter);
        check(fresh.page == (done ? Page::AfterBell : Page::Gym) && fresh.serialize() == saved,
              "resume destination or duplicate payment");
        ++receipts;
        tap(pad ? ReturnTo : Accept);
        expect(done ? Page::AfterBell : Page::Morning, "live settlement");
        if (!done) dialogue();
        check(game.serialize() == saved, "settlement changed paid record");
        if (pad) {
            game = std::move(fresh);
            journal = std::move(disk);
            frame();
        }
    }
    void recovery() const {
        // Corrupt only copies under a different prefix. A restart must select
        // the last valid checkpoint without awarding a second final purse.
        auto damaged = slot;
        damaged += "-damaged";
        std::string backup;
        for (int i=0; i<2; ++i) {
            const char* suffix = i ? "_B.sav" : "_A.sav";
            std::ifstream in(fs::path(slot) += suffix, std::ios::binary);
            std::string bytes(std::istreambuf_iterator<char>{in}, {});
            check(bytes.size() > 32, "missing journal generation");
            if (i == journal.lastSlot) bytes.resize(28);
            else backup = bytes.substr(16);
            std::ofstream out(fs::path(damaged) += suffix, std::ios::binary);
            out.write(bytes.data(), bytes.size());
            out.close();
            check(out.good(), "damaged copy fixture");
        }
        Game previous;
        Journal interrupted;
        interrupted.load(previous, damaged.native());
        check(previous.restored && !previous.saveFailed && previous.serialize() == backup &&
              previous.career.night == nights-1 && !previous.career.completed &&
              interrupted.sequence+1 == journal.sequence, "lost previous checkpoint after interrupted final write");
    }
    void run() {
        const char* ending = paid ? (finalVictory ? "The key stays here" : "The new champion")
                                  : (finalVictory ? "A belt and a borrowed room" : "Under the railway");
        std::printf("%s / %s\n", pad ? "pad" : "keyboard", ending);
        for (int i=0; i<3; ++i) tap(South);
        tap(Accept);
        expect(Page::Options, "options");
        tap(West);
        check(game.prefs.difficulty == 0, "story difficulty");
        tap(ReturnTo);
        for (int i=0; i<3; ++i) tap(North);
        tap(Accept);
        expect(Page::Opening, "new career");
        dialogue();
        dialogue();
        for (int day=0; day<nights; ++day) {
            expect(Page::Gym, "morning gym");
            check(game.day() == day && !game.career.classes() && !game.career.visited(day), "next morning");
            classroom(day);
            explore(day);
            fight(day);
            resume(day);
        }
        const auto& c = game.career;
        check(c.completed && c.paid() == paid && game.finalWin() == finalVictory &&
              game.ending() == std::string_view(ending), "wrong ending");
        check((c.favors | c.receipts) == 63 && !(c.favors & c.receipts) &&
              c.students == (paid ? 12 : 3) && c.runDays == (pad ? 8 : 0), "season totals");
        check(receipts == nights && remembered == 7, "resume count or missing Ren lesson");
        const auto finished = game.serialize();
        expect(Page::AfterBell, "last scene");
        check(game.hall.lastMorning == (paid?2:0)+(finalVictory?1:0) &&
              game.speaker() == -1 && game.story == 0 && game.inDialogue(), "final scene set");
        assets.print.frame(game, 1600, 900);
        check(game.hotspots.size() == 4, "ending playback controls");
        if (pad) {
            tap(ReturnTo);
        } else {
            tap(LightHit);
            for(int i=0;i<770;++i)frame();
            check(game.story==0 && game.holdDialogue, "end insert hold");
            tap(Accept);
            check(game.story==1 && game.speaker()==game.lastPartner(), "last student line");
            tap(PauseGame);
            expect(Page::Pause,"last scene pause");
            float frozen=game.sceneAge();
            for(int i=0;i<120;++i)frame();
            check(game.sceneAge()==frozen, "pause advanced final shot");
            tap(ReturnTo);
            expect(Page::AfterBell,"return to final shot");
            tap(Accept);
            check(game.story==2 && game.speaker()==0,"coach reply");
            tap(LightHit);
            for(int i=0;i<900 && game.page==Page::AfterBell;++i)frame();
        }
        expect(Page::Epilogue,"last scene exit");
        check(game.serialize()==finished,"epilogue duplicated final payout");
        assets.print.frame(game, 1600, 900);
        check(game.hotspots.size() == 3 && game.menu().back().name == "WALK THE HARBOR" && !assets.print.points.empty(), "epilogue controls");
        tap(Accept);
        expect(Page::Credits, "credits");
        tap(ReturnTo);
        tap(South);
        tap(Accept);
        expect(Page::Title, "main menu");
        const auto before = game.serialize();
        tap(South);
        tap(Accept);
        expect(Page::Overwrite, "overwrite protection");
        tap(Accept);
        expect(Page::Title, "keep saved career");
        check(game.serialize() == before, "cancelled overwrite modified career");
        recovery();
        std::printf("  verified %d receipts / %d rounds / %d saves / record=%d / Ren moves=%d\n",
                    receipts, rounds, saves, c.record, remembered);
    }
};
} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    check(argc == 3, "usage: Season Content/Runtime new-scratch-directory");
    Assets data(argv[1]);
    fs::path root(argv[2]);
    std::error_code error;
    check(fs::create_directory(root, error) && !error, "use a new scratch directory");
    migration();
    for (int i=0; i<8; ++i) Season(data, root, i).run();
    std::puts("Four endings on both input paths, 48 receipts reloaded");
}
