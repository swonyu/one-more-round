#include "RoundGame.h"
#include "Press.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>

using namespace siraj;
namespace {
void check(bool ok,const char* what){
    if(!ok){std::fprintf(stderr,"Sunday: %s\n",what);std::exit(1);}
}
void tap(Game& g,uint32_t key=0,bool pad=false){
    Controls input;
    input.pressed=input.held=key;input.pad=pad;input.playStation=pad;
    g.tick(input);
}
void click(Press& p,Game& g,int token){
    Controls hover;hover.mouseMoved=true;hover.pointerX=5;hover.pointerY=5;g.tick(hover);
    p.frame(g,1280,800);
    for(auto it=g.hotspots.rbegin();it!=g.hotspots.rend();++it)if(it->token==token){
        const auto box=it->rect;
        const auto xy=p.toGame(p.left+(box.x+.5f*box.w)*p.scale,p.top+(box.y+.5f*box.h)*p.scale);
        Controls c;c.pointerX=xy.x;c.pointerY=xy.y;c.pressed=Mouse;g.tick(c);return;
    }
    check(false,"missing mouse target");
}
void reach(Game& g,Place target){
    for(int i=0;i<9000&&g.street.assisted;++i)tap(g);
    check(g.page==Page::District&&g.street.near==target&&!g.street.assisted,"walking to doorway");
}
void startRun(Game& g){
    tap(g,Quick3,true);reach(g,Place::Lookout);tap(g,Use,true);
    check(g.page==Page::Visit&&g.menu().front().name=="RUN THE QUAY","lookout");
    tap(g,Accept,true);
    check(g.street.timed()&&g.street.marked&&!g.street.assisted,"start roadwork");
}
int finishRun(Game& g){
    for(int i=0;g.street.timed()&&i<20000;++i){
        check(g.street.marked&&!g.street.assisted,"timed route");
        V d=unit(g.street.waypoint()-g.walking);
        Controls c;c.pad=true;c.held=Dash;
        c.axisX=dot(d,right(g.viewAngle));c.axisY=dot(d,fwd(g.viewAngle));
        g.tick(c);
    }
    check(!g.street.timed()&&g.street.resultTime>0&&!g.street.earnedStamina,"Sunday run reward");
    check(g.street.lastHundredths>2000&&g.street.race==int(Outing::gates.size()),"finish four gates");
    return g.street.lastHundredths;
}
void replay(Press& p,int branch){
    Game fixture;
    auto& c=fixture.career;
    c.has=c.completed=true;c.night=c.attempts=nights;
    c.cash=branch<2?rent-1:rent;c.wins=branch&1;c.record=c.wins<<(nights-1);
    // Cover both untouched errands and a completed record with an existing best.
    if(branch&1){c.favors=0x15;c.receipts=0x2a;c.runDays=0x21;c.bestRun=60000;}
    fixture.prefs.hud=fixture.prefs.contrast=branch>>1;fixture.prefs.hints=branch&1;
    const auto save=fixture.serialize();
    Game g;
    check(g.restore(save),"load final career");
    auto unchanged=[&]{
        check(g.serialize()==save&&!g.careerDirty&&!g.configDirty&&g.saveVersion==0,"save changed or write queued");
    };
    tap(g,Accept);tap(g,ReturnTo);
    const auto menu=g.menu();
    check(g.page==Page::Epilogue&&menu.size()==3&&menu[0].name=="CREDITS"&&
          menu[1].name=="MAIN MENU"&&menu[2].name=="WALK THE HARBOR","ending choices");
    p.frame(g,1920,1080);
    check(g.hotspots.size()==3,"ending mouse choices");
    for(int i=0;i<3;++i){
        auto box=g.hotspots[i].rect;
        check(box.y==794+66*i&&box.y+box.h<=1080,"ending layout");
    }
    tap(g,Accept);check(g.page==Page::Credits,"original credits");
    tap(g,ReturnTo);check(g.page==Page::Epilogue&&g.selection==0,"credits return");
    if(branch==0)click(p,g,2);
    else{tap(g,North,true);tap(g,Accept,true);}
    check(g.sunday()&&g.page==Page::District&&!g.street.late&&g.worldLive&&!g.harborBest(),"start walk");
    g.drawScene(16.f/9);
    auto eye=g.camera.eye;
    for(int i=0;i<60;++i)tap(g,TurnRight);
    g.makeView();
    check(len(g.camera.eye-eye)>.1f&&g.street.elapsed>.49f,"camera or crowd clock stopped");
    tap(g,ViewHelp);p.frame(g,1280,720);tap(g,East);
    check(g.page==Page::Guide&&g.menu().front().name=="CLOSE","harbor help");
    tap(g,Accept);check(g.page==Page::District,"leave help");
    click(p,g,1);
    check(g.page==Page::Chart&&g.menu().size()==11,"mouse map");
    for(auto& row:g.menu())check(row.detail.empty()||row.detail=="ROADWORK","campaign label on map");
    click(p,g,1);check(g.street.marked&&!g.street.assisted,"mouse mark");
    click(p,g,2);check(g.street.assisted,"mouse walk");
    tap(g,North);check(!g.street.assisted&&g.street.marked,"manual override");
    std::set<Place> seen;
    for(int row=0;row<int(Place::Count);++row){
        tap(g,Straight,true);check(g.page==Page::Chart,"pad map");
        for(int j=0;j<12&&g.selection!=row;++j)tap(g,South,true);
        Place site=g.orderStop(row);
        check(g.selection==row&&site!=Place::Count&&seen.insert(site).second,"map destinations");
        p.frame(g,1920,1080);tap(g,LightHit,true);reach(g,site);
        click(p,g,0);
        auto options=g.menu();
        check(g.page==Page::Visit&&g.sunday()&&options.size()==(site==Place::Lookout?2:1)&&
              options.back().name=="BACK TO THE STREET","doorway leaked campaign interaction");
        click(p,g,int(options.size())-1);
        check(g.page==Page::District&&g.sunday()&&!g.street.timed(),"back from visit");
        unchanged();
    }
    startRun(g);tap(g,PauseGame);
    auto elapsed=g.street.elapsed;
    double clock=g.street.clock;
    for(int i=0;i<240;++i)tap(g);
    check(g.page==Page::Pause&&g.street.clock==clock&&g.street.elapsed==elapsed,"timers during pause");
    tap(g,ReturnTo);tap(g,Quick1);tap(g,LightHit);
    check(g.street.timed()&&!g.street.assisted&&g.street.target==g.street.gate(),"race shortcut");
    tap(g,TabNext);check(g.menu().back().name=="STOP ROADWORK","stop control");
    click(p,g,int(Place::Count));
    check(g.page==Page::District&&!g.street.timed()&&!g.street.marked&&!g.harborBest(),"cancel run");
    startRun(g);
    int first=finishRun(g);
    check(g.harborBest()==first&&g.street.personalBest,"first Sunday time");
    p.frame(g,1280,800);unchanged();
    startRun(g);
    for(int i=0;i<720;++i)tap(g);
    check(finishRun(g)>first&&g.harborBest()==first&&!g.street.personalBest,"slower lap replaced best");
    p.frame(g,1280,800);unchanged();
    startRun(g);
    click(p,g,3);
    check(g.page==Page::Pause&&g.menu()[3].name=="BACK TO THE ENDING","pause exit");
    click(p,g,1);click(p,g,0);check(g.page==Page::Pause,"help lost pause");
    click(p,g,2);tap(g,ReturnTo);check(g.page==Page::Pause,"settings lost pause");
    if(branch&1){tap(g,South,true);tap(g,Accept,true);}else click(p,g,3);
    check(g.page==Page::Epilogue&&g.selection==2&&!g.outside&&g.story==3&&g.hall.lastMorning==branch&&
          !g.street.timed()&&!g.street.sundayBest&&g.worldLive,"restore ending while running");
    g.drawScene(16.f/9);unchanged();
    tap(g,Accept);check(g.sunday()&&!g.harborBest(),"session best leaked");
    tap(g,Quick2);reach(g,Place::Noodles);
    tap(g,Quick4);reach(g,Place::Station);
    tap(g,Quick5);reach(g,Place::Arena);
    tap(g,PauseGame);tap(g,North);tap(g,Accept);
    check(g.page==Page::Title&&!g.outside&&!g.worldLive&&g.menu().front().name=="LAST CHAPTER","pause to title");
    tap(g,Accept);tap(g,ReturnTo);tap(g,South);tap(g,Accept);
    check(g.page==Page::Title&&!g.worldLive,"original main menu");
    unchanged();
    // Settings on the same screen still work, but only preferences may change.
    if(branch==3){
        tap(g,Accept);tap(g,ReturnTo);tap(g,North);tap(g,Accept);tap(g,PauseGame);
        click(p,g,2);tap(g,East);
        fixture.prefs.difficulty=2;
        check(g.sunday()&&g.configDirty&&!g.careerDirty&&g.saveVersion==1&&
              g.serialize()==fixture.serialize(),"settings modified the completed career");
    }
    std::printf("Sunday ending %d: 10 visits, cancel and two runs, best %d hundredths, save identical\n",branch,first);
}
} // namespace
int main(int argc,char** argv){
    check(argc==2,"provide Content/Runtime/Press.bin");
    Press p;std::ifstream stream(argv[1],std::ios::binary);
    check(bool(stream.read(reinterpret_cast<char*>(&p.fonts),sizeof p.fonts)),"font data");
    for(int branch=0;branch<4;++branch)replay(p,branch);
    Game g;g.startCareer();g.career.night=nights-1;g.enterGym(true);tap(g,TabNext);
    check(!g.sunday()&&g.visit().place==Place::Station&&g.venueStop()==Place::Arena,"normal final day");
    tap(g,Quick2);reach(g,Place::Station);tap(g,Use);tap(g,Accept);
    check(g.career.helped(nights-1)&&g.careerDirty,"final day favor");
    tap(g,ReturnTo);tap(g,Quick5);reach(g,Place::Arena);tap(g,Use);
    check(g.page==Page::Card,"normal fight poster");
    tap(g,ReturnTo);tap(g,Quick1);reach(g,Place::Gym);tap(g,Use);
    check(!g.outside&&g.page==Page::Gym,"normal return to gym");
}
