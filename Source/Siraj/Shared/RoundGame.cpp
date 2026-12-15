#include "RoundGame.h"
#include <charconv>
#include <sstream>
#include <locale>
namespace siraj {
// An interruption is never a toggle. A press queued between fixed steps must
// neither confirm a menu choice nor skip a line when the player comes back.
void Game::interrupt(){
    pending=0;pendingLook=0;
    switch(page){
        case Page::Gym:case Page::District:case Page::Lesson:case Page::Ring:
        case Page::Opening:case Page::Morning:case Page::AfterBell:
        case Page::Walkout:case Page::Break:
            pauseHome=page;returnPage=Page::Pause;switchTo(Page::Pause);
            break;
        default:break;
    }
}
void Game::advance(double seconds,Controls input){
    if(!std::isfinite(seconds)||seconds<0)seconds=0;
    accumulator+=std::min(seconds,.12);
    pending|=input.pressed;pendingLook+=input.lookX;
    bool first=true;
    while(accumulator>=step){
        Controls sample=input;
        sample.pressed=first?pending:0;sample.lookX=first?pendingLook:0;
        sample.mouseMoved=first&&input.mouseMoved;
        if(first){pending=0;pendingLook=0;}
        tick(sample);
        accumulator-=step;first=false;
    }
}
void Game::tick(const Controls& input){
    global+=step;age+=step;blink+=step;menuTween=std::max(0.f,menuTween-step);
    toastTime=std::max(0.f,toastTime-step);savedTime=std::max(0.f,savedTime-step);
    if(input.pressed||input.mouseMoved||input.pad){
        padMode=input.pad;
        if(input.pad)playStation=input.playStation;
    }
    if(input.mouseMoved||input.tap(Mouse)){cursorX=input.pointerX;cursorY=input.pointerY;mouseMode=true;}
    else if(input.pressed||input.pad)mouseMode=false;
    if(!paused() && page!=Page::Break)sceneTime+=step;
    const bool action=page==Page::Ring||page==Page::Gym||page==Page::District||page==Page::Lesson;
    if(!action){navigate(input);return;}
    if(input.tap(PauseGame|ReturnTo)){
        pauseHome=page;returnPage=Page::Pause;switchTo(Page::Pause);sound(Sound::Back);return;
    }
    if(input.tap(ViewHelp)){
        returnPage=page;priorSelection=0;guide=0;switchTo(Page::Guide);sound(Sound::PageTurn);return;
    }
    if(page==Page::Gym)walk(input);else if(page==Page::District)stroll(input);else if(page==Page::Lesson)train(input);else fight(input);
}
static uint32_t digest(const std::string& bytes){
    uint32_t h=0xffffffffu;
    for(unsigned char b:bytes){
        h^=b;
        for(int i=0;i<8;++i)h=(h>>1)^((0u-(h&1u))&0xedb88320u);
    }
    return ~h;
}
std::string Game::serialize()const{
    auto& p=prefs;auto& c=career;
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s<<"OMR6 "<<p.difficulty<<' '<<p.music<<' '<<p.effects<<' '<<p.quality<<' '<<p.audio3D<<' '<<p.shake<<' '<<p.hints<<' '<<p.fullscreen<<' '<<p.contrast<<' '<<p.hud<<' '<<p.vibration<<' '<<p.promptStyle
     <<' '<<c.has<<' '<<c.completed<<' '<<c.night<<' '<<c.cash<<' '<<c.classMask;
    for(int value:c.marks)s<<' '<<value;
    for(int value:c.taught)s<<' '<<value;
    s<<' '<<c.bought<<' '<<c.wins<<' '<<c.kos<<' '<<c.students<<' '<<c.bestCombo<<' '<<c.perfects<<' '<<c.attempts<<' '<<c.record<<' '<<c.feesToday<<' '<<c.lastPay<<' '<<c.lastBonus
     <<' '<<c.favors<<' '<<c.receipts<<' '<<c.runDays<<' '<<c.bestRun;
    auto plain=s.str();return plain+"#"+std::to_string(digest(plain))+"\n";
}
bool Game::restore(const std::string& bytes){
    if(bytes.size()>2048||bytes.size()<32||(bytes.rfind("OMR4 ",0)!=0&&bytes.rfind("OMR5 ",0)!=0&&bytes.rfind("OMR6 ",0)!=0))return false;
    const size_t end=bytes.find('#');if(end==std::string::npos)return false;
    std::string plain=bytes.substr(0,end);
    if(bytes.substr(end)!="#"+std::to_string(digest(plain))+"\n")return false;
    Preferences p{};Career c{};
    std::istringstream in(plain.substr(5));in.imbue(std::locale::classic());
    in>>p.difficulty>>p.music>>p.effects>>p.quality>>p.audio3D>>p.shake>>p.hints>>p.fullscreen>>p.contrast>>p.hud>>p.vibration;
    if(bytes[3]>='5')in>>p.promptStyle;
    in>>c.has>>c.completed>>c.night>>c.cash>>c.classMask;
    for(int& value:c.marks)in>>value;
    for(int& value:c.taught)in>>value;
    in>>c.bought>>c.wins>>c.kos>>c.students>>c.bestCombo>>c.perfects>>c.attempts>>c.record>>c.feesToday>>c.lastPay>>c.lastBonus;
    if(bytes[3]=='6')in>>c.favors>>c.receipts>>c.runDays>>c.bestRun;
    if(in.fail()||!in.eof())return false;
    auto ok=[](int v,int endValue){return v>=0&&v<=endValue;};
    if(!ok(p.promptStyle,2)||!ok(p.difficulty,2)||!ok(p.music,100)||!ok(p.effects,100)||!ok(p.quality,3))return false;
    for(int value:{p.audio3D,p.shake,p.hints,p.fullscreen,p.contrast,p.hud,p.vibration})if(!ok(value,1))return false;
    if(!ok(c.night,nights)||c.completed!=(c.night==nights)||!ok(c.cash,1800)||!ok(c.classMask,7)||c.classes()>2)return false;
    const int played=c.has?(1<<std::min(nights,c.night+1))-1:0;
    if(!ok(c.favors,played)||!ok(c.receipts,played)||!ok(c.runDays,played)||(c.favors&c.receipts))return false;
    if(!ok(c.bestRun,360000)||(c.runDays!=0)!=(c.bestRun>0))return false;
    if(!ok(c.bought,7)||!ok(c.wins,c.night)||!ok(c.kos,c.wins)||!ok(c.students,c.night*2+c.classes())||!ok(c.bestCombo,2000)||!ok(c.perfects,144))return false;
    if(!ok(c.attempts,1000000)||!ok(c.record,(1<<c.night)-1)||!ok(c.feesToday,40)||!ok(c.lastPay,100)||!ok(c.lastBonus,10))return false;
    if(!c.has&&(c.night||c.classMask||c.students||c.bought))return false;
    int wins=0;for(int j=0;j<c.night;++j)wins+=(c.record>>j)&1;
    if(wins!=c.wins||(c.completed&&c.classMask!=0))return false;
    for(int value:c.marks)if(!ok(value,18))return false;
    for(int value:c.taught)if(!ok(value,18))return false;
    prefs=p;career=c;return true;
}
} // namespace siraj
