#pragma once
#include "SirajActors.h"
#include "Captured.h"
#include "Motion.h"
#include "SirajWorld.h"
#include "District.h"
#include <string>
#include <array>
#include <vector>

namespace siraj {
enum class Page : uint8_t {
    Title, Overwrite, Opening, Morning, Gym, ClassSelect, Lesson, Grade, Desk, Card, Walkout,
    Ring, Break, Verdict, Receipt, Epilogue, Exhibition, Pause, Options, Guide, Credits, Quit, District, Chart, Visit, AfterBell
};
enum Button : uint32_t {
    North=1u<<0, South=1u<<1, West=1u<<2, East=1u<<3, Accept=1u<<4,
    ReturnTo=1u<<5, Use=1u<<6, LightHit=1u<<7, Straight=1u<<8, Hook=1u<<9, RoundKick=1u<<10,
    Finish=1u<<11, Slip=1u<<12, Cover=1u<<13, Dash=1u<<14, PauseGame=1u<<15,
    Quick1=1u<<16, Quick2=1u<<17, Quick3=1u<<18, Quick4=1u<<19, Quick5=1u<<20,
    Mouse=1u<<21, TabNext=1u<<22, TurnLeft=1u<<23, TurnRight=1u<<24, ViewHelp=1u<<25
};
constexpr uint32_t techniques[]={LightHit,Straight,Hook,RoundKick,Finish};
enum class Practice : uint8_t { Free, Jab, Cross, Hook, Kick, OneTwo, Count };
struct Controls {
    uint32_t held=0, pressed=0;
    float axisX=0,axisY=0,lookX=0;
    float pointerX=-100,pointerY=-100;
    bool mouseMoved=false,pad=false,playStation=false;
    bool tap(uint32_t b)const{return (pressed&b)!=0;}
    bool down(uint32_t b)const{return ((pressed|held)&b)!=0;}
    V travel()const{
        V v{axisX+float(down(East))-float(down(West)),axisY+float(down(North))-float(down(South))};
        return len2(v)>1?unit(v):v;
    }
};
enum class Sound : uint8_t {
    Step, Cloth, Glove, Kick, Blow, Counter, Guard, Air, Chime, Confirm, Back, Select, Buzz,
    Count, OpeningBell, EndBell, Applause, Grunt, Rattle, PageTurn, Coin, Ink, Breath, Whoop, Stomp
};
struct Cue {Sound kind; V pos; float volume=1,pitch=1; bool spatial=true;};
struct Preferences {
    int difficulty=1, music=64, effects=82, quality=2, audio3D=1, shake=1, hints=1, fullscreen=0,contrast=0;
    int hud=0, vibration=1, promptStyle=0;
};
constexpr int rent=340, nights=6;
struct Career {
    int night=0,cash=32,classMask=0,marks[3]{},taught[3]{},bought=0;
    int wins=0,kos=0,students=0,bestCombo=0,perfects=0,attempts=0;
    int record=0; // one low bit per winning night
    int feesToday=0,lastPay=0,lastBonus=0;
    bool has=false,completed=false;
    // A visit resolves either as neighborhood support or as a small paid job.
    int favors=0,receipts=0,runDays=0,bestRun=0;
    bool helped(int i)const{return (favors&(1<<i))!=0;}
    bool visited(int i)const{return ((favors|receipts)&(1<<i))!=0;}
    bool ran(int i)const{return (runDays&(1<<i))!=0;}
    int classes()const{return (classMask&1)+((classMask>>1)&1)+((classMask>>2)&1);}
    int skill(int pupil) const {return std::min(6,(marks[pupil]+1)/3);}
    bool taughtToday(int i)const{return (classMask&(1<<i))!=0;}
    bool paid()const{return cash>=rent;}
    int studentsTaught() const {return (marks[0]>0)+(marks[1]>0)+(marks[2]>0);}
};
struct Athlete {const char *name,*surname,*style,*trait; int hp; float pace,power,guard,avoid;};
extern const Athlete athletes[9];
struct Contract {
    int opponent; Venue venue; int purse;
    const char *chapter,*venueName,*ringNote,*morningSpeaker,*line,*response,*lossLine,*victoryLine;
};
extern const Contract season[nights];
struct Upgrade { int price; const char *name,*purpose; };
extern const Upgrade upgrades[3];
struct Exchange {
    int actor=0;
    V pos,drift,impulse,dash;
    float angle=0,step=0,stepTime=0,speed=0;
    Move move=Move::Rest;
    int technique=-1,buffer=-1,lastStrike=-1;
    float time=0,duration=0,bufferLeft=0,recover=0,cooldown=0;
    float hp=100,maxHp=100,trail=100,gas=100,maxGas=100,focus=0;
    float glow=0,counter=0,brace=0,exposed=0,invulnerable=0,push=0;
    float decision=0,hesitation=0,runClock=0,mind=0,blockLock=0,parry=0;
    int sequence=0,plan=-1,beat=0,spotted=0,side=1,repeat=0;
    int landed=0,thrown=0,guards=0,slips=0,chains=0,best=0,stuns=0;
    int preference[5]{};
    float chainTimer=0,scored=0;
    bool spent=false,contact=false,guarding=false,clean=false;
    V forward()const{return fwd(angle);}
    float phase() const {return duration>0?clamp(time/duration):0;}
    bool busy()const{return technique>=0 || move==Move::Evade||move==Move::Hit||move==Move::Stagger||move==Move::Down;}
    bool attack()const{return technique>=0;}
    void play(Move what,float seconds,int strike=-1){
        move=what;time=0;duration=seconds;technique=strike;contact=false;clean=false;spent=false;
    }
};
struct Mote {V pos,vel; float life=0,start=0,r=0; Color tint;};
struct Bout {
    static constexpr float opening=.38f;
    Exchange fighter[2];
    float remaining=75,actionTime=0,freeze=0,reaction=0,shake=0,pulse=0,slow=0,announce=0,clock=0;
    int round=1,playerRounds=0,opponentRounds=0;
    int judge=-1,winner=-1,lastImpact=-1;
    float points[2]={},periodStart[2]={};
    std::array<float,3> scores[2]{};
    bool knockout=false,warned=false,practice=false;
    std::string headline,label;
    std::array<Mote,180> drops{}; int dropNext=0;
    int echo[3]{};
    float health(int i) const {const auto& f=fighter[i];return f.hp/f.maxHp;}
};
struct Drill {
    int pupil=0,topic=0;
    int count=8,index=0,right=0,precise=0,streak=0,best=0,stars=0,fee=0;
    std::array<uint32_t,12> queue{};
    float timer=0,pace=1,feedback=0,contact=0,beat=0,score=0;
    int result=-2; bool taken=false;
    Move action=Move::Rest;
    float center() const {return 1.3f+index*pace;}
    uint32_t target()const{return queue[std::min(index,count-1)];}
};
struct MenuAction {std::string name,detail; int token=-1; bool enabled=true;};
using Menu=std::vector<MenuAction>;
struct Box {
    float x=0,y=0,w=0,h=0;
    bool has(float px,float py)const{return px>=x&&py>=y&&px<x+w&&py<y+h;}
};
struct Choice {Box rect; int token; float split=0;};
struct FaceTake {
    Skeleton joints{};
    bool externalArms=false;
    HeadFrame frame{};
    bool visible=false,external=false;
    Move move=Move::Rest;
    float phase=0,fatigue=0,time=0,impact=0;
};
struct Game {
    static constexpr float step=1.f/120.f;
    Page page=Page::Title,prior=Page::Title,pauseHome=Page::Gym,returnPage=Page::Title;
    Page resume=Page::Gym;
    int selection=0,priorSelection=0,story=0,guide=0;
    bool mouseMode=false,padMode=false,playStation=false,leave=false,exhibition=false,showIntro=true;
    bool hasHardwareRT=false,rayTracingLive=false,configDirty=false,careerDirty=false,saveFailed=false;
    bool restored=false,worldLive=false,firstBoot=true;
    float age=0,global=0,sceneTime=0,blink=0,toastTime=0,savedTime=0,menuTween=0,retryDelay=0;
    float cursorX=0,cursorY=0,aspect=16.f/9,overlay=0;
    double accumulator=0;
    uint32_t pending=0;
    float pendingLook=0;
    Rand rng{0x3412a97u};
    Career career;
    Preferences prefs;
    bool psIcons()const{return prefs.promptStyle==0?playStation:prefs.promptStyle==1;}
    Bout bout;
    Drill drill;
    V walking=entrance,velocity;
    float heading=0,viewAngle=0,stride=0,stomp=0;
    int nearby=-1,waypoint=-1,selectedPupil=0,exFoe=4,exVenue=1;
    bool trainingMode=false;
    Practice pattern=Practice::Free;
    const char* rulesName()const;
    bool practicePause()const{return page==Page::Pause&&pauseHome==Page::Ring&&exhibition&&bout.practice;}
    int tallyMoney=0,lastFee=0;
    std::string notice;
    Hall hall;
    Outing street;
    bool outside=false;
    void enterStreet();
    void leaveStreet();
    void stroll(const Controls& input);
    Place venueStop()const;
    Place orderStop(int row)const;
    bool markRoute(Place place,bool guide);
    void enterStop(Place place);
    Menu districtMenu()const;
    void districtSelect(int token);
    void districtPeople();
    void closeMap();
    void streetView();
    bool sunday()const {return outside&&career.completed;}
    int harborBest()const {return sunday()?street.sundayBest:career.bestRun;}
    const Stop& visit()const;
    bool trainingRoute()const {return outside&&street.timed();}
    View camera;
    int worldVersion=0,saveVersion=0;
    std::vector<Cue> cues;
    std::vector<Choice> hotspots;
    Mesh motion,trophy;
    std::array<FaceTake,9> faces{};
    // Published once per drawn frame, after capture blending and floor correction.
    // The renderer opts in only after its replacement has been made resident.
    bool useLeadFace=false,leadVisible=false;
    HeadFrame leadFrame{};
    std::array<V,4> treads{};
    Move leadMove=Move::Rest;
    float leadPhase=0,leadFatigue=0,leadTime=0,leadFlash=0;
    MotionLibrary captures;
    void advance(double dt,Controls input);
    void interrupt();
    void tick(const Controls& input);
    void navigate(const Controls& input);
    void switchTo(Page next,int row=0);
    void returnFromOverlay();
    void trigger(int token,int direction=0);
    void notify(std::string message,float duration=2.6f);
    void sound(Sound sound,float gain=1,float pitch=1);
    void emit(Sound sound,V pos,float gain=1,float pitch=1);
    Menu menu()const;
    void checkpoint();
    void startCareer();
    void resumeCareer();
    void morning();
    float frozenAge=0;
    bool holdDialogue=false;
    int morningCast()const {return day()==0||day()==3?2:day()==1?3:1;}
    bool inDialogue()const{return scenePage()==Page::Morning||scenePage()==Page::Opening||scenePage()==Page::AfterBell;}
    float sceneAge()const{return paused()?frozenAge:age;}
    float shotDuration()const;
    int speaker()const;
    const char* subtitle()const;
    float jawWeight()const;
    View shot()const;
    void positionCast(Pose& lead,Pose& partner)const;
    void enterGym(bool reposition);
    void walk(const Controls& input);
    void interact(int station);
    void startLesson(int topic);
    void train(const Controls& input);
    void finishLesson();
    void challenge(bool retry=false);
    void beginRound(bool first);
    void fight(const Controls& input);
    void animateFighter(int i,const Controls& input,float dt);
    void decide(int i,Controls& ai);
    void strike(int i,int move);
    void impact(int i,int move);
    void conclude(int winner,bool knockout);
    void pay();
    void settle();
    void finishSeason(bool replay=true);
    int finishBranch()const;
    int lastPartner()const;
    const char* lastPlace()const;
    const char* lastLine()const;
    V lastMark(int id)const;
    Pose lastActor(int id)const;
    View lastShot()const;
    bool loadTrophy(const unsigned char* bytes,std::size_t size);
    void buildWorld(Venue venue);
    void drawScene(float aspectRatio);
    void makeView();
    void renderPeople();
    void particles(V pos,V push,bool sweat,int count);
    bool paused()const{return page==Page::Pause||page==Page::Guide||page==Page::Options||page==Page::Quit||page==Page::Credits;}
    Page scenePage() const {return paused()?(returnPage==Page::Pause||page==Page::Pause?pauseHome:returnPage):page;}
    int day() const {return std::min(nights-1,career.night);}
    const Contract& contract() const {return season[day()];}
    int foe() const {return exhibition?exFoe:contract().opponent;}
    Venue arena()const{return exhibition?Venue(exVenue):contract().venue;}
    bool finalWin()const{return (career.record&(1<<(nights-1)))!=0;}
    const char* ending()const;
    std::string serialize()const;
    bool restore(const std::string& bytes);
};
const char* fromMove(int type);
const char* keyFor(uint32_t button,bool gamepad,bool playStation=false);
const char* buttonName(uint32_t button);
const char* venueLabel(Venue v);
std::string cash(int value);
std::string two(int number);
} // namespace siraj
