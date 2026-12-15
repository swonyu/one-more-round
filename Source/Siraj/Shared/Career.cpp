#include "RoundGame.h"
#include <cmath>
namespace siraj {
void Game::checkpoint(){
    careerDirty=true;++saveVersion;
    if(!saveFailed)savedTime=1.8f;
}
void Game::startCareer(){
    career={};career.has=true;
    trainingMode=false;exhibition=false;story=0;
    walking=entrance;heading=viewAngle=0;
    buildWorld(Venue::Gym);switchTo(Page::Opening);checkpoint();
    sound(Sound::PageTurn);
}
void Game::resumeCareer(){
    if(!career.has)return;
    trainingMode=false;exhibition=false;
    buildWorld(Venue::Gym);walking=entrance;heading=viewAngle=0;
    if(career.completed){switchTo(Page::Epilogue);return;}
    enterGym(true);
}
void Game::morning(){
    walking=entrance;heading=viewAngle=0;story=0;
    buildWorld(Venue::Gym);switchTo(Page::Morning);
    emit(Sound::Rattle,{0,-8.9f,1.2f},.62f);
}
void Game::enterGym(bool reposition){
    if(reposition){walking=entrance;viewAngle=0;stride=0;heading=0;waypoint=-1;}
    velocity={};nearby=-1;buildWorld(Venue::Gym);
    switchTo(Page::Gym);
}
static V studentPosition(int i){return stations[i]+V{stations[i].x>0?.535f:-.535f,0};}
void Game::walk(const Controls& input){
    if(input.tap(TabNext|Straight)){enterStreet();return;}
    if(input.tap(Mouse)){
        for(auto& hit:hotspots){
            if(hit.token==7&&nearby>=0&&hit.rect.has(input.pointerX,input.pointerY)){interact(nearby);return;}
            if(hit.token==6&&hit.rect.has(input.pointerX,input.pointerY)){enterStreet();return;}
            if(hit.token==5&&hit.rect.has(input.pointerX,input.pointerY)){returnPage=page;guide=0;priorSelection=0;switchTo(Page::Guide);sound(Sound::PageTurn);return;}
            if(hit.token>=0&&hit.token<5&&hit.rect.has(input.pointerX,input.pointerY)){
                waypoint=hit.token;return;
            }
        }
    }
    const float turnInput=(int(input.down(TurnRight))-int(input.down(TurnLeft)))*1.90f;
    viewAngle=wrap(viewAngle+turnInput*step+input.lookX*.003f);
    V wish=local(input.travel(),viewAngle);
    if(len2(wish)>.003f)waypoint=-1;
    for(int i=0;i<5;++i)if(input.tap(Quick1<<i)){
        waypoint=i;notify(i==4?"To the locker door":i==3?"To the front desk":std::string("To ")+athletes[i+1].name,1.4f);
    }
    // Route along one of two clear aisles beside the raised ring.
    if(waypoint>=0){
        V final=stations[waypoint];
        V target=final;
        // Get back to a side aisle before changing floors of the U-shaped path.
        float side=walking.x>0?1.f:-1.f;
        float across=std::abs(walking.x);
        if(walking.y< -6.61f && across>2.25f)
            target={side*std::min(across,6.43f),-6.21f};
        else if(walking.y>4.36f && across<4.96f){
            float branch=waypoint==4?side:final.x>0?1.f:-1.f;
            target=walking.y<5.63f?V{walking.x,6.21f}:V{branch*5.5f,6.21f};
        }else if(walking.y> -5.77f && across>6.04f){
            target={side*5.48f,walking.y};
            for(int i=0;i<3;i++){
                V d=walking-studentPosition(i);
                if(d.x*side>0&&std::abs(d.y)<.511f)
                    target.y=stations[i].y+(d.y>0?.93f:-.93f);
            }
        }else if(walking.y> -5.77f && (final.x*walking.x<0||waypoint==4))
            target={side*5.57f,-6.25f};
        else if(waypoint!=4&&std::abs(final.x-walking.x)>.36f&&walking.y< -4.45f)
            target={final.x,-6.25f};
        if(len(final-walking)<.31f) {
            int spot=waypoint;waypoint=-1;velocity={};
            interact(spot);return;
        }
        wish=unit(target-walking);
    }
    const bool sprint=input.down(Dash|Cover)||waypoint>=0;
    const float speed=sprint?4.65f:2.10f;
    velocity=mix(velocity,wish*speed,1.f-std::exp(-step*14));
    if(len2(velocity)>.04f)heading=turn(heading,yaw(velocity),1-std::exp(-step*15));
    V prev=walking;walking+=velocity*step;
    auto correct=[&](V c,float radius){
        V d=walking-c;float dist=len(d);
        if(dist<radius)walking+=unit(d,{0,-1})*(radius-dist);
    };
    for(int iteration=0;iteration<3;++iteration) {
        for(const auto& solid:hall.solids) {
            if(solid.center.z-solid.half.z>1.82f||solid.center.z+solid.half.z<.04f)continue;
            V minP=solid.center-solid.half,maxP=solid.center+solid.half;
            V q{clamp(walking.x,minP.x,maxP.x),clamp(walking.y,minP.y,maxP.y)};
            correct(q,.32f);
        }
        for(int i=0;i<3;++i)correct(studentPosition(i),.546f);
        walking.x=clamp(walking.x,-7.36f,7.36f);
        walking.y=clamp(walking.y,-8.32f,8.4f);
    }
    float moved=len(walking-prev);
    float gait=moved/step;
    if(gait<len(velocity))velocity=unit(velocity)*gait;
    bool running=gait>4.6f*.73f;
    stride+=moved/(running?2.74f:1.56f);
    if(stride>=1)stride-=1;
    stomp+=moved;
    if(stomp>=(running?1.37f:.78f)){stomp=0;emit(Sound::Step,walking,.52f,rng.real(.94f,1.08f));}
    nearby=-1;float close=1.53f;
    for(int i=0;i<5;++i) {
        float d=len(walking-stations[i]);
        if(d<close){close=d;nearby=i;}
    }
    if(input.tap(Use|Accept)){
        if(nearby<0)notify(padMode?"Move close to a student, the desk or the door.":"Move closer or press 1 to 5 to walk to a station.");
        else interact(nearby);
    }
}
void Game::interact(int spot){
    waypoint=-1;velocity={};nearby=spot;toastTime=0;
    if(spot>=0&&spot<3) {
        heading=yaw(studentPosition(spot)-walking);
        if(career.taughtToday(spot)){notify("Class finished. They’ll be back tomorrow.");sound(Sound::Back);return;}
        if(career.classes()>=2){notify("Classes are over. Check the desk or head out.");sound(Sound::Back);return;}
        selectedPupil=spot;switchTo(Page::ClassSelect);
    }else if(spot==3){heading=1.571f;switchTo(Page::Desk);}
    else if(spot==4){heading=pi;switchTo(Page::Card);}
    else return;
    sound(Sound::Confirm,.62f);
}
void Game::startLesson(int topic){
    drill={};drill.pupil=selectedPupil;drill.topic=topic;
    const int level=career.skill(selectedPupil);
    drill.count=8+(level>=3?2:0);
    drill.pace=(prefs.difficulty==0?1.14f:prefs.difficulty==1?.96f:.84f)-.028f*level;
    // Each teaching method has its own combination. The second half turns it around.
    constexpr uint32_t prompts[][12]={
        {LightHit,LightHit,Straight,Hook,LightHit,Straight,Hook,Straight,LightHit,Hook},
        {Cover,Straight,Slip,Hook,Cover,LightHit,Slip,Straight,Cover,Hook},
        {RoundKick,West,LightHit,East,RoundKick,Slip,LightHit,RoundKick,East,Straight},
        {West,East,Slip,North,East,West,Slip,South,West,East},
        {Cover,Cover,Slip,LightHit,Slip,Straight,Cover,Hook,Slip,LightHit}
    };
    int offset=(day()/2+level/3)*2;
    for(int j=0;j<drill.count;++j)drill.queue[j]=prompts[topic][(j+offset)%(drill.count==10?10:8)];
    sound(Sound::Count,.68f);switchTo(Page::Lesson);
}
void Game::train(const Controls& input) {
    auto& d=drill;float old=d.timer;d.timer+=step;
    d.feedback=std::max(0.f,d.feedback-step);d.contact=std::max(0.f,d.contact-step);
    if(d.index>=d.count){if(d.timer>1.3f+(d.count-1)*d.pace+.94f)finishLesson();return;}
    float target=d.center();float diff=d.timer-target;
    float window=std::min(d.pace*.40f,prefs.difficulty==0?.37f:prefs.difficulty==2?.215f:.285f);
    if(old<target&&d.timer>=target)sound(Sound::Count,d.taken?.19f:.55f,1.f+.08f*(d.index%4));
    if(old<target-.43f&&d.timer>=target-.43f)sound(Sound::Select,.29f,.82f);
    constexpr uint32_t valid=LightHit|Straight|RoundKick|Hook|Cover|Slip|West|East|North|South;
    if(!d.taken && diff>=-window&&diff<=window&&(input.pressed&valid)!=0){
        d.taken=true;d.feedback=.42f;d.contact=.38f;
        bool correct=(input.pressed&valid)==d.target();
        bool perfect=correct&&std::abs(diff)<window*.42f;
        d.result=perfect?2:correct?1:0;
        d.right+=correct;d.precise+=perfect;d.score+=d.result==2?1.f:(correct?.72f:0);
        d.streak=correct?d.streak+1:0;d.best=std::max(d.best,d.streak);
        if(correct) {
            d.action=Move::Walk;
            for(int i=0;i<5;++i)if(d.target()==techniques[i])d.action=Move(int(Move::Jab)+i);
            if(d.target()==Cover)d.action=Move::Guard;
            if(d.target()==Slip)d.action=Move::Evade;
            emit(d.action==Move::Guard?Sound::Guard:d.action==Move::Walk?Sound::Step:d.action==Move::Evade?Sound::Air:Sound::Glove,
                studentPosition(d.pupil)+V{0,0,1.3f},.76f,rng.real(.92f,1.11f));
            if(perfect)sound(Sound::Chime,.57f,1.f+.04f*d.streak);
        }else {d.action=Move::Hit;sound(Sound::Buzz,.5f);}
    }
    if(diff>window) {
        if(!d.taken){d.result=-1;d.feedback=.39f;d.streak=0;sound(Sound::Buzz,.35f);}
        ++d.index;d.taken=false;
    }
}
void Game::finishLesson(){
    auto& d=drill;
    d.stars=(d.right>=d.count/2)+(d.right*4>=d.count*3)+(d.score>=d.count*.88f);
    d.fee=3+d.stars*3+((career.bought&1)?4:0);
    career.marks[d.pupil]+=d.stars;career.perfects+=d.precise;
    career.classMask|=1<<d.pupil;++career.students;
    if(d.pupil==0)career.taught[d.topic]+=std::max(1,d.stars);
    career.cash+=d.fee;career.feesToday+=d.fee;
    switchTo(Page::Grade);sound(d.stars>=2?Sound::Applause:Sound::Coin,.72f);checkpoint();
}
void Game::pay(){
    if(exhibition||career.completed||page!=Page::Verdict||bout.winner<0)return;
    const auto& f=bout.fighter[0];
    bool won=bout.winner==0;
    if(won){++career.wins;career.record|=1<<day();if(bout.knockout)++career.kos;}
    career.bestCombo=std::max(career.bestCombo,f.best);
    career.lastPay=won?contract().purse:contract().purse/4;
    career.lastBonus=won?(bout.knockout?5:0)+(f.slips>=3?3:0):0;
    career.cash+=career.lastPay+career.lastBonus;
    lastFee=career.feesToday;career.feesToday=0;career.classMask=0;
    ++career.night;career.completed=career.night==nights;
    sound(Sound::Coin);switchTo(Page::Receipt);checkpoint();
}
void Game::settle(){
    if(career.completed){
        buildWorld(Venue::Gym);walking=entrance;heading=0;story=0;switchTo(Page::Epilogue);
    }else morning();
}
} // namespace siraj
