// Offline functional check. Link only Spatial.cpp. No device, graphics or map assets.
#include "RoundGame.h"
#include "Spatial.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace siraj;
constexpr int rate = 48000;
using PCM = std::vector<int16_t>;
int failures = 0;

void check(bool pass, const char* message) {
    if (!pass) { std::printf("FAILED  %s\n",message); ++failures; }
}
Game street(V eye, V forward = {0,1,0}, float elapsed = 0) {
    Game g;
    g.outside = g.worldLive = true;
    g.page = g.pauseHome = Page::District;
    g.prefs.music = 0;
    g.prefs.effects = 100;
    g.camera = {eye,eye+forward,44};
    g.street.elapsed = g.sceneTime = elapsed;
    return g;
}
PCM render(Game& g, Score& s, int ticks, bool fragment = false) {
    PCM data(2 * ticks * 800);
    for (int j = 0; j < ticks; ++j) {
        s.sync(g);
        g.cues.clear();
        auto* p = data.data() + j * 1600;
        if (fragment) { s.mix(p,317); s.mix(p+634,483); }
        else s.mix(p,800);
        if (!g.paused()) g.sceneTime += 1.f/60.f;
        if (g.page == Page::District) g.street.elapsed += 1.f/60.f;
    }
    return data;
}
PCM play(Game g, int ticks = 60, bool fragment = false) {
    Score s;
    return render(g,s,ticks,fragment);
}
PCM difference(PCM a, const PCM& b) {
    for (size_t i = 0; i < a.size(); ++i) a[i] = int16_t(std::clamp(int(a[i])-b[i],-32768,32767));
    return a;
}
double db(double x) { return 20 * std::log10(std::max(x,1.e-9)); }
double rms(const PCM& x, int channel = -1, size_t start = 0) {
    double sum = 0;
    int count = 0;
    for (size_t i = start*2; i < x.size(); ++i) {
        if (channel >= 0 && int(i%2) != channel) continue;
        sum += double(x[i]) * x[i];
        ++count;
    }
    return std::sqrt(sum/count)/32768.;
}
double tone(const PCM& x, double hz) {
    double a = 0, b = 0;
    for (size_t i = 0; i < x.size()/2; ++i) {
        const double phi = tau * hz * i / rate;
        const double y = x[2*i] + x[2*i+1];
        a += std::sin(phi) * y;
        b += std::cos(phi) * y;
    }
    return std::hypot(a,b)*2./(x.size()*32768.);
}

void movements() {
    auto rail = street({3,-44,1.9f},{0,-1,0},4.f);
    auto empty = rail;
    empty.street.elapsed = 22.f;
    const auto pass = play(rail), clear = play(empty);
    const auto late = play(street({3,-44,1.9f},{0,-1,0},8.52f));
    std::printf("Rail %.2f dBFS middle %.2f dBFS empty %.2f dBFS\n",db(rms(pass)),db(rms(late)),db(rms(clear)));
    check(rms(pass) > 1.75*rms(clear) && rms(late) > 1.75*rms(clear),"commuter cars pass at the viaduct");
    check(pass == play(rail,60,true),"fragmented audio callbacks give identical output");
    const auto quay = play(street({-61,49,2},{0,1,0},2.34f));
    const auto wake = play(street({-61,49,2},{0,1,0},8.4f));
    const auto water = play(street({-18,49,2},{0,1,0},24.95f),140);
    const auto inland = play(street({-18,27,2},{0,1,0},24.95f),140);
    std::printf("Quay %.2f dBFS inland %.2f dBFS horn %.2f dBFS 110/165 Hz %.2f / %.2f dBFS\n",
                db(rms(water)),db(rms(inland)),db(rms(quay)),db(tone(quay,110.3)),db(tone(quay,164.7)));
    check(rms(water)>1.3*rms(inland),"breaking water increases at the quay");
    check(tone(quay,110.3)>.01 && tone(quay,164.7)>.01 && rms(quay)>1.3*rms(wake),"boat horn follows the crossing");
}

