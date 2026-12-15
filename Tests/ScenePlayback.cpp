#include "RoundGame.h"
#include "Press.h"
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <fstream>
using namespace siraj;
static int checks=0;
static void check(bool ok,const char* message){
    if(!ok){std::fprintf(stderr,"scene failure: %s\n",message);std::exit(1);}
    ++checks;
}
static void post(Game& g,uint32_t buttons=0){
    Controls c;c.pressed=buttons;c.held=buttons;g.tick(c);
}
static void waitFrames(Game& g,int n){
    for(int i=0;i<n;++i)post(g);
}
static void click(Game& g,float x,float y){
    Controls c;c.pressed=Mouse;c.pointerX=x;c.pointerY=y;
    g.tick(c);
}
static void checkPaused(Game& g){
    Page start=g.page;
    post(g,PauseGame);
    check(g.page==Page::Pause&&g.scenePage()==start,"did not pause on shot");
    auto v=g.shot();float time=g.sceneAge();float jaw=g.jawWeight();
    waitFrames(g,600);
    check(g.sceneAge()==time&&g.jawWeight()==jaw&&len(g.shot().eye-v.eye)<1e-6f,"shot moved in pause");
    post(g,South);post(g,Accept);
    check(g.page==Page::Guide&&g.scenePage()==start,"guide lost scene");
    for(int i=0;i<3;++i)post(g,East);
    check(g.guide==3,"harbor guide unreachable");
    post(g,ReturnTo);post(g,ReturnTo);
    check(g.page==start&&time==g.age&&len(g.shot().eye-v.eye)<1e-6f,"resume jumped");
}
// Synthetic completed records exercise both sides of the exact rent cutoff.
// Season separately earns all four outcomes and reloads the two disk slots.
static void replayEnding(Press& press,int branch){
    Game fixture;
    fixture.career.has=fixture.career.completed=true;
    fixture.career.night=fixture.career.attempts=nights;
    fixture.career.cash=branch<2?rent-1:rent;
    fixture.career.wins=branch&1;
    fixture.career.record=(branch&1)<<(nights-1);
    fixture.prefs.hud=fixture.prefs.contrast=1;
    const auto snapshot=fixture.serialize();
    Game g;
    check(g.restore(snapshot),"completed record rejected");
    check(g.menu().front().name=="LAST CHAPTER","completed title action");
    post(g,Use);
    check(g.page==Page::AfterBell&&g.hall.lastMorning==branch&&g.story==0,
          "last chapter on the rent boundary");
    const int partner=branch==1?2:1;
    const char* location=branch==0?"BAYSIDE STATION":branch==1?"ABOVE THE BAKERY":"TIDEWAY GYM";
    check(g.lastPartner()==partner&&std::string_view(g.lastPlace())==location,"wrong ending cast or location");

    // Use window pixels at 16:10, including the vertical offset of the HUD.
    auto pointer=[&](float x){
        press.frame(g,1280,800);
        auto point=press.toGame(x,712);
        click(g,point.x,point.y);
    };
    pointer(310);
    waitFrames(g,1500);
    check(g.holdDialogue&&g.story==0&&g.page==Page::AfterBell,"ending mouse hold");
    pointer(984);
    waitFrames(g,80);
    check(g.story==1&&g.speaker()==partner,"ending mouse next");
    pointer(125);
    check(g.page==Page::Pause&&g.scenePage()==Page::AfterBell,"ending mouse pause");
    g.makeView();
    auto eye=g.camera.eye;
    float age=g.sceneAge(),jaw=g.jawWeight();
    post(g,South);post(g,South);post(g,Accept);
    check(g.page==Page::Options&&g.scenePage()==Page::AfterBell,"settings lost ending");
    waitFrames(g,600);
    post(g,ReturnTo);post(g,ReturnTo);
    g.makeView();
    check(g.page==Page::AfterBell&&g.holdDialogue&&g.story==1&&g.sceneAge()==age&&
          g.jawWeight()==jaw&&len(g.camera.eye-eye)<1e-6f,"settings moved the held shot");
    pointer(1114);
    check(g.page==Page::Epilogue&&!g.holdDialogue&&g.story==3,"ending mouse skip");
    post(g,ReturnTo);
    check(g.page==Page::Title&&!g.worldLive,"ending did not release the set");

    post(g,Accept);
    for(int shot=0;shot<3;++shot){
        check(g.page==Page::AfterBell&&g.story==shot&&g.speaker()==(shot==0?-1:shot==1?partner:0),
              "automatic replay skipped a line or changed speaker");
        g.drawScene(16.f/9);
        const bool onCamera=shot!=0||branch==0;
        check(g.faces[0].visible==onCamera&&g.faces[partner].visible==onCamera,"insert or dialogue cast");
        for(int i=0;i<1500&&g.page==Page::AfterBell&&g.story==shot;++i)post(g);
    }
    check(g.page==Page::Epilogue&&g.serialize()==snapshot&&!g.careerDirty&&!g.configDirty&&
          g.saveVersion==0,"replay changed completion or queued a write");
    post(g,ReturnTo);post(g,South);post(g,Accept);
    check(g.page==Page::Overwrite&&g.serialize()==snapshot,"new career bypassed confirmation");
    post(g,South);post(g,Accept);
    check(g.page==Page::Opening&&g.hall.lastMorning<0&&!g.career.completed&&!g.holdDialogue,
          "new career retained the final scene");
}
int main(int argc,char** argv){
    check(argc==2,"provide path to Press.bin");
    Press press;
    std::ifstream stream(argv[1],std::ios::binary);
    check(bool(stream.read(reinterpret_cast<char*>(&press.fonts),sizeof press.fonts)),"font load");
    Game g;g.startCareer();waitFrames(g,125);checkPaused(g);
    press.frame(g,1920,1080);
    click(g,464,1008);check(g.holdDialogue,"mouse hold");
    waitFrames(g,1800);
    check(g.story==0&&g.page==Page::Opening,"held line advanced");
    Pose lead,partner;
    for(int i=0;i<480;++i){
        g.positionCast(lead,partner);
        check(lead.move==Move::Intro&&lead.t>=.72f,"loose tape reappeared during a held line");
        post(g);
    }
    press.frame(g,1280,720);click(g,1476,1008);check(g.story==1,"mouse next");
    press.frame(g,1920,1080);click(g,1671,1008);check(g.page==Page::Morning,"mouse skip");
    post(g,LightHit);check(!g.holdDialogue,"auto disabled");
    post(g,ReturnTo);check(g.page==Page::Gym,"scene skip");
    g.startCareer();
    for(int i=0;i<3;++i){
        check(g.page==Page::Opening&&g.story==i,"wrong auto progression");
        V start=g.shot().eye;
        waitFrames(g,int(60*g.shotDuration()));
        check(len(start-g.shot().eye)>.035f,"stationary camera");
        g.drawScene(16.f/9);
        check(i==1?!g.faces[0].visible:g.faces[0].visible,"actor on insert");
        check((i==2)==g.faces[1].visible,"Ren appearance");
        for(int j=0;j<1500&&g.page==Page::Opening&&g.story==i;++j)post(g);
    }
    for(int day=0;day<6;++day){
        g.career.night=day;g.morning();g.prefs.hud=day%2;
        for(int i=0;i<2;++i){
            waitFrames(g,123);checkPaused(g);
            g.drawScene(16.f/9);
            int id=g.morningCast();
            check(g.faces[0].visible&&g.faces[id].visible,"speaking pair incomplete");
            check(g.speaker()==(i?0:id),"wrong actor speaking");
            check(g.jawWeight()>=0&&g.jawWeight()<.2f,"mouth movement range");
            press.frame(g,1920,1080);
            check(press.points.size()>60&&g.hotspots.size()==4,"missing viewer controls");
            for(int j=0;j<1800&&g.page==Page::Morning&&g.story==i;++j)post(g);
        }
        check(g.page==Page::Gym&&g.career.classes()==0,"bad scene exit");
    }
    for(int i=0;i<4;++i)replayEnding(press,i);
    std::printf("%d scene checks passed across the opening, six mornings and four endings\n",checks);
}
