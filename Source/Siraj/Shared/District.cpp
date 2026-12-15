#include "District.h"
#include "RoundGame.h"
#include "Fishers.inl"
namespace siraj {
const Stop visits[6]={
    {Place::Noodles,"Mr. Oki","Two meal tickets",
     "You cleared your tab in March, Mori. I've still got the cash here. Or I could feed those two waiting outside your gym.",
     "SET TWO MORE PLACES","TAKE THE REFUND",
     "The boy in the blue jacket asked for seconds. He's been too shy to come in on his own.",
     "Here. Count it this time. You're the only man in this street who tips twice."},
    {Place::Repair,"Mrs. Abe","The red shoes",
     "Ren was here with a split sole. He left a pair of little red shoes too. Got time to help me stitch them? Or take a delivery?",
     "FIX THE LITTLE PAIR","DELIVER THE ORDER",
     "He used to stand on that step so I could measure him. We had to take the step out last year.",
     "He said you were busy. I'll have them ready when you get back."},
    {Place::Store,"Mr. Cho","The missing mitt",
     "My daughter found your old left mitt behind the shutter. Could you show her what it's for? I'll pay if you can cover the till instead.",
     "TEACH HER THE RHYTHM","COVER THE TILL",
     "She's been tapping two beats on the counter all afternoon. She says the third one is a secret.",
     "She's put that mitt on the top shelf. Says you'll be back for it."},
    {Place::Lookout,"Ren Kanda","The last boat",
     "You're late, Coach. The ferry crew needs a hand with the crates. Or you can sit with me till the last boat goes out.",
     "STAY WITH REN","WORK THE FERRY",
     "I was scared you'd take my name off the door when I put it on the fight card.",
     "I'll take the other end. Don't tell the crew I was here to watch the boats."},
    {Place::Baths,"Mrs. Ono","The empty stool",
     "Found your old corner stool in the boiler room. Still rocks on one leg. Want to fix it or do a shift on towels?",
     "FIX THE STOOL FOR AYA","TAKE THE EVENING SHIFT",
     "Aya sat on it and tried to talk like you. Got the long silences just right.",
     "Fresh towels for both corners. Take the blue ones, they don't shed."},
    {Place::Station,"Mr. Oki","One seat left",
     "A regular left a ringside ticket. I can get you cash for it. Or give it to the boy from the noodle shop. He knows every round by heart.",
     "TAKE THE BOY ALONG","SELL THE TICKET",
     "He's practicing his bow on the platform. I told him you're the one who ought to be nervous.",
     "He's coming to the shop. We've moved the radio out of the kitchen so everyone can hear."}
};

const Stop& Game::visit()const{
    // Ren still meets Mori by the ferry. No job or payout on a Sunday.
    static constexpr Stop lookout{Place::Lookout,"Ren Kanda","Another lap",
        "Four gates, Coach. If you stop for noodles halfway round, I’m leaving the watch running.",
        "","","",""};
    return sunday()?lookout:visits[day()];
}
Place Game::venueStop()const{
    if(sunday())return Place::Arena;
    switch(contract().venue){
        case Venue::Garage:return Place::Garage;
        case Venue::Rooftop:return Place::Highline;
        case Venue::Arena:return Place::Arena;
        default:return Place::Gym;
    }
}
Place Game::orderStop(int row)const{
    const Place today=visit().place,ring=venueStop();
    if(row==0)return Place::Gym;
    if(row==1)return today;
    if(row==2)return ring;
    int left=row-3;
    for(Place p:{Place::Lookout,Place::Noodles,Place::Store,Place::Station,Place::Repair,
                 Place::Baths,Place::Garage,Place::Highline,Place::Arena}){
        if(p==today||p==ring)continue;
        if(left--==0)return p;
    }
    return Place::Count;
}
void Game::enterStreet(){
    if(outside){closeMap();return;}
    hall=Hall{};street=Outing{};
    street.late=!career.completed&&career.classes()>=2;street.block.build(street.late,prefs.quality>=2);
    hall.fixed=std::move(street.block.fixed);
    hall.lights=std::move(street.block.lights);
    hall.venue=street.late?Venue::Rooftop:Venue::Gym;
    outside=worldLive=true;++worldVersion;
    const auto& gym=landmark(Place::Gym);
    walking=gym.spawn;viewAngle=heading=yaw(unit(V{-1.f,.32f}));
    nearby=waypoint=-1;velocity={};stride=stomp=0;toastTime=0;
    switchTo(Page::District);
    emit(Sound::Rattle,gym.door,.48f);
}
void Game::leaveStreet(){
    hall=Hall{};street=Outing{};motion.clear();
    outside=worldLive=false;velocity={};++worldVersion;
}
void Game::closeMap(){
    velocity={};switchTo(Page::District);
}
bool Game::markRoute(Place place,bool guideWalk){
    if(!outside||place==Place::Count)return false;
    if(street.timed()&&(guideWalk||place!=street.gate())){
        notify("Finish the run or stop it on the map first.");return false;
    }
    V last=landmark(place).door;
    if(len(last-walking)<.36f){street.clearPath();street.near=place;return true;}
    auto steps=street.block.route(walking,last);
    if(steps.empty()){
        street.clearPath();notify("Step into the open and mark it again.");return false;
    }
    street.path=std::move(steps);
    street.marked=true;street.assisted=guideWalk;street.target=place;
    street.leg=0;street.stuck=street.navAge=street.remaining=0;
    V prev=walking;
    for(V p:street.path){street.remaining+=len(p-prev);prev=p;}
    return true;
}
void Game::enterStop(Place place){
    if(place==Place::Count||!outside)return;
    if(street.timed()){notify("Stop the run on the map to go inside.");return;}
    velocity={};street.near=place;street.assisted=false;
    heading=yaw(-landmark(place).outward);
    toastTime=0;sound(Sound::Confirm,.53f);
    if(!sunday()){
        if(place==Place::Gym){enterGym(true);return;}
        if(place==venueStop()){switchTo(Page::Card);return;}
    }
    switchTo(Page::Visit);
}
Menu Game::districtMenu()const{
    Menu entries;
    auto row=[&](std::string label,std::string note={},bool available=true){
        entries.push_back({std::move(label),std::move(note),int(entries.size()),available});
    };
    if(page==Page::Chart){
        for(int i=0;i<int(Place::Count);++i){
            Place place=orderStop(i);
            std::string detail;
            if(street.timed()&&place==street.gate())detail="NEXT GATE";
            else if(!sunday()&&i==0)detail=career.classes()<2?"CLASSES":"HOME";
            else if(!sunday()&&i==1)detail=career.visited(day())?"VISITED":"TODAY";
            else if(!sunday()&&i==2)detail="TONIGHT";
            else if(place==Place::Lookout)detail="ROADWORK";
            row(landmark(place).name,detail,!street.timed()||place==street.gate());
        }
        row(street.timed()?"STOP ROADWORK":street.marked?"CLEAR ROUTE":"CLOSE MAP");
    }else if(page==Page::Visit){
        if(sunday()){
            if(street.near==Place::Lookout)row("RUN THE QUAY","Timed");
            row("BACK TO THE STREET");
            return entries;
        }
        if(street.near==visit().place&&!career.visited(day())){
            row(visit().favor,"+15 focus");row(visit().claim,"+¥6,000");
        }
        if(street.near==Place::Lookout)row("RUN THE QUAY",career.ran(day())?"Beat your time":"+8 stamina");
        if(street.near==Place::Station)row("RIDE BACK TO TIDEWAY","Free");
        if(street.near!=visit().place&&street.near!=Place::Lookout&&street.near!=Place::Station)
            row("WALK TO "+std::string(landmark(venueStop()).name));
        row("BACK TO THE STREET");
    }
    return entries;
}
void Game::districtSelect(int token){
    if(page==Page::Chart){
        closeMap();
        if(token==int(Place::Count)){
            if(street.timed()){street.race=-1;street.clock=0;notify("Roadwork stopped");}
            street.clearPath();return;
        }
        markRoute(orderStop(token),false);return;
    }
    if(page!=Page::Visit)return;
    Place here=street.near;
    if(!sunday()&&here==visit().place&&!career.visited(day())){
        if(token<2){
            if(!token){career.favors|=1<<day();sound(Sound::Chime);}
            else{career.receipts|=1<<day();career.cash+=6;sound(Sound::Coin);}
            checkpoint();
            // Do not leave the new reward on a button that double taps can start.
            switchTo(Page::Visit,int(districtMenu().size())-1);return;
        }
        token-=2;
    }
    closeMap();
    if(token!=0||(sunday()&&here!=Place::Lookout))return;
    if(here==Place::Lookout){
        street.clearPath();street.clearResult();street.race=1;street.clock=0;
        if(markRoute(street.gate(),false)){
            heading=viewAngle=yaw(street.waypoint()-walking);
            sound(Sound::OpeningBell,.55f);
        }else street.race=-1;
    }else if(here==Place::Station){
        enterGym(true);
    }else if(here!=visit().place)markRoute(venueStop(),true);
}
void Game::stroll(const Controls& input){
    auto& st=street;
    st.elapsed+=step;
    if(st.resultTime>0&&(st.resultTime-=step)<=0)st.clearResult();
    bool open=input.tap(Straight|TabNext),interactNow=input.tap(Use|Accept);
    if(input.tap(Mouse)){
        for(const auto& target:hotspots)if(target.rect.has(input.pointerX,input.pointerY)){
            open|=target.token==1;interactNow|=target.token==0;
            if(target.token==3&&sunday()){
                interrupt();sound(Sound::Back);return;
            }
            if(target.token==2&&st.marked&&!st.timed()){
                if(st.assisted){st.assisted=false;velocity={};}
                else markRoute(st.target,true);
            }
        }
    }
    if(open){
        velocity={};int row=1;
        if(st.marked)for(int n=0;n<int(Place::Count);++n)if(orderStop(n)==st.target)row=n;
        st.previewPlace=Place::Count;st.preview.clear();switchTo(Page::Chart,row);sound(Sound::PageTurn,.56f);return;
    }
    const float dx=(int(input.down(TurnRight))-int(input.down(TurnLeft)))*2.11f*step+input.lookX*.003f;
    if(std::abs(dx)>.00001f)st.turnDelay=1.4f;
    else st.turnDelay=std::max(0.f,st.turnDelay-step);
    viewAngle=wrap(viewAngle+dx);
    V wish=local(input.travel(),viewAngle);
    if(len2(wish)>.01f)st.assisted=false;
    if(!st.timed()){
        constexpr Place stops[]={Place::Gym,Place::Count,Place::Lookout,Place::Station,Place::Count};
        for(int i=0;i<5;++i)if(input.tap(Quick1<<i)){
            Place neighbor=sunday()?Place::Noodles:visit().place;
            markRoute(i==1?neighbor:i==4?venueStop():stops[i],true);break;
        }
        if(input.tap(LightHit)&&st.marked){
            if(st.assisted){st.assisted=false;velocity={};}
            else markRoute(st.target,true);
        }
    }
    if(st.timed()){
        st.clock+=1.0/120.0;
        if(st.clock>3599.99f){st.race=-1;st.clearPath();notify("Roadwork ended after one hour");}
    }
    if(st.marked){
        while(st.leg<int(st.path.size())-1&&len(st.waypoint()-walking)<(st.assisted?.045f:.94f))++st.leg;
        V target=st.waypoint();
        float dist=len(target-walking);
        if(st.assisted){
            // Follow the exact safe segments around awnings, parked bikes and walls.
            // A swept move ends on a corner before we accelerate along the next one.
            if(dist<.22f&&st.leg+1==int(st.path.size())){
                st.clearPath();velocity={};wish={};
            }else{
                wish=unit(target-walking);
                if(st.turnDelay<=0)viewAngle=turn(viewAngle,yaw(wish),1-std::exp(-step*4.12f));
            }
        }else if((st.navAge+=step)>.75f){
            st.navAge=0;
            if(len2(velocity)>.01f&&len(landmark(st.target).door-walking)>.88f)
                markRoute(st.target,false);
        }
    }
    const bool sprint=input.down(Dash|Cover)||st.assisted;
    V before=walking;
    if(st.assisted){
        V delta=st.waypoint()-walking;
        velocity=wish*std::min(4.66f,len(delta)/step);
    }else velocity=mix(velocity,wish*(sprint?4.66f:2.01f),1.f-std::exp(-step*14));
    walking=st.block.move(before,velocity*step);
    float moved=len(walking-before);
    if(st.assisted){
        st.stuck=moved<.002f?st.stuck+step:0.f;
        if(st.stuck>.28f){
            st.assisted=false;velocity={};
            if(markRoute(st.target,false))notify("Route updated. Walk past the corner.");
        }
    }
    if(moved<.0001f)velocity={};
    else heading=turn(heading,yaw(walking-before),1-std::exp(-step*15));
    float gait=moved/step;
    if(gait<len(velocity))velocity=unit(velocity)*gait;
    bool running=gait>4.6f*.73f;
    stride+=moved/(running?2.74f:1.56f);stride-=std::floor(stride);
    stomp+=moved;
    if(stomp>=(running?1.37f:.78f)){
        stomp=0;emit(Sound::Step,walking,.53f,rng.real(.93f,1.07f));
    }
    st.near=Place::Count;
    float minDist=1.78f;
    for(int i=0;i<int(Place::Count);++i){
        Place place=Place(i);const auto& site=landmark(place);
        float d=len(walking-site.door);
        if(place==visit().place)d=std::min(d,len(walking-site.npc));
        if(d<minDist){st.near=place;minDist=d;}
    }
    if(st.marked){
        st.remaining=len(st.waypoint()-walking);
        for(int i=st.leg+1;i<int(st.path.size());++i)st.remaining+=len(st.path[i]-st.path[i-1]);
        if(!st.timed()&&!st.assisted&&st.target==st.near)st.clearPath();
    }
    if(st.timed()){
        if(len(walking-landmark(st.gate()).door)<2.6f){
            ++st.race;st.clearPath();
            if(st.timed()){sound(Sound::Chime,.81f);markRoute(st.gate(),false);}
            else{
                int score=std::clamp(int(st.clock*100+.5f),1,360000);
                st.personalBest=!harborBest()||score<harborBest();
                st.lastHundredths=score;
                if(sunday()){
                    if(st.personalBest)st.sundayBest=score;
                }else{
                    if(st.personalBest)career.bestRun=score;
                    st.earnedStamina=!career.ran(day());
                    career.runDays|=1<<day();
                    if(st.earnedStamina||st.personalBest)checkpoint();
                }
                sound(Sound::EndBell,.72f);
                st.resultTime=4.6f;
                toastTime=0;
            }
        }
        return;
    }
    if(interactNow){
        if(st.near!=Place::Count)enterStop(st.near);
        else notify("Walk up to a doorway or check the harbor map.",1.85f);
    }
}
void Game::streetView(){
    if(scenePage()==Page::Visit&&street.near==Place::Noodles){
        const auto& stall=landmark(Place::Noodles);
        const V cook=stall.door-cross(up,stall.outward)*.45f-stall.outward*1.758f+up*1.56f;
        const V away=unit((walking-cook).xy(),stall.outward);
        const float span=std::max(1.2f,len((walking-cook).xy()));
        // A fixed separation in the frame keeps Mori just beyond the text,
        // with Oki on the right even at the two extremes of the doorway.
        const V pivot=walking+up*1.61f;
        float reach=2.09f;
        V eye;
        for(int i=0;i<3;i++){
            float angle=.248f+std::asin(reach*std::sin(.248f)/span);
            V offset=away*std::cos(angle)+cross(up,away)*std::sin(angle);
            eye=street.block.camera(pivot,pivot+offset*reach+up*.038f);
            float clipped=len((eye-pivot).xy());
            if(clipped>=reach-.001f)break;
            reach=clipped;
        }
        V aim=cook-cross((cook-eye).xy(),up)*.208f-up*.184f;
        camera={eye,aim,30.f};
        return;
    }
    const V forward=fwd(viewAngle),side=right(viewAngle);
    if((scenePage()==Page::Visit||scenePage()==Page::Card)&&street.near!=Place::Count){
        const auto& front=landmark(street.near);
        V along=cross(up,front.outward);
        V pivot=front.door+up*1.31f;
        V desire=pivot+front.outward*3.98f+along*(1.91f-.21f*smooth(age/4))+up*.42f;
        V eye=street.block.camera(pivot,desire);
        camera={eye,pivot-along*.41f+up*.095f,36};
        return;
    }
    V pivot=walking+up*1.32f;
    V eye=street.block.camera(pivot,pivot-forward*3.65f+side*.42f+up*.18f);
    float nearWall=clamp((2.68f-len(eye-pivot))/1.76f);
    float dash=smooth((len(velocity)-2.1f)*.38f);
    V target=pivot+forward*(1.11f-.79f*nearWall)+side*(.45f-.41f*nearWall)-up*.19f;
    camera={eye,target,39.f+nearWall*15.f+dash*4.f};
}
void Game::districtPeople(){
    fishers::draw(motion,camera,walking,street.elapsed,street.late,aspect);
    V sight=unit(camera.target-camera.eye);
    const auto& stall=landmark(Place::Noodles);
    const V counterOrigin=stall.door-stall.outward*.9f;
    const V toOki=counterOrigin-cross(up,stall.outward)*.45f-stall.outward*1.08f+up*1.48f-camera.eye;
    const float range=len(toOki);
    const bool atCounter=street.near==Place::Noodles&&scenePage()==Page::Visit;
    if(atCounter||(range<19&&dot(toOki,sight)>.29f*range&&dot(camera.eye-counterOrigin,stall.outward)>0)){
        const bool answered=visit().place==Place::Noodles&&career.visited(day());
        drawOki(motion,counterOrigin,stall.outward,atCounter?sceneAge()+(answered?.61f:0.f):sceneTime,
                walking+up*1.67f,atCounter,atCounter||range<4.7f?2:range<9.6f?1:0);
    }
    for(int i=0;i<Harbor::pedestrianCount;++i){
        Pose p;
        p.pos=street.block.pedestrian(i,street.elapsed,p.angle);
        V to=p.pos+up-camera.eye;
        if(len2(to)>46*46||dot(to,sight)<.31f*len(to))continue;
        // Pass the coach on the open side of the pavement. Never shift a foot
        // through a shutter or bring a pedestrian across the lens in close-up.
        V delta=p.pos-walking;
        if(len2(delta)<1.21f){
            V lateral=right(p.angle);if(dot(lateral,delta)<0)lateral=-lateral;
            float nudge=.78f*(1-smooth((len(delta)-.35f)/.75f));
            p.pos=street.block.move(p.pos,lateral*nudge,.22f);
        }
        if(len2(p.pos-walking)<.20f||len2(p.pos-camera.eye.xy())<.58f)continue;
        p.kind=Kind::Spectator;p.variant=i+12;p.detail=0;
        p.move=Move::Walk;p.speed=.4f;p.time=street.elapsed;
        p.t=std::fmod(p.time*(1.037f+.071f*(i%5))/1.30f+.31f*i,1.f);
        drawActor(motion,p);
    }
}
} // namespace siraj
