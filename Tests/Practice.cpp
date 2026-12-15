// Drive the shared controls at 120 Hz. Optional argument: Content/Runtime.
#include "RoundGame.h"
#include "Press.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace {
using namespace siraj;
void check(bool ok,const char* message){
    if(!ok){std::fprintf(stderr,"Practice failed: %s\n",message);std::exit(1);}
}
void input(Game& g,uint32_t press=0,uint32_t held=0){
    Controls c;c.pressed=press;c.held=held|press;
    g.advance(Game::step,c);
}
void waitTicks(Game& g,int count,uint32_t held=0){
    for(int i=0;i<count;++i)input(g,0,held);
}
void clickRow(Game& g,Press& ui,int row,float side){
    ui.frame(g,1280,800);
    for(auto spot:g.hotspots)if(spot.token==row){
        Controls c;c.pressed=Mouse;
        c.pointerX=spot.rect.x+spot.rect.w*side;c.pointerY=spot.rect.y+spot.rect.h*.5f;
        g.advance(Game::step,c);return;
    }
    check(false,"missing menu click target");
}
void exhibition(Game& g){
    if(g.career.has)input(g,South);
    input(g,South);input(g,Accept);
    check(g.page==Page::Exhibition&&g.selection==3&&g.menu().size()==5,"exhibition start index");
    input(g,North);
    check(g.menu()[2].name=="RULES"&&g.menu()[2].detail=="Three rounds","default rules");
}
void enterRing(Game& g){
    input(g,South);input(g,Accept);
    check(g.page==Page::Walkout,"start exhibition");
    input(g,PauseGame);
    check(g.menu().size()==5&&!g.practicePause(),"practice switch during walkout");
    input(g,ReturnTo);input(g,Accept);
    check(g.page==Page::Ring&&g.bout.remaining==75,"opening clock");
}
void practiceMenu(Game& g){
    input(g,PauseGame);
    check(g.practicePause()&&g.menu().size()==6&&g.menu()[3].name=="RESTART BOUT"
          &&g.menu()[4].name=="PRACTICE"&&g.menu()[5].name=="MAIN MENU","pause rows");
    input(g,North);input(g,North);
    check(g.selection==4,"practice row focus");
}
void mainMenu(Game& g){
    input(g,PauseGame);input(g,North);input(g,Accept);
    check(g.page==Page::Title&&!g.trainingMode&&!g.bout.practice&&g.pattern==Practice::Free,"practice leaked to title");
}
void idle(Game& g,int drill){
    auto& p=g.bout.fighter[0];auto& o=g.bout.fighter[1];
    int first=o.thrown,last=0,revived=0,shortGaps=0,afterDown=0;
    const int landed=o.landed;
    for(int t=1;t<=90*120;++t){
        const int before=o.thrown;const float hp=p.hp;
        const V start=o.pos;
        input(g);
        check(g.page==Page::Ring&&g.bout.practice&&g.bout.remaining==75&&g.bout.winner<0,"drill timed out");
        check(len(o.pos-start)<.12f&&std::abs(o.pos.x)<=3.521f&&std::abs(o.pos.y)<=3.521f,"invalid partner movement");
        if(hp<p.hp){
            if(!revived)afterDown=o.landed;
            ++revived;
        }
        if(o.thrown==before)continue;
        const int expected=drill==4?(before-first)%2:drill;
        check(o.technique==expected,"partner used the wrong attack");
        const int gap=t-last;
        if(last&&drill==4&&expected==1){
            check(gap>=45,"cross arrived too early");
            if(gap<120)++shortGaps;
        }else check(gap>=(last?135:96),"missing recovery or warning");
        last=t;
    }
    check(o.thrown-first>=32&&o.landed-landed>=o.thrown-first-1,"idle player out of reach");
    check(revived>0&&o.landed>afterDown,"drill stopped after a down");
    if(drill==4)check(shortGaps>=12,"one-two lost its rhythm");
    std::printf("%s: %d thrown, %d landed, %d health resets\n",g.rulesName(),o.thrown-first,o.landed-landed,revived);
}
void respond(Game& g,Press* ui){
    auto& p=g.bout.fighter[0];auto& o=g.bout.fighter[1];
    practiceMenu(g);
    if(ui)clickRow(g,*ui,4,.2f);else input(g,West);
    check(g.menu()[4].detail=="Repeat kick","reverse pause cycle");
    input(g,North);input(g,Accept);
    check(g.page==Page::Ring&&!o.thrown&&g.age==0&&g.bout.actionTime==0&&o.hp==o.maxHp&&p.hp==p.maxHp
        &&g.pattern==Practice::Kick,"restart changed rules or retained prior stats");
    for(int i=0;i<12*120&&p.slips<3;++i){
        bool evade=o.attack()&&!o.contact&&o.time+.03f>=o.duration*contactPhases[o.technique];
        input(g,evade?uint32_t(Slip):0);
    }
    check(p.slips==3&&p.hp==p.maxHp,"slips did not avoid kicks");
    waitTicks(g,8*120,Cover);
    check(p.guards>=3,"cover failed to block repeated attacks");
    for(int i=0;i<480&&(!o.attack()||o.contact);++i)input(g);
    check(o.attack()&&!o.contact,"no pending kick to interrupt");
    auto player=p;auto partner=o;
    float elapsed=g.bout.actionTime;
    practiceMenu(g);input(g,West);waitTicks(g,180);
    check(g.pattern==Practice::Hook&&!o.attack()&&g.bout.actionTime==elapsed,"pause did not cancel pending kick");
    input(g,North);input(g,North);input(g,Accept);
    check(g.page==Page::Options,"settings lost during practice");
    int difficulty=g.prefs.difficulty;
    input(g,East);check(g.prefs.difficulty!=difficulty,"difficulty adjustment failed");
    input(g,West);input(g,ReturnTo);
    check(g.practicePause()&&g.selection==2&&g.pattern==Practice::Hook&&g.bout.actionTime==elapsed,
          "settings changed the drill or unfroze practice");
    check(p.hp==player.hp&&p.gas==player.gas&&p.guards==player.guards&&p.slips==player.slips&&p.focus==player.focus
        &&o.hp==partner.hp&&o.gas==partner.gas&&o.thrown==partner.thrown&&o.landed==partner.landed,"switch reset stats");
    input(g,ReturnTo);waitTicks(g,90);
    check(p.hp==player.hp&&o.thrown==partner.thrown,"old attack landed on resume");
    waitTicks(g,3*120);
    check(o.lastStrike==2&&o.landed>partner.landed,"new pattern did not take effect");
    practiceMenu(g);input(g,West);input(g,West);input(g,West);input(g,West);
    check(g.pattern==Practice::OneTwo&&g.trainingMode,"pause included the timed match");
    input(g,East);input(g,ReturnTo);
    const int attacks=o.thrown;
    waitTicks(g,4*120);
    check(g.pattern==Practice::Free&&o.thrown==attacks&&o.speed==0,"free practice still attacking");
    for(int i=0;i<18*120;++i){
        bool close=len(o.pos-p.pos)<1.18f;
        input(g,close&&!p.busy()?uint32_t(Straight):0,close?0:uint32_t(East));
    }
    check(p.landed>=14&&o.hp>0&&g.page==Page::Ring&&o.thrown==attacks,"player attacks or partner recovery failed");
}
void career(Game& g){
    input(g,Accept);input(g,ReturnTo);input(g,ReturnTo);
    check(g.page==Page::Gym,"new career");
    mainMenu(g);
    auto saved=g.serialize();const int writes=g.saveVersion;
    exhibition(g);input(g,West);enterRing(g);waitTicks(g,10*120);
    check(g.bout.fighter[1].landed>2,"practice with existing career");
    mainMenu(g);
    check(g.serialize()==saved&&g.saveVersion==writes,"practice wrote career rewards or attempts");
    input(g,Accept);input(g,Quick5);
    for(int i=0;i<3500&&g.page==Page::Gym;++i)input(g);
    check(g.page==Page::Card,"career fight card");
    input(g,Accept);input(g,Accept);waitTicks(g,240);
    check(g.page==Page::Ring&&!g.exhibition&&!g.bout.practice&&g.bout.remaining<74&&g.career.attempts==1,"career inherited practice");
    input(g,PauseGame);
    check(g.menu().size()==5&&!g.practicePause(),"practice available in career");
}
}
int main(int argc,char** argv){
    Game g;Press ui;
    if(argc>1){
        const std::string root=argv[1];
        std::ifstream motion(root+"/Motion.bin",std::ios::binary);
        std::vector<unsigned char> bytes(std::istreambuf_iterator<char>{motion},{});
        check(g.captures.load(bytes.data(),bytes.size()),"motion capture");
        std::ifstream fonts(root+"/Press.bin",std::ios::binary);
        check(bool(fonts.read(reinterpret_cast<char*>(&ui.fonts),sizeof ui.fonts)),"font metrics");
    }
    exhibition(g);
    const char* labels[]={"Free practice","Repeat jab","Repeat cross","Repeat hook","Repeat kick","One-two","Three rounds"};
    for(auto name:labels){input(g,East);check(g.menu()[2].detail==name,"rules cycle");}
    input(g,West);check(g.pattern==Practice::OneTwo,"reverse wrap");
    input(g,Accept);enterRing(g);waitTicks(g,480);
    check(!g.bout.practice&&g.bout.remaining<73&&g.bout.round==1,"three rounds no longer timed");
    mainMenu(g);exhibition(g);
    if(argc>1)clickRow(g,ui,2,.8f);else input(g,Accept);
    enterRing(g);auto& partner=g.bout.fighter[1];const V mark=partner.pos;
    waitTicks(g,80*120);
    check(g.bout.practice&&g.bout.remaining==75&&!partner.thrown&&len(mark-partner.pos)==0,"stationary practice changed");
    for(int drill=0;drill<5;++drill){
        practiceMenu(g);input(g,drill?East:Accept);input(g,ReturnTo);
        idle(g,drill);
    }
    respond(g,argc>1?&ui:nullptr);mainMenu(g);career(g);
    std::puts("Practice controls, recovery, defense, switching, restart and career isolation passed");
}
