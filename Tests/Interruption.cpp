// No physical controller is accessed. Run through Tools/Build/check.py.
#include "PadFeel.h"
#include "Press.h"
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <cmath>
#ifdef __APPLE__
#include "RoundPad.h"
namespace RoundPadDetail {
struct FDevice {};
static FDevice source;
static bool attached = true;
static FState state;
static float leftEffect=0,rightEffect=0;
bool Read(FDevice*& device,FState& out){
    if(!attached){device=nullptr;return false;}
    device=&source;out=state;return true;
}
void Feel(FDevice*,float left,float right){leftEffect=left;rightEffect=right;}
void Close(FDevice*& device){device=nullptr;leftEffect=rightEffect=0;}
}
#endif

namespace {
using namespace siraj;
void require(bool ok,const char* what){
    if(!ok){std::fprintf(stderr,"Interruption check failed: %s\n",what);std::exit(1);}
}
void interrupted(Page original){
    Game g;
    g.page=original;g.age=1.57f;g.padMode=true;g.playStation=true;
    g.holdDialogue=true;
    const auto before=g.age;
    const auto serialized=g.serialize();
    Controls cross;cross.pressed=Accept;cross.lookX=84;
    g.advance(Game::step*.5,cross);
    require(g.pending==Accept&&g.pendingLook==84,"test did not queue the press");
    g.interrupt();
    require(!g.pending&&!g.pendingLook,"queued input survived loss of focus");
    require(g.page==Page::Pause&&g.pauseHome==original&&g.frozenAge==before,"interrupted scene advanced");
    for(int i=0;i<18;++i){
        g.interrupt();g.advance(.08,{});
        require(g.page==Page::Pause&&g.sceneAge()==before,"an interruption unpaused a paused scene");
    }
    require(g.playStation&&g.padMode&&g.holdDialogue&&g.serialize()==serialized,"changed controls, dialogue hold or save");
    for(Page overlay:{Page::Guide,Page::Options,Page::Credits,Page::Quit}){
        g.page=overlay;g.pending=ReturnTo;g.pendingLook=-120;
        g.interrupt();
        require(g.page==overlay&&!g.pending&&!g.pendingLook&&g.frozenAge==before,"overlay dismissed or queued Back");
    }
    g.page=Page::Pause;
    g.advance(Game::step,cross);
    require(g.page==original&&g.age==before,"fresh press failed to restore the paused shot");
}
void quietMenus(){
    for(Page p:{Page::Title,Page::ClassSelect,Page::Exhibition,Page::Epilogue,Page::Overwrite,
                Page::Receipt,Page::Desk,Page::Chart,Page::Grade,Page::Verdict,Page::Card,Page::Visit}){
        Game g;g.page=p;g.pending=Accept|ReturnTo;g.pendingLook=44;
        g.interrupt();
        require(g.page==p&&!g.pending&&!g.pendingLook,"inactive menu received input");
    }
}
void triggerWindow(){
    Game g;g.page=Page::Ring;g.padMode=g.playStation=true;
    auto& f=g.bout.fighter[0];
    f.gas=25;f.focus=50;
    const auto quiet=[&](){auto r=resistance(g);return !r.left&&!r.right;};
    require(quiet(),"trigger before active combat");
    g.bout.clock=Bout::opening;g.bout.announce=.46f;g.bout.headline="PERFECT GUARD";
    require(resistance(g).right>0&&resistance(g).left>0,"counter announcement suppressed feedback");
    g.bout.headline="PERFECT SLIP";g.bout.announce=.64f;
    require(resistance(g).right>0,"slip announcement suppressed feedback");
    f.gas=24.99f;require(!resistance(g).right,"Drive available below 25 stamina");
    f.gas=25;f.focus=49.99f;require(!resistance(g).right,"Drive available below 50 focus");
    f.focus=50;g.prefs.vibration=0;require(quiet(),"opt out ignored");
    g.prefs.vibration=1;g.interrupt();require(quiet(),"paused game held trigger");
}
#ifdef __APPLE__
void reconnect(){
    using namespace RoundPadDetail;
    for(auto key:{&FState::cross,&FState::circle,&FState::options}){
        Game g;g.page=Page::Opening;g.age=1.357f;
        g.playStation=g.padMode=true;
        FRoundPad pad;
        auto poll=[&]{
            Controls c;
            pad.Native(c,g,.016f);
            if(pad.Interrupted()){g.interrupt();return Controls{};}
            g.advance(Game::step,c);
            return c;
        };
        attached=true;state={};poll();
        g.interrupt();
        attached=false;poll();poll();
        require(g.page==Page::Pause&&!pad.Interrupted(),"disconnect toggled pause or repeated loss");
        attached=true;state.*key=true;
        require(!poll().pressed&&!poll().pressed&&g.page==Page::Pause,"held button resumed");
        state.*key=false;poll();state.*key=true;
        require(poll().pressed&&g.page==Page::Opening,"fresh button did not resume");
        state={};poll();g.interrupt();pad.Suspend();state.*key=true;
        require(!poll().pressed&&g.page==Page::Pause,"focus return invented an edge");
    }
    FRoundPad pad;
    Game game;game.page=Page::Ring;game.padMode=game.playStation=true;
    game.bout.clock=.52f;game.bout.fighter[0].focus=80;
    state={};attached=true;Controls c;pad.Native(c,game,.01f);
    pad.Feedback(game,true);
    require(leftEffect>0&&rightEffect>0,"fake adapter missed the trigger values");
    pad.Feedback(game,false);
    require(!leftEffect&&!rightEffect,"focus loss retained motor request");
    attached=false;pad.Native(c,game,.01f);
    require(pad.Interrupted(),"active pad loss not reported");
}
#endif

void chevrons(const char* file){
    Press ui;std::ifstream fonts(file,std::ios::binary);
    require(bool(fonts.read(reinterpret_cast<char*>(&ui.fonts),sizeof ui.fonts)),"font metrics");
    for(int mode=0;mode<2;++mode)for(int wide=0;wide<2;++wide){
        Game g;g.prefs.hud=mode;
        auto click=[&](int index,float side){
            g.selection=index;
            ui.frame(g,wide?2560:1280,wide?1080:800);
            for(auto spot:g.hotspots)if(spot.token==index){
                require(spot.split>spot.rect.x+.70f*spot.rect.w,"arrows lack a shared center");
                Controls c;c.pressed=Mouse;
                c.pointerX=spot.split+side*.16f*(spot.rect.w-20);c.pointerY=spot.rect.y+spot.rect.h*.5f;
                g.advance(Game::step,c);return;
            }
            require(false,"no adjustable hit box");
        };
        g.page=Page::Options;g.prefs.music=55;
        click(3,-1);require(g.prefs.music==50,"music left chevron increased volume");
        click(3,1);require(g.prefs.music==55,"music right chevron failed");
        g.page=Page::Exhibition;click(2,-1);
        require(g.pattern==Practice::OneTwo,"rules left chevron");
        click(2,1);require(g.menu()[2].detail=="Three rounds","rules right chevron");
        click(2,-1);g.page=Page::Pause;g.pauseHome=Page::Ring;g.exhibition=g.bout.practice=true;
        click(4,-1);require(g.pattern==Practice::Kick,"drill left chevron");
        click(4,1);require(g.pattern==Practice::OneTwo,"drill right chevron");
    }
}
}
int main(int argc,char** argv){
    for(auto p:{Page::Opening,Page::Morning,Page::AfterBell,Page::Ring,Page::Lesson,
                Page::District,Page::Gym,Page::Walkout,Page::Break})interrupted(p);
    quietMenus();triggerWindow();
#ifdef __APPLE__
    reconnect();
#endif
    require(argc==2,"missing Press.bin");chevrons(argv[1]);
    std::puts("Focus, overlay, queued input, trigger timing and menu arrows passed");
}
