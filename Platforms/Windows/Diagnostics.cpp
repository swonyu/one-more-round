// Exercise the Windows executable with generated input, the actual D3D renderer
// and an isolated save slot. This path never opens an audio endpoint, polls a
// physical controller, displays a window or writes into the player's profile.
#include "Window.h"
#include "Renderer.h"
#include "Journal.h"
#include "Spatial.h"
#include <cmath>
#include <cwchar>

// The legacy Windows qualifier collides with the current district stop.
#ifdef near
#undef near
#endif

namespace roundpc {
namespace {
void require(bool state, const char* label) {
    if (!state) throw std::runtime_error(label);
}

std::wstring freshDirectory() {
    std::vector<wchar_t> path(32768);
    DWORD length = GetTempPathW(DWORD(path.size()),path.data());
    require(length && length < path.size(),"No temporary folder available");
    auto base = std::wstring(path.data()) + L"OneMoreRoundCheck-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    require(CreateDirectoryW(base.c_str(),nullptr),"Cannot create a fresh diagnostic directory");
    return base;
}

struct Report {
    std::wstring directory = freshDirectory();
    File stream;
    Report() {
        stream.handle = CreateFileW((directory+L"\\check.txt").c_str(),GENERIC_WRITE,
                                    FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        require(bool(stream),"Cannot open check.txt");
        std::printf("Diagnostics in %ls\n",directory.c_str());
    }
    void note(std::string text) const {
        text += "\r\n";
        DWORD put = 0;
        require(WriteFile(stream.handle,text.data(),DWORD(text.size()),&put,nullptr) && put == text.size(),
                "Cannot write diagnostic results");
        std::printf("%.*s\n",int(text.size()-2),text.c_str());
        std::fflush(stdout);
    }
};

std::string readTestFile(const std::wstring& path) {
    File f(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
    char buffer[8193];
    DWORD bytes = 0;
    require(f && ReadFile(f.handle,buffer,sizeof buffer,&bytes,nullptr),"Reading the diagnostic checkpoint");
    return std::string(buffer,bytes);
}

void writeTestFile(const std::wstring& path, const std::string& bytes) {
    File f(CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
    DWORD written = 0;
    require(f && WriteFile(f.handle,bytes.data(),DWORD(bytes.size()),&written,nullptr) && written==bytes.size(),
            "Writing the diagnostic checkpoint");
}

bool preserved(const std::wstring& path, const std::string& bytes) {
    const auto folder = path.substr(0,path.find_last_of(L'\\')+1);
    WIN32_FIND_DATAW entry{};
    HANDLE search = FindFirstFileW((path+L".damaged.*").c_str(),&entry);
    if (search==INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        found = readTestFile(folder+entry.cFileName)==bytes;
    } while (!found && FindNextFileW(search,&entry));
    FindClose(search);
    return found;
}

void verifySaves(const Report& report) {
    auto slot = report.directory + L"\\recovery";
    auto primary = slot + L"\\career.sav", backup = slot + L"\\career.bak";
    std::string one, two;
    {
        Game g;
        Journal saves(slot);
        saves.load(g);
        require(!g.saveFailed && !g.career.has,"First run did not start with an empty save");
        g.career.has = true;
        g.checkpoint();
        saves.flush(g);
        one = g.serialize();
        require(!g.saveFailed && readTestFile(primary)==one && readTestFile(backup)==one,
                "Initial checkpoint did not seed both files");
        g.career.cash += 10;
        g.checkpoint();
        saves.flush(g);
        two = g.serialize();
        require(readTestFile(primary)==two && readTestFile(backup)==one,
                "Second checkpoint changed the backup history");
        g.career.cash = -1;
        g.checkpoint();
        saves.flush(g);
        require(g.saveFailed && readTestFile(primary)==two && readTestFile(backup)==one,
                "Invalid candidate modified the last good checkpoint");
        g.career.cash = 59;
        {
            // Deny rename access to the primary only, simulating an interrupted replacement.
            File guard(CreateFileW(primary.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
            require(bool(guard),"Cannot protect the test checkpoint");
            g.checkpoint();
            saves.flush(g);
            require(g.saveFailed && readTestFile(primary)==two && readTestFile(backup)==one,
                    "Denied rename modified the on-disk history");
        }
        saves.flush(g,true);
        require(!g.saveFailed && readTestFile(backup)==two,"Retry did not restore save capability");
    }
    {
        File damaged(CreateFileW(primary.c_str(),GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,0,nullptr));
        require(bool(damaged),"Cannot stage a damaged primary in the test directory");
    }
    {
        Game g;
        Journal saves(slot);
        saves.load(g);
        require(g.restored && !g.saveFailed && g.serialize()==two,"Primary loss did not recover the backup");
        saves.flush(g);
        require(readTestFile(primary)==two && readTestFile(backup)==two && preserved(primary,""),
                "Repair lost the damaged file or replaced the last good backup");
    }
    {
        Game g;
        Journal saves(slot);
        saves.load(g);
        require(!g.restored && g.serialize()==two,"Cold reload failed after repair");
    }
    report.note("PASS  First save, rotation, invalid state, denied replacement, retry, recovery and cold reload");

    auto start = [](Game& g) {
        g.career = {};
        g.career.has = true;
        g.page = Page::Opening;
        g.checkpoint();
    };
    {
        auto first = report.directory + L"\\settings";
        Game g;
        Journal saves(first);
        saves.load(g);
        g.prefs.hud=1; g.configDirty=true; ++g.saveVersion;
        saves.flush(g);
        start(g);
        saves.flush(g);
        require(!g.saveFailed && readTestFile(first+L"\\career.sav")==g.serialize()
                && readTestFile(first+L"\\career.bak")==g.serialize(),"First career left settings as its backup");
    }
    {
        writeTestFile(primary,two);
        writeTestFile(backup,one);
        Game g;
        Journal saves(slot);
        {
            File hidden(CreateFileW(primary.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr));
            require(bool(hidden),"Cannot deny the initial read");
            saves.load(g);
            require(g.saveFailed && g.restored && g.serialize()==one,"Read error hid the surviving backup");
        }
        saves.flush(g,true);
        require(g.saveFailed && g.configDirty && readTestFile(primary)==two && readTestFile(backup)==one,
                "A newly readable career was overwritten");
        require(DeleteFileW(primary.c_str())!=0,"Cannot remove the diagnostic obstruction");
        g.global=3.9f; saves.flush(g);
        require(g.saveFailed && g.configDirty,"Read failure ignored the retry interval");
        g.global=4.1f; saves.flush(g);
        require(!g.saveFailed && readTestFile(primary)==one && readTestFile(backup)==one,
                "Safe retry failed after the obstruction cleared");
    }
    {
        writeTestFile(primary,two);
        writeTestFile(backup,two);
        Game g;
        Journal saves(slot);
        saves.load(g);
        start(g);
        {
            File guard(CreateFileW(backup.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr));
            require(bool(guard),"Cannot protect the backup");
            saves.flush(g);
            require(g.saveFailed && g.careerDirty && readTestFile(backup)==two,"Failed mirror was marked saved");
        }
        g.page=Page::Gym;
        saves.flush(g,true);
        require(!g.saveFailed && readTestFile(primary)==g.serialize() && readTestFile(backup)==g.serialize(),
                "Restart retry retained the previous career");
    }
    {
        const std::string large(8000,'x');
        writeTestFile(primary,"bad");
        writeTestFile(backup,large);
        Game g;
        Journal saves(slot);
        saves.load(g);
        g.configDirty=true; ++g.saveVersion;
        saves.flush(g,true);
        require(g.saveFailed && readTestFile(primary)=="bad" && readTestFile(backup)==large,
                "Settings overwrote damaged records");
        start(g);
        saves.flush(g);
        require(!g.saveFailed && preserved(primary,"") && preserved(primary,"bad") && preserved(backup,large)
                && readTestFile(primary)==g.serialize() && readTestFile(backup)==g.serialize(),
                "New Career lost damaged bytes or failed to restore redundancy");
    }
    report.note("PASS  Settings before career, unreadable slots, restart retry and complete damage archives");
}

void verifyInput(const Report& report) {
    Input input;
    Press press;
    press.viewport(1280,960);
    const WORD arrows[5] = {XINPUT_GAMEPAD_DPAD_UP,XINPUT_GAMEPAD_DPAD_LEFT,
                            XINPUT_GAMEPAD_DPAD_RIGHT,XINPUT_GAMEPAD_DPAD_DOWN,
                            XINPUT_GAMEPAD_RIGHT_SHOULDER};
    for (int i=0; i<5; ++i) {
        XINPUT_GAMEPAD pad{};
        pad.wButtons=arrows[i];
        auto sample=input.sample(Page::Gym,press,.016f,&pad);
        require(sample.pad && sample.pressed==(Quick1<<i),"Incorrect controller shortcut");
        require(!input.sample(Page::Gym,press,.016f,&pad).pressed,"Held shortcut repeated");
        pad.wButtons=0;
        input.sample(Page::Gym,press,.016f,&pad);
    }
    XINPUT_GAMEPAD pad{};
    pad.sThumbLX = 32767;
    pad.sThumbRY = -32767;
    pad.sThumbRX = 20864;
    auto motion = input.sample(Page::Gym,press,.016f,&pad);
    require(motion.axisX>.99f && motion.lookX>0,"Controller movement or rotation failed");
    input.clear();
    pad = {};
    pad.bLeftTrigger=136;
    pad.bRightTrigger=136;
    pad.wButtons=XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_B |
                 XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_RIGHT_SHOULDER;
    auto fight=input.sample(Page::Ring,press,.016f,&pad);
    require(fight.pressed==(Cover|Finish|LightHit|Straight|RoundKick|Slip|Hook),
            "Wrong controller technique mapping");
    input.clear();
    input.pointer(640,480);
    input.click(true);
    auto hit=input.sample(Page::Ring,press,.016f,nullptr);
    require(hit.tap(LightHit) && !hit.tap(Mouse) && std::abs(hit.pointerX-960)<.01f &&
            std::abs(hit.pointerY-540)<.01f,"Mouse conversion or attack mapping failed");
    input.secondary(Page::Ring,true);
    require(input.sample(Page::Ring,press,.016f,nullptr).down(Cover),"Right mouse guard failed");
    input.secondary(Page::Ring,false);
    input.secondary(Page::Guide,true);
    require(input.sample(Page::Guide,press,.016f,nullptr).tap(ReturnTo),"Right mouse back failed");
    input.secondary(Page::Guide,false);
    input.key('P',true);
    require(input.sample(Page::Gym,press,.016f,nullptr).tap(PauseGame),"P did not pause");
    input.clear();
    input.key(VK_RSHIFT,true);
    input.key(VK_LSHIFT,true);
    input.key(VK_RSHIFT,false);
    require(input.sample(Page::Ring,press,.016f,nullptr).down(Cover),"Releasing one Shift cleared both");
    report.note("PASS  Simulated controller shortcuts, sticks, techniques, mouse coordinates and dual Shift");
}

class Journey {
    const Report& report;
    Game game;
    Press canvas;
    Window window;
    Renderer renderer;
    Journal journal;
    Score score;
    int width = 1280, height = 720;
    int64_t leftEnergy = 0, rightEnergy = 0, separation = 0;
    uint64_t audioFrames = 0;
    int captures = 0;

    void advance(float dt = 1.f/60, const XINPUT_GAMEPAD* pad = nullptr) {
        Controls control = window.input.sample(game.page,canvas,dt,pad);
        game.advance(dt,control);
        if (game.worldLive) game.makeView();
        score.sync(game);
        game.cues.clear();
        journal.flush(game);
        require(!game.saveFailed,"Journey checkpoint failed");
        int16_t sound[2*480];
        int remaining = int(std::round(dt*48000));
        while (remaining>0) {
            int count = std::min(480,remaining);
            score.mix(sound,count);
            for (int i=0;i<count;++i) {
                leftEnergy += std::abs(int(sound[2*i]));
                rightEnergy += std::abs(int(sound[2*i+1]));
                separation += std::abs(int(sound[2*i])-int(sound[2*i+1]));
            }
            audioFrames += count;
            remaining -= count;
        }
    }
    void key(UINT code) {
        SendMessageW(window.handle(),WM_KEYDOWN,code,1);
        advance();
        SendMessageW(window.handle(),WM_KEYUP,code,0xc0000001);
        advance();
    }
    void pulse(WORD bits) {
        XINPUT_GAMEPAD pad{};
        pad.wButtons=bits;
        advance(1.f/60,&pad);
        pad.wButtons=0;
        advance(1.f/60,&pad);
    }
    void wait(int frames) { for (int i=0;i<frames;++i) advance(); }
    void walkHarbor() {
        const auto saved=game.serialize();
        key(VK_TAB);
        require(game.outside && game.page==Page::District,"The street door did not open");
        wait(36);
        capture("FishMarket",1600,900);
        key(VK_TAB);
        require(game.page==Page::Chart && game.selection==1,"Map did not highlight the day's visit");
        capture("HarborMap",1600,900);
        key('J');
        require(game.page==Page::District && game.street.assisted,"Map walk did not start");
        auto arrive=[&](Place place){
            for(int i=0;i<4200 && game.street.assisted;++i){
                advance();
                if(i%60==0) require(game.street.block.clear(game.walking,.359f),"Walk crossed a solid");
            }
            require(!game.street.assisted && game.street.near==place,"Wrong stop at the harbor");
        };
        wait(37);
        capture("WalkToMarket",1600,900);
        arrive(game.visit().place);
        pulse(XINPUT_GAMEPAD_A);
        require(game.page==Page::Visit,"The counter did not open");
        capture("MorningOffer",1440,810);
        key(VK_ESCAPE);
        require(game.page==Page::District,"Backing out of the offer did not return to the street");
        key('1');
        arrive(Place::Gym);
        key('E');
        require(game.page==Page::Gym && !game.outside && game.serialize()==saved,
                "The round trip changed the morning checkpoint");
        report.note("PASS  Day one harbor, map, assisted route, visitor and return without a sale");
    }
    void go(Page to) {
        for (int i=0;i<750 && game.page!=to;++i) advance();
        require(game.page==to,"A station route did not reach its destination");
    }
    void click(int index) {
        for (const auto& hit : game.hotspots) {
            if (hit.token!=index) continue;
            float x = hit.rect.x+hit.rect.w*.72f;
            float y = hit.rect.y+hit.rect.h*.5f;
            window.input.pointer(int(canvas.left+x*canvas.scale),int(canvas.top+y*canvas.scale));
            window.input.click(true);
            advance();
            window.input.click(false);
            advance();
            return;
        }
        throw std::runtime_error("Expected a clickable option");
    }
    void capture(const char* name, int w=1280, int h=720) {
        width = w; height = h;
        game.drawScene(float(w)/h);
        canvas.frame(game,w,h);
        renderer.draw(game,canvas,w,h);
        std::string label(name);
        std::wstring file(label.begin(),label.end());
        auto data = renderer.capture(report.directory+L"\\"+file+L".png");
        require(int(data.width)==width && int(data.height)==height,"Readback size mismatch");
        uint64_t sum = 0, variance = 0, sampled = 0;
        for (size_t i=0;i<data.rgba.size();i+=4*17) {
            int luma = (data.rgba[i]+2*data.rgba[i+1]+data.rgba[i+2])/4;
            sum += luma;
            variance += luma*luma;
            ++sampled;
        }
        require(variance*sampled > sum*sum + 100*sampled*sampled,"Rendered frame is nearly blank");
        ++captures;
        report.note("DRAW  " + label + "  " + std::to_string(width) + " x " + std::to_string(height)
                     + "  mean " + std::to_string(sum/sampled));
    }
    void train() {
        require(game.page==Page::Lesson,"Lesson did not start");
        for (int i=0; i<1100 && game.page==Page::Lesson; ++i) {
            auto& d = game.drill;
            XINPUT_GAMEPAD pad{};
            if (d.index<d.count && d.timer>=d.center()-.008f && !d.taken) {
                switch (d.target()) {
                    case West: pad.sThumbLX=-32767; break;
                    case East: pad.sThumbLX=32767; break;
                    case North: pad.wButtons=XINPUT_GAMEPAD_DPAD_UP; break;
                    case South: pad.wButtons=XINPUT_GAMEPAD_DPAD_DOWN; break;
                    case Slip: pad.wButtons=XINPUT_GAMEPAD_A; break;
                    case LightHit: pad.wButtons=XINPUT_GAMEPAD_X; break;
                    case Straight: pad.wButtons=XINPUT_GAMEPAD_Y; break;
                    case Hook: pad.wButtons=XINPUT_GAMEPAD_RIGHT_SHOULDER; break;
                    case RoundKick: pad.wButtons=XINPUT_GAMEPAD_B; break;
                    case Cover: pad.bLeftTrigger=228; break;
                    default: throw std::runtime_error("Unknown tutorial cue");
                }
            }
            advance(1.f/60,&pad);
        }
        require(game.page==Page::Grade && game.drill.right==game.drill.count,
                "Timed simulated pad sequence lost a cue");
    }

public:
    explicit Journey(const Report& r) : report(r),window(game),renderer(nullptr),
                                       journal(r.directory+L"\\journey") {
        loadStory(game,canvas);
        journal.load(game);
        report.note(renderer.software() ? "D3D11 WARP device" : "D3D11 hardware driver path");
    }
    void run() {
        wait(30);
        capture("Title",1920,1080);
        click(3);
        require(game.page==Page::Options,"Mouse did not reach settings");
        key('S'); key(VK_LEFT);
        require(game.prefs.quality==1,"Quality setting failed");
        key(VK_RIGHT);
        require(game.prefs.quality==2,"High setting failed");
        capture("Settings",1280,960);
        key(VK_ESCAPE);
        require(game.page==Page::Title,"Back did not close settings");
        key(VK_F11); window.syncDisplay();
        require(!IsWindowVisible(window.handle()),"Entering borderless mode revealed the hidden window");
        require(game.prefs.fullscreen==1 && (GetWindowLongPtrW(window.handle(),GWL_STYLE)&WS_POPUP),
                "Borderless style did not apply");
        key(VK_F11); window.syncDisplay();
        require(game.prefs.fullscreen==0 && (GetWindowLongPtrW(window.handle(),GWL_STYLE)&WS_CAPTION),
                "Captioned style did not restore");
        require(!IsWindowVisible(window.handle()),"Diagnostic window became visible");
        for (int i=0;i<3;++i) key('W');
        key(VK_RETURN);
        require(game.page==Page::Opening,"Cannot start a career");
        wait(77);
        capture("Opening",1440,810);
        key(VK_ESCAPE);
        require(game.page==Page::Morning,"Opening did not reach day one");
        wait(19); capture("Morning");
        key(VK_ESCAPE);
        require(game.page==Page::Gym,"Morning did not reach the gym");
        wait(81); capture("Gym",1440,810);
        walkHarbor();
        capture("GymReturn");
        float original=game.viewAngle;
        window.input.pointer(222,346);
        window.input.drag(true);
        window.input.pointer(294,348);
        window.input.drag(false);
        advance();
        require(std::abs(game.viewAngle-original)>.12f,"Right drag did not turn the camera");
        click(0);
        go(Page::ClassSelect);
        require(game.selectedPupil==0,"Wrong station after clicking Ren");
        pulse(XINPUT_GAMEPAD_A);
        wait(41); capture("Pads");
        train();
        capture("Grade");
        key(VK_RETURN);
        pulse(XINPUT_GAMEPAD_DPAD_LEFT);
        go(Page::ClassSelect);
        require(game.selectedPupil==1,"Wrong station after selecting Aya");
        key(VK_RETURN); train();
        require(game.career.students==2 && game.career.classes()==2,"Both lessons were not credited");
        key(VK_RETURN);
        key('4'); go(Page::Desk);
        key(VK_RETURN);
        require(game.career.bought&1,"Desk purchase did not persist");
        key(VK_ESCAPE);
        pulse(XINPUT_GAMEPAD_RIGHT_SHOULDER); go(Page::Card);
        key(VK_RETURN); require(game.page==Page::Walkout,"Bout card did not start the walkout");
        wait(46); capture("Walkout");
        key(VK_RETURN); wait(33);
        require(game.page==Page::Ring,"Walkout did not reach the ring");
        key('J');
        require(game.bout.fighter[0].technique==0,"Keyboard jab was not consumed");
        wait(43);
        capture("PierNine",1440,810);
        SendMessageW(window.handle(),WM_KILLFOCUS,0,0);
        window.pauseIfNeeded();
        require(game.page==Page::Pause,"A focus loss did not pause the bout");
        float stopped = game.bout.remaining;
        wait(20);
        require(game.bout.remaining==stopped,"Clock ran through pause");
        capture("Pause",1536,640);
        key(VK_ESCAPE); require(game.page==Page::Ring,"Pause failed to resume");
        key('H'); require(game.page==Page::Guide,"Fight guide unavailable");
        key(VK_ESCAPE); key(VK_ESCAPE);
        require(game.page==Page::Pause,"Cannot leave the ring");
        key(VK_UP); key(VK_RETURN);
        require(game.page==Page::Title && game.career.has,"Pause did not return to title");
        key(VK_DOWN); key(VK_DOWN); key(VK_RETURN);
        require(game.page==Page::Exhibition,"Exhibition is unreachable");
        key(VK_UP); key(VK_UP); key(VK_RIGHT);
        require(game.exVenue==2,"Venue selector did not change");
        key(VK_DOWN); key(VK_DOWN); key(VK_RETURN); key(VK_RETURN);
        require(game.page==Page::Ring && game.hall.venue==Venue::Rooftop,"Highline could not start");
        wait(78);
        game.prefs.quality=1;
        capture("Highline",1600,900);
        game.prefs.quality=0;
        capture("Performance",1280,720);
        key(VK_ESCAPE); key(VK_UP); key(VK_RETURN);
        key(VK_DOWN); key(VK_DOWN); key(VK_RETURN);
        key(VK_UP); key(VK_UP); key(VK_RIGHT);
        key(VK_DOWN); key(VK_DOWN); key(VK_RETURN); key(VK_RETURN);
        require(game.page==Page::Ring && game.hall.venue==Venue::Arena,"Bay Arena could not start");
        game.prefs.quality=2;
        wait(79); capture("BayArena",1440,810);
        require(std::min(leftEnergy,rightEnergy)>int64_t(audioFrames)*5 && separation>int64_t(audioFrames),
                "The procedural audio mix is silent or mono");
        report.note("PASS  Keyboard, mouse and simulated pad journey, two lessons, upgrade, bout, pause and exhibition");
        report.note("PASS  " + std::to_string(captures) + " rendered PNGs and " +
                    std::to_string(audioFrames) + " mixer frames with signal in both channels and stereo separation");
    }
};

} // namespace

int diagnostics(bool inputOnly) {
    Report report;
    try {
        report.note("One More Round   Windows player checks");
        verifySaves(report);
        verifyInput(report);
        verifyDualSense();
        report.note("PASS  SDL3 runtime exports, synthetic DualSense axes, buttons, prompt switching, trigger effects and opt-out");
        if (inputOnly) {
            report.note("PASS  Input checks complete. No graphics, audio endpoint, or controller initialized.");
            return 0;
        }
        Journey journey(report);
        journey.run();
        report.note("PASS  Offscreen checks complete. Display presentation, physical controls and audio hardware excluded.");
    } catch (const std::exception& error) {
        report.note(std::string("FAIL  ") + error.what());
        return 1;
    }
    return 0;
}

} // namespace roundpc