void streets() {
    auto near = street({-31.f,5.1f,1.54f});
    auto turned = near;
    turned.camera.target = turned.camera.eye - up + V{0,-6,0};
    auto wall = near;
    wall.street.block.solids.assign(154,Solid{{54,22,2},{2,2,2}});
    const auto bowl = play(near), back = play(turned);
    check(play(wall)==bowl,"off-axis solids leave sightline clear");
    wall.street.block.solids.push_back({{-29.5f,5.6f,1.2f},{.16f,1.3f,1.2f}});
    const auto hidden = play(wall);
    const auto l = db(rms(bowl,1)/rms(bowl,0)), r = db(rms(back,1)/rms(back,0));
    std::printf("Noodles R/L %.2f dB turned %.2f dB occlusion %.2f dB\n",l,r,db(rms(hidden)/rms(bowl)));
    check(l>2.5 && r< -2.5,"fixed stall changes side as the camera turns");
    check(rms(hidden) < .75*rms(bowl),"street collision beyond the old 96 object limit shades the stall");
    near.prefs.audio3D = 0;
    const auto speakers = play(near);
    check(speakers!=bowl && rms(speakers,1)>rms(speakers,0),"stereo mode preserves panning");
    const auto bell = play(street({-16,14,1.84f},{1,0,0}),165);
    const auto quiet = play(street({-16,14,1.84f},{1,0,0}),60);
    check(rms(bell) > 1.16*rms(quiet),"tea house wind bell rings above the idle street");
    auto foot = [](float y) {
        auto g = street({12,y-3.34f,1.96f});
        auto dry = play(g,12);
        g.cues.push_back({Sound::Step,{12,y,0},.53f,1.f});
        return difference(play(g,12),dry);
    };
    const auto pavement = foot(5), lane = foot(0);
    std::printf("Footstep paving %.2f dBFS asphalt %.2f dBFS delta %.2f dBFS\n",
                db(rms(pavement)),db(rms(lane)),db(rms(difference(pavement,lane))));
    check(rms(lane)>.003 && rms(pavement)>.003 && rms(difference(pavement,lane))>.7*rms(lane),
          "different street surfaces at equal distances");
}

void controls() {
    auto g = street({3,-44,1.9f},{0,-1,0},4);
    Score s;
    const auto live = render(g,s,50);
    g.page = Page::Pause;
    const auto pause = render(g,s,60);
    g.page = Page::District;
    const auto again = render(g,s,60);
    std::printf("Pause %.2f dB resumed %.2f dB relative to rail\n",db(rms(pause,-1,12000)/rms(live)),db(rms(again)/rms(live)));
    check(rms(pause,-1,12000)<.3*rms(live) && rms(again)>3*rms(pause,-1,12000),"pause attenuates and resume restores street");
    g.prefs.effects = 0;
    g.cues.push_back({Sound::Step,{0,0,0},1,1});
    check(rms(render(g,s,9))==0,"mute suppresses active district audio and cues");
    g.prefs.effects = 95;
    check(rms(render(g,s,16))>.003,"effect fader recovers");
    g.prefs.effects = 0;
    g.prefs.music = 75;
    check(rms(render(g,s,45))>.001,"music remains independent");
    g.prefs.music = 0;
    check(rms(render(g,s,5))==0,"both buses silent");

    auto home = [](V eye) {
        auto district = street(eye,{0,1,0},2.21f);
        Score score;
        render(district,score,40);
        district.prefs.effects = 0;
        render(district,score,2);
        district.outside = false;
        district.page = Page::Gym;
        district.street = {};
        district.camera = {{0,-4,2},{0,0,1.2f},52};
        render(district,score,2);
        district.prefs.effects = 100;
        return render(district,score,17);
    };
    check(home({-61,49,2}) == home({1,1,2}),"unmuting indoors never restores an earlier outdoor sound");
}
}
int main() {
    movements();
    streets();
    controls();
    std::printf("Harbor audio failures %d\n",failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
