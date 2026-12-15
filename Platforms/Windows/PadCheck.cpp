// Offline tests. Resolve the official SDL runtime to verify deployment, but
// never initialize its subsystems, enumerate devices or send hardware output.
#include "Input.h"
#include "PadFeel.h"
#include <limits>

namespace roundpc {
namespace {
using namespace tideway::pad_detail;

void requirePad(bool condition, const char* problem) {
    if (!condition) throw std::runtime_error(problem);
}

void qualify() {
    SDL api;
    requirePad(api.load(),"Missing SDL3.dll, wrong version or missing controller entry point");
    requirePad(isSonyPad(sony,standard,ps5,false) && isSonyPad(sony,edge,ps5,false) &&
               !isSonyPad(sony,standard,ps5,true) && !isSonyPad(sony,0x09cc,ps5,false) &&
               !isSonyPad(0x045e,standard,ps5,false) && !isSonyPad(sony,standard,3,false),
               "DualSense identity gate failed");
    auto usb = deviceId(R"(\\?\hid#vid_054c&pid_0ce6&mi_03#7&example#{guid})");
    auto bt = deviceId(R"(\\?\HID#{00001124}_VID&0002054c_PID&0df2#7&example#{guid})");
    requirePad(identifies(usb,standard) && identifies(bt,edge) && !identifies(usb,edge) &&
               physicalParent(L"USB\\VID_054C&PID_0CE6&MI_03\\EXAMPLE",standard) &&
               physicalParent(L"BTHENUM\\{00001124}_VID&0002054C_PID&0DF2\\EXAMPLE",edge) &&
               !physicalParent(L"ROOT\\VID_054C&PID_0CE6\\0000",standard) &&
               !physicalParent(L"USB\\VID_054C&PID_0CE60\\EXAMPLE",standard) &&
               !physicalParent(L"USB\\OTHER\\VID_054C&PID_0CE6",standard) &&
               deviceId("Virtual gamepad").empty() && deviceId(nullptr).empty(),
               "Physical USB and Bluetooth device classification failed");
    for (unsigned flags = 0; flags != 16; ++flags)
        requirePad(supportsEffects(flags&1,flags&2,flags&4,flags&8) == (flags==13),
                   "Unauthorized output capability combination");
}

void controls() {
    Input input;
    Press press;
    auto read = [&](Page page, unsigned buttons = 0, std::array<int16_t,6> axes = {}) {
        auto raw = sample([&](int i) { return bool(buttons & (1u << i)); },
                          [&](int i) { return axes.at(i); });
        auto mapped = mapDualSense(raw);
        return input.sample(page,press,.016f,&mapped,true);
    };
    auto one = [&](Page page, int bit, uint32_t expected) {
        auto down = read(page,1u<<bit);
        requirePad(down.playStation && down.pad && down.pressed==expected && down.held==expected,
                   "Incorrect DualSense button translation");
        requirePad(!read(page,1u<<bit).pressed && !read(page).held,"DualSense button repeated or stuck");
    };
    one(Page::Title,0,Accept); one(Page::Title,1,ReturnTo);
    one(Page::Title,10,TabNext); one(Page::Gym,0,Use); one(Page::Gym,9,Dash);
    one(Page::Gym,4,ViewHelp); one(Page::Gym,6,PauseGame);
    one(Page::Gym,11,Quick1); one(Page::Gym,13,Quick2); one(Page::Gym,14,Quick3);
    one(Page::Gym,12,Quick4); one(Page::Gym,10,Quick5);
    for (Page page : {Page::Ring,Page::Lesson}) {
        one(page,0,Slip); one(page,1,RoundKick); one(page,2,LightHit);
        one(page,3,Straight); one(page,10,Hook);
        one(page,11,North); one(page,12,South); one(page,13,West); one(page,14,East);
    }
    requirePad(!read(Page::Gym,0,{100,-100,140,-220,-1,0}).axisX,"Left stick jitter escaped dead zone");
    requirePad(read(Page::Gym,0,{-32768,0,32767,0,0,0}).axisX<-.999f,"Left endpoint invalid");
    auto move=read(Page::Gym,0,{0,-32768,32767,0,0,0});
    requirePad(move.axisY>.999f && move.lookX>0,"Positive-up conversion or view rotation failed");
    read(Page::Lesson);
    for (int i=0;i<4;++i) {
        std::array<int16_t,6> axes{};
        axes[i/2] = i%2 ? 32767 : -32768;
        const uint32_t expected[4] = {West,East,North,South};
        requirePad(read(Page::Lesson,0,axes).pressed==expected[i] && !read(Page::Lesson,0,axes).pressed,
                   "A lesson direction did not require a fresh flick");
        read(Page::Lesson);
    }
    requirePad(!read(Page::Ring,0,{0,0,0,0,3855,3855}).held &&
               read(Page::Ring,0,{0,0,0,0,3983,3983}).pressed==(Cover|Finish) &&
               !read(Page::Ring,0,{0,0,0,0,32767,32767}).pressed &&
               !read(Page::Ring).held, "Trigger threshold or hold behavior failed");
    input.key('J',true);
    auto keys = read(Page::Ring);
    requirePad(!keys.pad && !keys.playStation && keys.tap(LightHit),"Keyboard did not take control");
    input.key('J',false);
    requirePad(read(Page::Ring,4).playStation,"DualSense prompt switching failed");
    XINPUT_GAMEPAD xbox{};
    xbox.wButtons = XINPUT_GAMEPAD_A;
    auto fallback = input.sample(Page::Title,press,.016f,&xbox);
    requirePad(fallback.pad && !fallback.playStation && fallback.tap(Accept),"Xbox prompt switching failed");
    requirePad(!input.sample(Page::Title,press,.016f,nullptr).pad,"Disconnect retained controller state");
    for (auto bit : {0u,1u,6u}) {
        input.interrupt();
        input.sample(Page::Pause,press,.016f,nullptr);
        requirePad(!read(Page::Pause,1u<<bit).pressed && !read(Page::Pause,1u<<bit).pressed,
                   "A held controller button resumed on reconnect");
        read(Page::Pause);
        requirePad(read(Page::Pause,1u<<bit).pressed!=0,"Released controller remained locked");
        read(Page::Pause);
    }

    input.interrupt();
    input.sample(Page::Pause,press,.016f,nullptr);
    xbox={};
    input.sample(Page::Pause,press,.016f,&xbox);
    for (int i=0; i<60; ++i) {
        const auto held=read(Page::Pause,1u | (1u<<11),{32767,0,0,0,0,0});
        requirePad(!held.pressed && !held.held,"Reconnected Sony input moved or confirmed Pause");
    }
    read(Page::Pause);
    requirePad(read(Page::Pause,1u).tap(Accept),"Fresh Sony Cross ignored after Xbox fallback");
    read(Page::Pause);
    input.interrupt();
    xbox.wButtons=XINPUT_GAMEPAD_DPAD_RIGHT;
    for (int i=0; i<60; ++i)
        requirePad(!input.sample(Page::Options,press,.016f,&xbox).pressed,"Held Xbox input changed setting");
    xbox.wButtons=0;input.sample(Page::Options,press,.016f,&xbox);
    xbox.wButtons=XINPUT_GAMEPAD_DPAD_RIGHT;
    requirePad(input.sample(Page::Options,press,.016f,&xbox).tap(East),"Fresh Xbox input lost");
    read(Page::Options);

    Game game;
    game.page=Page::Options;
    game.selection=10;
    game.advance(Game::step,read(Page::Options,1));
    requirePad(game.padMode && game.playStation && game.psIcons() && !game.prefs.vibration,
               "Adaptive trigger opt-out did not work");
    game.advance(Game::step,read(Page::Options));
    game.selection=11;
    game.advance(Game::step,read(Page::Options,1u<<13));
    Game recovered;
    requirePad(!game.psIcons() && game.playStation && recovered.restore(game.serialize()) &&
               !recovered.prefs.vibration && recovered.prefs.promptStyle==game.prefs.promptStyle,
               "Prompt override changed pad family or did not survive a settings reload");
}

void feedback() {
    auto quiet = [](const Game& game) {
        const auto result = resistance(game);
        return result.left==0 && result.right==0;
    };
    Game game;
    game.page=Page::Ring;
    game.padMode=game.playStation=true;
    auto& fighter=game.bout.fighter[0];
    requirePad(quiet(game),"Feedback before the opening bell");
    game.bout.clock=Bout::opening;
    game.bout.announce=.46f;
    game.bout.headline="PERFECT GUARD";
    fighter.focus=49.99f;
    const auto idle=resistance(game);
    fighter.focus=50; fighter.gas=25; fighter.guarding=true;
    const auto ready=resistance(game);
    requirePad(idle.left>0 && !idle.right && ready.left>idle.left && ready.right>0,
               "Guard and Drive feedback thresholds failed");
    fighter.gas=24.99f;
    requirePad(!resistance(game).right,"Drive resistance without stamina");
    game.prefs.vibration=0; requirePad(quiet(game),"Opt-out retained effects");
    game.prefs.vibration=1; game.playStation=false;
    game.prefs.promptStyle=1; requirePad(quiet(game),"Prompt style enabled physical effects");
    game.playStation=true; game.padMode=false; requirePad(quiet(game),"Keyboard retained effects");
    game.padMode=true; game.leave=true; requirePad(quiet(game),"Exit retained effects");
    game.leave=false;
    for (Page page : {Page::Pause,Page::Guide,Page::Options,Page::Title,Page::Break,Page::Gym}) {
        game.page=page;
        requirePad(quiet(game),"Menu or pause retained effects");
    }
    game.page=Page::Lesson;
    game.drill.queue[0]=Cover;
    requirePad(quiet(game),"Lesson applied pressure before a cue");
    game.drill.timer=game.drill.center();
    requirePad(resistance(game).left>0 && !resistance(game).right,"Lesson guard feedback failed");
    game.drill.queue[0]=Finish;
    requirePad(!resistance(game).left && resistance(game).right>0,"Lesson Drive feedback failed");
    game.drill.taken=true; requirePad(quiet(game),"Lesson cue release failed");

    requirePad(force(-1)==0 && force(0)==0 && force(2)==107 && force(.42f)==107 &&
               !force(std::numeric_limits<float>::quiet_NaN()),"Force limit failed");
    std::vector<Packet> sent;
    auto capture = [&](Packet bytes){ sent.push_back(bytes); return true; };
    Effects effects;
    effects.update(0,0,0,capture);
    effects.update(.16f,.36f,1,capture);
    effects.update(.16f,.36f,2,capture);
    effects.update(.28f,.36f,3,capture);
    requirePad(sent.size()==1 && sent[0][0]==0x0c && sent[0][10]==1 && sent[0][21]==1 &&
               sent[0][12]==92 && sent[0][23]==41,"Wrong resistance packet or redundant writes");
    for (int i=1;i<47;++i) if ((i<10||i>12) && (i<21||i>23))
        requirePad(!sent[0][i],"Feedback changed something outside the triggers");
    effects.update(.28f,0,4,capture);
    requirePad(sent.size()==2 && sent.back()[10]==5 && sent.back()[21]==1,"Delayed R2 release");
    effects.stop(capture);
    effects.stop(capture);
    requirePad(!effects.active() && sent.size()==3 && sent.back()[10]==5 && sent.back()[21]==5,
               "A stop left the adaptive triggers active");
    effects.update(.16f,.26f,100,capture);
    effects.update(.28f,.36f,130,[](const Packet&){ return false; });
    requirePad(effects.failed(),"Device failure was ignored");
    effects.update(.28f,.36f,500,capture);
    requirePad(!effects.active() && sent.back()==packet(0,0),"Failed update retained effects");
}
} // namespace

void verifyDualSense() {
    qualify();
    controls();
    feedback();
}
} // namespace roundpc
