#include "RoundGame.h"
namespace siraj {
static const char* toggle(int value){return value?"On":"Off";}
const char* Game::rulesName()const{
    static constexpr const char* names[]={"Free practice","Repeat jab","Repeat cross","Repeat hook","Repeat kick","One-two"};
    static_assert(sizeof(names)/sizeof(*names)==int(Practice::Count));
    return trainingMode?names[int(pattern)]:"Three rounds";
}
Menu Game::menu()const{
    using Text=std::string;
    Menu result;
    auto row=[&](Text name,Text detail={},bool live=true){
        result.push_back({std::move(name),std::move(detail),int(result.size()),live});
    };
    switch(page) {
    case Page::Title:
        if(career.has)row(career.completed?"LAST CHAPTER":"CONTINUE",career.completed?"FINISHED":"DAY "+two(day()+1));
        row("NEW CAREER");row("EXHIBITION");row("HOW TO PLAY");row("SETTINGS");row("CREDITS");row("QUIT GAME");
        break;
    case Page::Overwrite:row("KEEP MY SAVE");row("START OVER");break;
    case Page::Morning:case Page::Opening:case Page::AfterBell:row("CONTINUE");break;
    case Page::ClassSelect:
        if(selectedPupil==0){row("FAST HANDS","Pressure");row("HOLD THE LINE","Counters");row("OPEN SPACE","Range");}
        if(selectedPupil==1){row("STEP & TURN","Footwork");}
        if(selectedPupil==2){row("READ THE ROOM","Defense");}
        row("BACK TO THE GYM");break;
    case Page::Grade:row("BACK TO THE GYM");break;
    case Page::Desk:
        for(int i=0;i<3;++i){
            bool owned=(career.bought&(1<<i))!=0;
            row(upgrades[i].name,owned?"Bought":cash(upgrades[i].price),!owned&&career.cash>=upgrades[i].price);
        }
        row("BACK TO THE GYM");break;
    case Page::Card:
        row("TAKE THE FIGHT");
        if(!outside)row("EXPLORE THE HARBOR");
        row(outside?"BACK TO THE STREET":"STAY AT THE GYM");break;
    case Page::Chart:case Page::Visit:return districtMenu();
    case Page::Break:row("NEXT ROUND");break;
    case Page::Verdict:
        if(exhibition){row("REMATCH");row("CHANGE OPPONENT");row("MAIN MENU");}
        else if(bout.winner==0){row("COLLECT PURSE",cash(contract().purse));}
        else{row("TRY AGAIN");row(day()==5?"ACCEPT THE RESULT":"TAKE SHOW MONEY",cash(contract().purse/4));}
        break;
    case Page::Receipt:row(career.completed?"SEE THE ENDING":"NEXT DAY");break;
    case Page::Epilogue:
        row("CREDITS");row("MAIN MENU");
        if(career.completed)row("WALK THE HARBOR");
        break;
    case Page::Exhibition:row("OPPONENT",athletes[exFoe].name);row("VENUE",venueLabel(Venue(exVenue)));
        row("RULES",rulesName());row("START");row("BACK");break;
    case Page::Pause:row("RESUME");row("HOW TO PLAY");row("SETTINGS");
        if(pauseHome==Page::Ring||pauseHome==Page::Break||pauseHome==Page::Walkout)row("RESTART BOUT");
        if(pauseHome==Page::Lesson)row("RESTART DRILL");
        if(practicePause())row("PRACTICE",rulesName());
        if(sunday())row("BACK TO THE ENDING");
        row("MAIN MENU");break;
    case Page::Options:{
        static const char* modes[]={"Story","Club","Champion"};
        static const char* quality[]={"Performance","Balanced","High","Ray tracing"};
        row("DIFFICULTY",modes[prefs.difficulty]);row("RENDERING",quality[prefs.quality]);row("FULLSCREEN",toggle(prefs.fullscreen));
        row("MUSIC",std::to_string(prefs.music)+"%");row("EFFECTS",std::to_string(prefs.effects)+"%");
        row("HEADPHONE 3D",toggle(prefs.audio3D));row("CAMERA SHAKE",toggle(prefs.shake));row("FIGHT HINTS",toggle(prefs.hints));
        row("HIGH CONTRAST",toggle(prefs.contrast));row("LARGE TEXT",toggle(prefs.hud));
        row("ADAPTIVE TRIGGERS",toggle(prefs.vibration));
        row("BUTTON ICONS",prefs.promptStyle==0?"Auto":prefs.promptStyle==1?"PlayStation":"Xbox");
        row("BACK");break;
    }
    case Page::Guide:
        if(sunday())row("CLOSE");
        else row(guide==3?"CLOSE":"NEXT PAGE",std::to_string(guide+1)+" / 4");
        break;
    case Page::Quit:row("CANCEL");row("QUIT GAME");break;
    case Page::Credits:row("BACK");break;
    default:break;
    }
    return result;
}
void Game::sound(Sound kind,float gain,float pitch){if(cues.size()<72)cues.push_back({kind,{},gain,pitch,false});}
void Game::emit(Sound kind,V p,float gain,float pitch){if(cues.size()<72)cues.push_back({kind,p,gain,pitch,true});}
void Game::notify(std::string text,float duration){notice=std::move(text);toastTime=duration;}
void Game::switchTo(Page next,int row){
    const bool returning=(page==Page::Pause&&next==pauseHome)
        ||(page==Page::Guide&&returnPage!=Page::Pause&&next==returnPage);
    if((next==Page::Pause||next==Page::Guide)&&!paused())frozenAge=age;
    prior=page;page=next;age=returning?frozenAge:0;selection=row;menuTween=.15f;hotspots.clear();
    if(next==Page::Title){
        if(outside)leaveStreet();
        exhibition=false;
        if(worldLive){hall.fixed=Mesh{};motion.clear();hall.lights.clear();hall.solids.clear();worldLive=false;++worldVersion;}
    }
    if(!exhibition){
        trainingMode=false;pattern=Practice::Free;
        if(bout.practice)bout={};
    }
    if(next==Page::Desk) {
        const auto items=menu();
        while(selection+1<int(items.size())&&!items[selection].enabled) ++selection;
    }
}
void Game::returnFromOverlay(){
    if(returnPage==Page::Pause)switchTo(Page::Pause,priorSelection);
    else if(returnPage==Page::Epilogue)switchTo(Page::Epilogue);
    else if(returnPage==Page::Gym||returnPage==Page::District||returnPage==Page::Ring||returnPage==Page::Lesson)switchTo(returnPage);
    else switchTo(Page::Title,priorSelection);
}
void Game::trigger(int token,int direction){
    const auto entries=menu();
    if(token<0||token>=int(entries.size())||!entries[token].enabled)return;
    const bool adjustPractice=practicePause()&&token==4;
    if(direction!=0&&page!=Page::Options&&page!=Page::Exhibition&&page!=Page::Guide&&!adjustPractice)return;
    const int d=direction?direction:1;
    auto overlayTo=[&](Page p){returnPage=page;priorSelection=selection;guide=0;switchTo(p);};
    if(page!=Page::Opening&&page!=Page::Morning&&page!=Page::AfterBell)sound(direction?Sound::Select:Sound::Confirm,.72f);
    switch(page) {
    case Page::Title:{
        if(career.has && token==0){resumeCareer();break;}
        int id=token-int(career.has);
        if(id==0){if(career.has||saveFailed)switchTo(Page::Overwrite);else startCareer();}
        if(id==1){exhibition=true;switchTo(Page::Exhibition,3);}
        if(id==2)overlayTo(Page::Guide);
        if(id==3)overlayTo(Page::Options);
        if(id==4)overlayTo(Page::Credits);
        if(id==5)overlayTo(Page::Quit);
        break;
    }
    case Page::Overwrite:if(token==0)switchTo(Page::Title);else startCareer();break;
    case Page::Opening:
        if(++story>=3)morning();else {age=0;sound(Sound::PageTurn,.46f);}
        break;
    case Page::AfterBell:
        if(++story>=3){holdDialogue=false;switchTo(Page::Epilogue);}
        else age=0;
        break;
    case Page::Morning:if(++story>=2)enterGym(true);else age=0;break;
    case Page::ClassSelect:
        if(token==int(entries.size())-1)enterGym(false);else startLesson(selectedPupil==0?token:selectedPupil+2);
        break;
    case Page::Grade:enterGym(false);break;
    case Page::Desk:
        if(token==3){enterGym(false);break;}
        if((career.bought&(1<<token))==0 && career.cash>=upgrades[token].price){
            career.cash-=upgrades[token].price;career.bought|=1<<token;
            sound(Sound::Coin);notify(std::string(upgrades[token].name)+" purchased");
            checkpoint();switchTo(Page::Desk,token+1);
        }
        break;
    case Page::Card:
        if(token==0)challenge();
        else if(outside)closeMap();
        else if(token==1)enterStreet();
        else enterGym(false);
        break;
    case Page::Visit:case Page::Chart:districtSelect(token);break;
    case Page::Break:beginRound(false);break;
    case Page::Verdict:
        if(exhibition){
            if(token==0)challenge(true);
            else if(token==1)switchTo(Page::Exhibition,0);
            else switchTo(Page::Title);
        }else if(bout.winner==0||token==1)pay();
        else challenge(true);
        break;
    case Page::Receipt:settle();break;
    case Page::Epilogue:
        if(token==0)overlayTo(Page::Credits);
        else if(token==2)enterStreet();
        else switchTo(Page::Title);
        break;
    case Page::Exhibition:
        if(token==0)exFoe=1+(exFoe-1+d+8)%8;
        if(token==1)exVenue=(exVenue+d+4)%4;
        if(token==2){
            constexpr int count=int(Practice::Count)+1;
            int rule=trainingMode?int(pattern)+1:0;
            rule=(rule+d+count)%count;
            trainingMode=rule!=0;
            pattern=trainingMode?Practice(rule-1):Practice::Free;
        }
        if(!direction&&token==3)challenge();
        if(!direction&&token==4)switchTo(Page::Title,1+int(career.has));
        break;
    case Page::Pause:
        if(token==0)switchTo(pauseHome);
        else if(token==1)overlayTo(Page::Guide);
        else if(token==2)overlayTo(Page::Options);
        else if(adjustPractice){
            constexpr int count=int(Practice::Count);
            pattern=Practice((int(pattern)+d+count)%count);
            // Cancel the partner's pending strike, keeping damage, counters and scores.
            auto& partner=bout.fighter[1];
            if(partner.attack()||partner.move==Move::Walk)partner.play(Move::Rest,0);
            partner.drift={};partner.speed=0;partner.buffer=-1;partner.bufferLeft=0;
            partner.beat=0;partner.hesitation=.90f;
        }
        else if(token==int(entries.size())-1)switchTo(Page::Title);
        else if(sunday())finishSeason(false);
        else if(pauseHome==Page::Lesson)startLesson(drill.topic);
        else challenge(true);
        break;
    case Page::Options:{
        auto cycle=[d](int& value,int choices){value=(value+d+choices)%choices;};
        auto level=[d](int& value){value=std::clamp(value+d*5,0,100);};
        switch(token){
            case 0:cycle(prefs.difficulty,3);break;
            case 1:cycle(prefs.quality,hasHardwareRT?4:3);break;
            case 2:cycle(prefs.fullscreen,2);break;
            case 3:level(prefs.music);break;
            case 4:level(prefs.effects);break;
            case 5:cycle(prefs.audio3D,2);break;
            case 6:cycle(prefs.shake,2);break;
            case 7:cycle(prefs.hints,2);break;
            case 8:cycle(prefs.contrast,2);break;
            case 9:cycle(prefs.hud,2);break;
            case 10:cycle(prefs.vibration,2);break;
            case 11:cycle(prefs.promptStyle,3);break;
            default: if(!direction)returnFromOverlay();return;
        }
        configDirty=true;++saveVersion;
        break;
    }
    case Page::Guide:
        if(sunday()){if(!direction)returnFromOverlay();break;}
        if(direction!=0)guide=(guide+d+4)%4;
        else if(++guide>=4)returnFromOverlay();
        break;
    case Page::Credits:returnFromOverlay();break;
    case Page::Quit:if(token==1)leave=true;else returnFromOverlay();break;
    default:break;
    }
}
void Game::navigate(const Controls& input){
    if(page==Page::Opening||page==Page::Morning||page==Page::AfterBell){
        if(input.tap(Mouse)){
            for(const auto& target:hotspots)if(target.rect.has(input.pointerX,input.pointerY)){
                Controls c;
                c.pressed=target.token==10?PauseGame:target.token==11?LightHit:target.token==13?ReturnTo:Accept;
                navigate(c);return;
            }
        }
        if(input.tap(PauseGame)){
            pauseHome=page;returnPage=Page::Pause;switchTo(Page::Pause);sound(Sound::Back);return;
        }
        if(input.tap(LightHit)){holdDialogue=!holdDialogue;sound(Sound::Select,.36f);return;}
        if(!holdDialogue&&age>=shotDuration()&&!input.tap(ReturnTo|Accept|Mouse|Use|Slip)){
            trigger(0);return;
        }
    }
    if(page==Page::Visit&&input.tap(Mouse)&&age<.34f&&!sunday()&&career.visited(day()))return;
    if(page==Page::Chart&&input.tap(TabNext|Straight)){closeMap();return;}
    if(page==Page::Chart&&input.tap(LightHit)&&selection>=0&&selection<int(Place::Count)){
        auto chosen=orderStop(selection);closeMap();markRoute(chosen,true);return;
    }
    if(input.tap(ReturnTo|PauseGame)){
        sound(Sound::Back,.61f);
        switch(page) {
        case Page::Title:returnPage=page;priorSelection=selection;switchTo(Page::Quit);break;
        case Page::Quit:case Page::Options:case Page::Guide:case Page::Credits:returnFromOverlay();break;
        case Page::Pause:switchTo(pauseHome);break;
        case Page::Opening:morning();break;
        case Page::Morning:enterGym(true);break;
        case Page::AfterBell:holdDialogue=false;story=3;switchTo(Page::Epilogue);break;
        case Page::Visit:case Page::Chart:closeMap();break;
        case Page::Card:if(outside)closeMap();else enterGym(false);break;
        case Page::ClassSelect:case Page::Grade:case Page::Desk:enterGym(false);break;
        case Page::Exhibition:switchTo(Page::Title,1+int(career.has));break;
        case Page::Overwrite:case Page::Epilogue:switchTo(Page::Title);break;
        case Page::Break:case Page::Walkout:pauseHome=page;switchTo(Page::Pause);break;
        case Page::Receipt:settle();break;
        case Page::Verdict:if(exhibition)switchTo(Page::Exhibition);break;
        default:break;
        }
        return;
    }
    if(page==Page::Walkout){
        if(age>=3.7f||input.tap(Accept|Use|LightHit|Mouse|Slip))beginRound(true);
        return;
    }
    const Menu choices=menu();
    int n=int(choices.size());if(!n)return;
    if(input.tap(North|South|TabNext)){
        int direction=input.tap(North)?-1:1;
        for(int j=0;j<n;++j){
            selection=(selection+direction+n)%n;if(choices[selection].enabled)break;
        }
        mouseMode=false;sound(Sound::Select,.58f);menuTween=.13f;
    }
    if(input.tap(East|West)){trigger(selection,input.tap(West)?-1:1);return;}
    if(input.mouseMoved||input.tap(Mouse)){
        for(const auto& spot:hotspots){
            if(spot.rect.has(input.pointerX,input.pointerY)&&spot.token>=0&&spot.token<n){
                if(selection!=spot.token){menuTween=.13f;sound(Sound::Select,.42f);}
                mouseMode=true;selection=spot.token;
                if(input.tap(Mouse)){
                    if((page==Page::Options&&selection!=n-1)||(page==Page::Exhibition&&selection<3)
                        ||(practicePause()&&selection==4))
                        trigger(selection,input.pointerX<(spot.split?spot.split:spot.rect.x+spot.rect.w*.5f)?-1:1);
                    else trigger(selection);
                    return;
                }
            }
        }
        if(input.tap(Mouse)&&(page==Page::Opening||page==Page::Morning||page==Page::AfterBell||page==Page::Receipt)){trigger(0);return;}
    }
    if(input.tap(Accept|Use|Slip))trigger(selection);
}
} // namespace siraj
