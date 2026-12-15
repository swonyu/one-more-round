// Offline Score check against the real opening cast and camera.
// Link Spatial.cpp, Cinematic.cpp, Story.cpp and AfterBell.cpp with dead stripping.
// An optional directory receives two 48 kHz stereo previews and their Foley stems.
#include "RoundGame.h"
#include "Spatial.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {
using namespace siraj;
using PCM = std::vector<int16_t>;
constexpr int rate = 48000, block = rate / 60;
int failures = 0;

void check(bool ok, const char* why) {
    if (!ok) { std::fprintf(stderr,"FAILED  %s\n",why); ++failures; }
}

// Two identical mixes, one without a published actor track. Subtraction
// removes the existing page turn, room and music without changing their levels.
struct Shot {
    Game g;
    Score score, room;
    PCM mix, stem;

    Shot(int line, bool large = false, bool native = false) {
        g.page = g.pauseHome = Page::Opening;
        g.story = line;
        g.worldLive = true;
        g.prefs.hud = large;
        g.faces[0].externalArms = g.faces[1].externalArms = native;
        g.cues.push_back({Sound::PageTurn,{},line ? .46f : 1.f,1.f,false});
    }

    void pose(float age) {
        g.age = g.frozenAge = age;
        g.sceneTime = 1.f + age;
        g.camera = g.shot();
        Pose actors[2];
        g.positionCast(actors[0],actors[1]);
        for (int i = 0; i < 2; ++i) {
            auto& track = g.faces[i];
            const auto& a = actors[i];
            track.visible = g.story == 2 || (i == 0 && g.story == 0);
            track.move = a.move;
            track.phase = a.t;
            track.time = a.time;
            // Position stand-ins only. The timings and camera come from the game.
            track.frame.origin = a.pos + up * 1.59f;
            track.frame.y = fwd(a.angle);
            for (int j = 0; j < 2; ++j) {
                track.joints.wrists[j] = a.pos + local({.05f,.26f,1.22f + j * .11f},a.angle);
                track.joints.knuckles[j] = a.pos + local({j ? .10f : -.10f,.82f,1.39f},a.angle);
            }
        }
    }
    void sync() {
        score.sync(g);
        const bool visible = g.faces[0].visible;
        g.faces[0].visible = false;
        room.sync(g);
        g.faces[0].visible = visible;
        g.cues.clear();
    }
    void listen() {
        const size_t start = mix.size();
        mix.resize(start + 2 * block);
        int16_t dry[2 * block];
        score.mix(mix.data() + start,block);
        room.mix(dry,block);
        for (int i = 0; i < 2 * block; ++i)
            stem.push_back(int16_t(std::clamp(int(mix[start+i])-dry[i],-32768,32767)));
    }
    void play(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            pose(i / 60.f);
            sync();
            listen();
        }
    }
    double level(double begin, double end) const {
        const size_t lo = size_t(begin * rate) * 2, hi = size_t(end * rate) * 2;
        if (hi > stem.size() || hi <= lo) std::abort();
        double sum = 0;
        for (size_t i = lo; i < hi; ++i) sum += double(stem[i]) * stem[i];
        return 20 * std::log10(std::max(1.e-9,std::sqrt(sum / (hi-lo)) / 32768.));
    }
};

void save(const std::string& path, const PCM& data) {
    std::ofstream file(path,std::ios::binary);
    auto le = [&](uint32_t n,int bytes) {
        for (int i=0; i<bytes; ++i) file.put(char((n >> (i*8)) & 255u));
    };
    file.write("RIFF",4); le(36 + 2 * data.size(),4); file.write("WAVEfmt ",8);
    le(16,4); le(1,2); le(2,2); le(rate,4); le(4 * rate,4); le(4,2); le(16,2);
    file.write("data",4); le(2 * data.size(),4);
    for (auto sample : data) le(uint16_t(sample),2);
    file.close();
    check(bool(file),"Could not save preview");
}

void opening(bool large, const std::string& folder) {
    Shot pull(0,large,large), pads(2,large,large);
    pull.g.holdDialogue = pads.g.holdDialogue = true;
    pull.play(6 * 60);
    pads.play(6 * 60);
    const double start = large ? 3.30 : 2.65;
    const double cotton = pull.level(start,start+.4);
    std::printf("%s  wrap %.2f dBFS\n",large ? "Large joints" : "Normal head",cotton);
    check(pull.level(0,start-.01) < -120 && cotton > -58 && cotton < -25,
          "Wrap missing, too early or too loud");
    check(pull.level(start+1.1,6) < -85,"Repeated pull while holding");
    check(pads.level(0,.11) < -120,"Early mitt before first cross");
    for (double contact : {.112,1.16,3.188,3.692,4.74}) {
        const double slap = pads.level(contact,contact+.1);
        std::printf("  contact %.3f s %.2f dBFS\n",contact,slap);
        check(slap > -54 && slap < -20,"Missing or excessive pad contact");
        check(pads.level(contact+.335,contact+.47) < -68,"Extra contact after strike");
    }
    check(pads.level(1.75,3.17) < -85,"Contact during wait");
    if (!large && !folder.empty()) {
        save(folder+"/wrap.wav",pull.mix);
        save(folder+"/pads.wav",pads.mix);
        save(folder+"/wrap-only.wav",pull.stem);
        save(folder+"/pads-only.wav",pads.stem);
    }
}

void interruptions() {
    enum Case { Skip, Pause, Muted, Hidden, Stale, Late, SkipQueued, PauseQueued };
    for (int line : {0,2}) {
        const float t = line ? .12f : 2.68f;
        for (Case c : {Skip,Pause,Muted,Hidden,Stale,Late,SkipQueued,PauseQueued}) {
            Shot cut(line);
            cut.pose(t-.04f); cut.sync();
            cut.pose(c == Late ? t+.41f : t);
            if (c == SkipQueued || c == PauseQueued) cut.sync();
            if (c == Skip || c == SkipQueued) cut.g.story = 1;
            if (c == Pause || c == PauseQueued) cut.g.page = Page::Pause;
            if (c == Muted) cut.g.prefs.effects = 0;
            if (c == Hidden) cut.g.faces[line ? 1 : 0].visible = false;
            if (c == Stale) cut.g.faces[0].time -= .04f;
            cut.sync(); cut.listen();
            if (c == Pause || c == PauseQueued) cut.g.page = Page::Opening;
            cut.g.prefs.effects = 82;
            cut.pose((c == Late ? t+.41f : t)+.02f);
            cut.sync();
            for (int i=0; i<30; ++i) cut.listen();
            check(cut.level(0,.5) < -120,"Cue emitted on skip, pause, mute or stale frame");
        }

        Shot once(line), repeat(line);
        for (auto* s : {&once,&repeat}) {
            s->pose(t-.04f); s->sync();
            s->pose(t); s->sync();
            for (int i=0; i<32; ++i) {
                if (s == &repeat) s->sync();
                s->listen();
            }
        }
        check(once.level(0,.24)>-60 && once.stem==repeat.stem,"Repeated sync changed one gesture");
    }
}
} // namespace

int main(int argc, char** argv) {
    opening(false,argc == 2 ? argv[1] : "");
    opening(true,"");
    interruptions();
    std::printf("Opening audio failures %d\n",failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
