#include "DayMarks.h"

namespace siraj {
using namespace design;
using namespace printshop;
namespace {
Text watch(int hundredths){
    return two(hundredths/6000)+":"+two((hundredths/100)%60)+"."+two(hundredths%100);
}
void disc(Press& p,Point2 xy,float r,Ink ink){
    for(int i=0;i<24;++i){
        float a=i*tau/24,b=(i+1)*tau/24;
        p.poly(xy,{xy.x+r*std::cos(a),xy.y+r*std::sin(a)},{xy.x+r*std::cos(b),xy.y+r*std::sin(b)},ink,ink,ink);
    }
}
void chart(Press& p,Game& g){
    auto& street=g.street;
    Place target=g.orderStop(g.selection);
    if(target!=street.previewPlace){
        street.previewPlace=target;street.preview.clear();
        if(target!=Place::Count)street.preview=street.block.route(g.walking,landmark(target).door);
    }
    float length=0;V at=g.walking;
    for(V q:street.preview){length+=len(q-at);at=q;}
    const auto key=[&](uint32_t k){return keyFor(k,g.padMode,g.psIcons());};
    Ink pavement{0x283c3c},block{0x101b1e},outlineInk{0x44605e};
    const float x=687,y=128,w=1154,h=786;
    auto pos=[](V v)->Point2{return {1264.f+v.x*7.38f,525.f-v.y*6.97f};};
    veil(p,.93f);
    p.rect(x,y,w,h,pavement);
    // A port plan printed from the same footprints used by the camera and feet.
    p.rect(x,y,w,43,Ink{0x184348});
    for(int j=0;j<3;++j)for(int i=0;i<25;++i)
        p.line(x+6+45*i+j*3,y+11+j*10,x+29+45*i+j*3,y+11+j*10,1.4f,ice.fade(.18f));
    for(int j=-5;j<=5;++j)p.rect(x,525+j*69.7f,w,1,chalk.fade(.052f));
    for(int i=-7;i<=7;++i)p.rect(1264+i*73.8f,y,1,h,chalk.fade(.052f));
    for(auto& b:street.block.solids){
        if(b.center.z+b.half.z<.36f||b.center.z-b.half.z>1.92f)continue;
        auto a=pos(b.center-b.half),z=pos(b.center+b.half);
        float lo=std::max(x,a.x),hi=std::min(x+w,z.x);
        float top=std::max(y,z.y),bottom=std::min(y+h,a.y);
        if(hi<=lo||bottom<=top)continue;
        bool building=(hi-lo)*(bottom-top)>560;
        if(building)p.rect(lo,top,hi-lo,bottom-top,outlineInk);
        float d=building?1.4f:0;
        p.rect(lo+d,top+d,std::max(1.f,hi-lo-d*2),std::max(1.f,bottom-top-d*2),block);
    }
    auto road=[&](Text label,float mx,float my,float size){
        p.type(label,mx,my,size,F::Condensed,ash.fade(.68f),2.9f,.5f);
    };
    road("YOKOHAMA BAY",1500,142,14);
    road("FISH MARKET",1129,390,17);
    road("EAST PIER",1579,394,16);
    road("WAREHOUSES",894,351,17);
    road("RAILWAY",1162,778,16);
    road("SOUTH QUAY",1555,650,17);
    if(target!=Place::Count){
        for(int sideIndex=0;sideIndex<2;++sideIndex){
            Point2 from=pos(g.walking);
            Ink color=sideIndex?red:black;
            for(V pt:street.preview){
                auto to=pos(pt);
                p.line(from.x,from.y,to.x,to.y,sideIndex?5:10,color);
                disc(p,to,sideIndex?2.6f:5.2f,color);
                from=to;
            }
        }
    }
    const auto entries=g.districtMenu();
    for(int i=0;i<int(Place::Count);++i){
        Place spot=g.orderStop(i);
        bool live=entries[i].enabled,picked=spot==target;
        Point2 marker=pos(landmark(spot).door);
        marker.y+=landmark(spot).outward.y<0?-21.f:21.f;
        float radius=picked?28.f:19.f;
        Ink color=picked?red:!live?ash.fade(.48f):i==1&&!g.sunday()&&!g.career.visited(g.day())?brass:chalk;
        disc(p,marker,radius+3,black);
        disc(p,marker,radius,color);
        p.type(two(i+1),marker.x,marker.y-(picked?10:7),picked?20:14,F::Condensed,black,.12f,.5f);
        if(live)g.hotspots.push_back({{marker.x-27,marker.y-27,54,54},i});
    }
    Point2 here=pos(g.walking);
    auto arrow=[&](float dx,float dy){
        auto q=local({dx,dy},g.heading);
        return Point2{here.x+q.x,here.y-q.y};
    };
    disc(p,here,15,black);
    p.poly(arrow(0,17),arrow(-10,-9),arrow(0,-5),ice,ice,ice);
    p.poly(arrow(0,17),arrow(10,-9),arrow(0,-5),ice,ice,ice);
    p.type("N",x+w-39,y+47,17,F::Condensed,chalk,0,.5f);
    p.line(x+w-39,y+78,x+w-39,y+110,2.5f,chalk);
    p.poly({x+w-39,y+70},{x+w-45,y+84},{x+w-33,y+84},chalk,chalk,chalk);
    p.rect(x+35,y+h-34,73.8f,3,chalk);
    p.rect(x+35,y+h-39,2,10,chalk);
    p.rect(x+107,y+h-39,2,10,chalk);
    p.type("10 m",x+119,y+h-41,14,F::Body,chalk,.3f);
    p.type("DAIGO",x+w-32,y+h-44,18,F::Condensed,ice,1.45f,1);
    p.poly({x+w-113,y+h-46},{x+w-123,y+h-26},{x+w-103,y+h-26},ice,ice,ice);
    corner(p,"YOKOHAMA",g.sunday()?"SUNDAY":"DAY "+two(g.day()+1),87,68);
    headline(p,"THE HARBOR",84,131,69,chalk,547);
    for(int i=0;i<int(entries.size());++i){
        bool active=i==g.selection,enabled=entries[i].enabled;
        const auto& item=entries[i];
        float py=247+58.f*i+(i==int(Place::Count)?21:0);
        if(active)p.slant(77,py,537,54,19,red);
        else rule(p,104,py+52,477,chalk.fade(.19f));
        Ink color=active?black:enabled?chalk:ash.fade(.42f);
        if(i<int(Place::Count))p.type(two(i+1),111,py+18,17,F::Condensed,active?black:red,1.1f);
        float mx=i==int(Place::Count)?112:163;
        p.type(upper(item.name),mx,py+13,cap(g,24),F::Condensed,color,1,0,286);
        if(!item.detail.empty())p.type(item.detail,587,py+19,cap(g,15),F::Condensed,
            active?black:enabled?brass:ash.fade(.5f),.94f,1,121);
        if(enabled)g.hotspots.push_back({{73,py,553,57},i});
    }
    if(target!=Place::Count){
        Text info=upper(landmark(target).name);
        if(!street.preview.empty())info+="    /    "+number(int(std::ceil(length)))+" M";
        headline(p,info,1840,65,31,chalk,858,1);
    }
    control(p,key(Accept),target==Place::Count?"Confirm":"Mark route",91,972,chalk,20,263,cap(g,17));
    if(!street.timed()&&target!=Place::Count)control(p,key(LightHit),"Walk there",391,972,chalk,20,242,cap(g,17));
    control(p,key(ReturnTo),"Close",684,972,chalk,20,226,cap(g,17));
    p.type(street.timed()?"ROADWORK":g.sunday()?"SUNDAY BEST":"HARBOR RUN     /     BEST",1646,975,17,F::Condensed,ash,1.24f,1);
    headline(p,street.timed()?watch(int(street.clock*100)):g.harborBest()?watch(g.harborBest()):"NO TIME",
        1840,969,28,red,169,1);
}
void stopPage(Press& p,Game& g){
    const Place site=g.street.near;
    side(p,g.prefs.contrast,692);
    corner(p,upper(landmark(site).name),g.sunday()?"SUNDAY":"DAY "+two(g.day()+1),109,89);
    const bool job=!g.sunday()&&site==g.visit().place,done=job&&g.career.visited(g.day());
    Text title,speaker,line;
    if(g.sunday()){
        speaker="DAIGO MORI";
        switch(site){
        case Place::Gym:{
            static constexpr const char* door[]={
                "Reached for my key again. Found a stick of chalk in my pocket. Ren must’ve put it there.",
                "The bell left a pale circle on this wall. Now when we ring it, the baker comes up with the first loaf.",
                "A kid came to see Ren’s belt. Spent ten minutes trying to get his heel into those little red shoes.",
                "I tried getting here at five. Ren was on his second cup of tea."
            };
            title="THE FRONT DOOR";line=door[g.finishBranch()];
            break;
        }
        case Place::Garage:
            title="THE ECHO";
            line="Sota likes the pier on Sundays. It’s quiet enough to hear the pads answer back from the far wall.";
            break;
        case Place::Highline:
            title="THE LONG WAY";
            line="Aya still makes me take the stairs sideways. She says she’s fixing my footwork.";
            break;
        case Place::Arena:
            title="THE REPLAY";
            line=g.finalWin()?"Ren stopped the tape two punches before the bell. ‘There, Coach. That’s where I want to start.’":
                "I keep counting out the combination that beat me. I taught him that one.";
            break;
        case Place::Station:
            title="FIRST TRAIN";
            line=g.finishBranch()==0?"The chalk wears thin where Sota pivots. He redraws his corner every time a train goes by.":
                "I can hear the train from here to the market. Forty seconds. Just enough time to wrap one hand.";
            break;
        case Place::Repair:
            title="THE SOLES";
            line="Mrs. Abe turns our boots over before she asks how training’s going. Hard to lie to her.";
            break;
        case Place::Baths:
            title="LOST AND FOUND";
            line="Sota left his towel here again. Mrs. Ono’s put his name on one of the hooks.";
            break;
        case Place::Noodles:{
            static constexpr const char* lunch[]={
                "I can bring lunch under the tracks if one of you brings my tray back this time.",
                "Tell Aya I’ve got a bone to pick with that baker. I’ve eaten three of his rolls and it’s barely ten.",
                "I asked Ren for a picture of him with the belt. You know what he sent me? A picture of his shoes.",
                "Ren called. He says if you’re still drinking his tea, you can pay for his lunch."
            };
            title="FOUR BOWLS";speaker="MR. OKI";line=lunch[g.finishBranch()];
            break;
        }
        case Place::Store:
            title="ONE, TWO";
            line="Cho’s daughter taps two tins together when she sees me. Jab, cross. I’m still waiting for the hook.";
            break;
        case Place::Lookout:
            title=upper(g.visit().title);speaker=upper(g.visit().speaker);line=g.visit().ask;
            break;
        case Place::Count:break;
        }
    }else if(job){
        const auto& v=g.visit();
        title=upper(v.title);speaker=upper(v.speaker);
        line=done?(g.career.helped(g.day())?v.afterFavor:v.afterClaim):v.ask;
    }else switch(site){
        case Place::Lookout:
            title="ROADWORK";speaker="THE QUAY TO TIDEWAY";
            line="Run past the market, Pier Nine and the shoe shop, then finish outside the gym. Your first run each day gives you eight extra stamina for the fight.";
            break;
        case Place::Station:
            title="THE LOCAL";speaker="BAYSIDE STATION";
            line="The station guard still lets the gym kids ride the shuttle for free. He thinks I don't know he pays the difference.";
            break;
        case Place::Repair:
            title="ON THE SHELF";speaker="DAIGO MORI";
            line="The first time I had my boots fixed here, Mrs. Abe took a ticket to the fight as payment. Front row. She hasn't missed one since.";
            break;
        case Place::Baths:
            title="LAST ENTRY";speaker="DAIGO MORI";
            line="We used to weigh in on the old brass scale by the door. Ren would slip a coin into my pocket when I wasn't looking.";
            break;
        case Place::Store:
            title="ON CREDIT";speaker="DAIGO MORI";
            line="Cho keeps a separate tab for the gym. Every month I pay for tape, ice and three melon sodas. Every month the same three sodas.";
            break;
        case Place::Noodles:
            title="COUNTER SEAT";speaker="DAIGO MORI";
            line="Oki's is the only place still open after the fights. He takes the mirror down on those nights.";
            break;
        default:
            title="HOUSE LIGHTS";speaker="DAIGO MORI";
            line="My name isn't on the board here tonight. The weigh-in is over at "+Text(g.contract().venueName)+".";
    }
    headline(p,title,104,203,68,chalk,633);
    slashes(p,108,314,21,red);
    p.type(speaker,164,314,21,F::Condensed,red,1.6f,0,562);
    desc(p,g,line,112,381,621,21.5f);
    if(job&&done){
        p.type(g.career.helped(g.day())?"TONIGHT     /     +15 FOCUS":"PAID     /     ¥6,000",112,621,20,F::Condensed,ice,1.65f);
    }else if(site==Place::Lookout){
        p.type(g.harborBest()?(g.sunday()?"SUNDAY BEST     /     ":"PERSONAL BEST     /     ")+watch(g.harborBest()):"ROADWORK     /     4 GATES",
               112,621,19,F::Condensed,brass,1.3f);
    }
    p.choices(g,111,680,631,61,2);
    back(p,g,114,972);
}
void pointer(Press& p,Game& g){
    auto& street=g.street;
    V delta=street.waypoint()-g.walking;
    float theta=wrap(yaw(delta)-g.viewAngle);
    float x=943,y=104;
    auto rotate=[&](float a,float b){
        return Point2{x+a*std::cos(theta)-b*std::sin(theta),y+a*std::sin(theta)+b*std::cos(theta)};
    };
    const auto& target=landmark(street.target);
    p.slant(891,54,374,96,31,black.fade(g.prefs.contrast?1.f:.84f));
    p.poly(rotate(0,-22),rotate(-15,15),rotate(0,7),red,red,red);
    p.poly(rotate(0,-22),rotate(15,15),rotate(0,7),red,red,red);
    headline(p,upper(target.name),987,76,cap(g,26),chalk,255);
    Text info=number(int(std::ceil(street.remaining)))+" M";
    if(street.timed())info+="   /   GATE "+number(street.race)+" OF 4";
    else if(street.assisted)info+="   /   WALKING";
    p.type(info,987,116,cap(g,17),F::Condensed,ash,1.38f,0,234);
}
} // namespace
void Press::district(Game& g){
    if(g.page==Page::Chart){chart(*this,g);return;}
    if(g.page==Page::Visit){stopPage(*this,g);return;}
    auto& st=g.street;
    auto key=[&](uint32_t k){return keyFor(k,g.padMode,g.psIcons());};
    const float l=leftEdge(*this),t=topEdge(*this);
    if(st.marked)pointer(*this,g);
    if(st.timed()){
        shade(l,t,582-l,243-t,black.fade(.87f),black.fade(0),true);
        slashes(*this,90,71,20,red);headline(*this,"ROADWORK",142,71,21,red);
        headline(*this,watch(int(st.clock*100)),85,106,cap(g,52),chalk);
    }else if(st.resultTime>0){
        const float a=smooth(st.resultTime*3.f);
        shade(l,t,693-l,331-t,black.fade(.93f*a),black.fade(0),true);
        stamp(*this,103,89,19,(st.personalBest?red:ice).fade(a),-.33f);
        headline(*this,st.personalBest?(g.sunday()?"SUNDAY BEST":"PERSONAL BEST"):"ROADWORK COMPLETE",
                 139,75,cap(g,24),chalk.fade(a),456);
        headline(*this,watch(st.lastHundredths),82,111,cap(g,54),chalk.fade(a),370);
        Text result=st.personalBest?"":"Best   "+watch(g.harborBest());
        if(g.sunday()&&st.personalBest)result="Until you leave the harbor";
        if(st.earnedStamina)result+=Text(result.empty()?"":"     /     ")+"+8 stamina tonight";
        type(result,86,192,cap(g,19),F::Body,chalk.fade(a),.4f,0,505);
    }else if(st.elapsed<5.9f&&g.prefs.hints){
        float a=smooth((5.9f-st.elapsed)*1.26f);
        shade(l,t,756-l,300-t,black.fade(.83f*a),black.fade(0),true);
        stamp(*this,105,99,30,red.fade(a),-.33f);
        headline(*this,"FISH MARKET",157,67,41,chalk.fade(a));
        type(g.sunday()?"YOKOHAMA    /    SUNDAY":st.late?"YOKOHAMA    /    EVENING":"YOKOHAMA    /    MORNING",
             159,128,16,F::Condensed,chalk.fade(a),3.14f);
    }
    if(!st.timed()&&st.near!=Place::Count){
        const auto& front=landmark(st.near);
        Text action=front.name;
        if(st.near==g.visit().place)action="Talk to "+Text(g.visit().speaker);
        else if(!g.sunday()){
            if(st.near==Place::Gym)action="Enter Tideway Gym";
            else if(st.near==g.venueStop())action="View fight card";
            else if(st.near==Place::Lookout)action="Start roadwork";
        }else if(st.near==Place::Noodles)action="Talk to Mr. Oki";
        float w=std::max(281.f,measure(action,F::Body,cap(g,17),.5f)+142);
        slant(943-w*.5f,875,w,73,22,black.fade(.92f));
        slant(943-w*.5f,875,6,73,22,red);
        control(*this,key(Use),action,985-w*.5f,893,chalk,20,w-49,cap(g,17));
        g.hotspots.push_back({{941-w*.5f,872,w+29,80},0});
    }
    const bool showControls=g.mouseMode||(g.prefs.hints&&(st.elapsed<8||st.timed()||st.marked||len2(g.velocity)<.05f));
    if(showControls||g.sunday()){
        shade(l,921,ww,159-t,black.fade(0),black.fade(.83f),true);
        if(g.sunday()){
            control(*this,key(PauseGame),"Pause / return to ending",1212,986,chalk,20,427,cap(g,17));
            g.hotspots.push_back({{1199,973,442,67},3});
        }
        if(!showControls)return;
        control(*this,key(g.padMode?Straight:TabNext),"Harbor map",87,986,chalk,20,250,cap(g,17));
        g.hotspots.push_back({{77,973,275,67},1});
        if(st.marked&&!st.timed())control(*this,key(LightHit),st.assisted?"Stop walking":"Walk there",349,986,chalk,20,260,cap(g,17));
        if(!st.assisted)control(*this,key(Dash),"Run",1668,986,chalk,20,212,cap(g,17));
        if(st.marked&&!st.timed())g.hotspots.push_back({{336,973,259,67},2});
    }
}
} // namespace siraj
