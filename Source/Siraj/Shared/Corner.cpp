#include "Design.h"
#include "Lettering.h"
namespace siraj {
using namespace design;
void Press::bill(Game& g){
    bool receipt=g.page==Page::Receipt, desk=g.page==Page::Desk;
    const auto& c=g.career;
    const auto& entry=season[receipt?std::clamp(c.night-1,0,nights-1):g.day()];
    side(*this,g.prefs.contrast,receipt?758.f:656.f);
    auto x=113.f;
    if(desk){
        corner(*this,"FRONT DESK","DAY "+two(g.day()+1));
        type("REPAIRS",103,182,84,F::Display,chalk,-.8f);
        envelope(*this,g,x,332,602);
        choices(g,115,436,596,69);
        if(g.selection>=0&&g.selection<3){
            desc(*this,g,upgrades[g.selection].purpose,x,766,584,20);
            type("AFTER PURCHASE    "+cash(c.cash-upgrades[g.selection].price),x,863,16,F::Condensed,brass,1.3f);
        }else desc(*this,g,"Repairs come out of the same envelope as the rent. Each upgrade lasts for the rest of the week.",x,767,579,19);
        back(*this,g,x,961);return;
    }
    if(!receipt){
        const auto& a=athletes[entry.opponent];
        corner(*this,"TONIGHT","DAY "+two(g.day()+1));
        type(upper(entry.venueName),103,171,87,F::Display,chalk,-1,0,617);
        type(upper(entry.ringNote),113,298,21,F::Condensed,red,1.6f);
        rule(*this,x,362,588);
        portrait(*this,entry.opponent,x,395,119);
        type(upper(a.name),261,411,39,F::Condensed,chalk,.5f,0,440);
        type(a.style,261,476,19,F::Body,ash,0,0,438);
        const char* scouting=entry.opponent==8?
            "Kuroda retires tonight, win or lose. You’re first reserve. Watch his long reach and save power for his guard.":a.trait;
        desc(*this,g,scouting,x,548,584,19);
        type("WINNER’S PURSE",x,685,19,F::Condensed,ash,1.1f);
        type(cash(entry.purse),700,681,26,F::Condensed,ice,.45f,1);
        if(c.classes()<2)type(c.classes()?"Taking this fight skips one class":"Taking this fight skips both classes",
                              x,734,cap(g,17),F::Body,brass,0,0,584);
        choices(g,115,795,589,65);
        return;
    }
    bool won=c.night>0&&(c.record&(1<<(c.night-1)));
    corner(*this,"NIGHT "+two(c.night),"TIDEWAY GYM");
    type(upper(entry.chapter),104,171,72,F::Display,chalk,-1.f,0,679);
    const bool onPoints=c.completed&&won&&!g.bout.knockout;
    const char* reaction=onPoints?
        "They read my name out twice. Ren was already leaning through the ropes, asking Aya if she’d kept the scorecards.":
        won?entry.victoryLine:entry.lossLine;
    desc(*this,g,reaction,x,301,658,21);
    const Text rows[]={"Class fees",won?"Winner’s purse":"Show money","Fight bonus"};
    const int amount[]={g.lastFee,c.lastPay,c.lastBonus};
    for(int i=0;i<3;++i){
        float y=511+58*i;
        rule(*this,x,y-19,631);
        type(rows[i],x,y,cap(g,18),F::Body,ash);
        type("+"+cash(amount[i]),x+631,y-4,23,F::Condensed,amount[i]?ice:ash,1,1);
    }
    envelope(*this,g,x,742,631);
    choices(g,114,870,516,72);
}
namespace {
using namespace printshop;
constexpr Ink bellOrange{0xff510f},jade{0x87eccb},bone{0xffefd8},tar{0x090d0f};
void cornerImage(Press& p,int id){
    bool away=id!=0;
    int cell=std::clamp(id-1,0,7);
    float x=away?1751:0,y=36,w=169,h=158;
    Ink tint=away?jade:bellOrange;
    p.slant(x-13,y-2,w+6,h+4,32,bellOrange);
    Rand r{1412};
    // Sample the actual menu and cast photographs. Clip each row against the
    // torn diagonal corner of the poster, preserving the eyes and jaw.
    for(int j=0;j<44;++j){
        float t=j/44.f,step=1/44.f;
        float a=away?clamp(.32f*(1-t)+r.real(-.014f,.02f)):.0f;
        float b=away?1.f:clamp(.99f-.36f*t+r.real(-.012f,.022f));
        float u=away?.25f*(cell%4)+.012f:.835f;
        float v=away?.5f*(cell/4)+.013f:.151f;
        float du=away?.243f:-.213f,dv=away?.44f:.347f;
        p.pic(away?Sheet::Cast:Sheet::Photo,x+w*a,y+h*t,w*(b-a),h*step+.05f,Ink{0xffeedd},u+du*a,v+dv*t,du*(b-a),dv*step);
    }
    p.shade(x,y+h*.79f,w,h*.21f,tar.fade(0),tar.fade(.76f),true);
    for(int i=0;i<92;i++){
        float t=r.real(0,1);
        float u=away?.32f*(1-t):.99f-.36f*t;
        float size=r.real(.6f,4.2f);
        p.slant(x+u*w+r.real(-12,16),y+t*h,size,r.real(.6f,3),1.6f,
                (i%4?bellOrange:tar).fade(r.real(.25f,.97f)));
    }
    p.slant(away?x+9:x,y+h-2,w-8,3,1,tint);
}
void fighter(Press& p,const Game& g,int index){
    const auto& q=g.bout.fighter[index];
    const bool away=index==1;
    const auto accent=away?jade:bellOrange;
    const auto& athlete=athletes[std::clamp(q.actor,0,8)];
    const float x=away?1092:180,w=627,skew=17;
    float end=x+w;
    if(g.prefs.contrast)p.slant(x-17,54,w+42,149,35,tar.fade(.98f));
    cornerImage(p,q.actor);
    float capH=cap(g,48.f);
    if(away){
        float nameWidth=headline(p,athlete.surname,1711,96-.5f*capH,capH,bone,403,1,.187f,1.08f,.004f);
        slashes(p,1711-nameWidth-89,77,36,bellOrange);
    }else{
        slashes(p,211,77,36,bellOrange);
        float nameWidth=headline(p,athlete.surname,292,96-.5f*capH,capH,bone,299,0,.187f,1.08f,.004f);
        float tag=292+nameWidth+22;
        p.slant(tag,82,73,32,15,bellOrange);
        headline(p,"YOU",tag+43,87,21,tar,55,.5f,.12f);
    }
    if(!g.bout.practice){
        auto rounds=away?g.bout.opponentRounds:g.bout.playerRounds;
        for(int j=0;j<2;++j){
            float tx=away?x+35+25*j:end-26-25*j;
            outline(p,tx,98,19,17,8,1.65f,bone.fade(.72f));
            if(j<rounds)p.slant(tx,98,19,17,8,accent);
        }
    }
    float life=clamp(q.hp/std::max(1.f,q.maxHp)),trail=clamp(q.trail/std::max(1.f,q.maxHp));
    p.slant(x-3,130,w+6,38,20,tar.fade(.95f));
    p.slant(x,134,w,30,skew,Ink{0x424242});
    auto band=[&](float f,Ink c){
        if(f>.0003f)p.slant(away?end-w*f:x,134,w*f,30,skew,c);
    };
    band(trail,bone.fade(.72f));band(life,accent);
    if(life<.2f)band(life,bone.fade(.16f*(1+std::cos(9*g.global))));
    for(int j=1;j<9;++j)p.slant(x+w*j/9.f,134,2.3f,30,skew,tar);
    p.rect(x+19,129,w,1.45f,bone);
    p.rect(x-2,168,w,1.45f,bone.fade(.87f));
    float gas=clamp(q.gas/std::max(1.f,q.maxGas));
    float left=away?x:x+93;
    p.slant(left,182,w-100,7,5,tar);
    const float length=(w-100)*gas;
    if(length>0)p.slant(away?left+w-100-length:left,182,length,7,5,gas<.25f?brass:bone);
    headline(p,gas<.25f?"TIRED":"STAMINA",away?end:x,177,cap(g,14),gas<.25f?brass:bone,82,away?1.f:0.f,.095f,1,.06f);
}
void banner(Press& p,const Game& game){
    const auto& b=game.bout;
    const int sec=std::clamp(int(std::ceil(b.remaining)),0,75);
    const char* cue="FREE";
    if(b.practice){
        switch(game.pattern){
        case Practice::Jab:cue="JAB";break;
        case Practice::Cross:cue="CROSS";break;
        case Practice::Hook:cue="HOOK";break;
        case Practice::Kick:cue="KICK";break;
        case Practice::OneTwo:cue="1 + 2";break;
        default:break;
        }
    }
    const Text timer=b.practice?cue:number(sec/60)+":"+two(sec%60);
    const Text venue=upper(venueLabel(game.arena()));
    const Text title=b.practice?(game.pattern==Practice::Free?"OPEN PRACTICE":"DEFENSE DRILL"):game.exhibition?"EXHIBITION":"PORT CROWN";
    p.shade(477,30,243,1.4f,bone.fade(0),bone);
    p.shade(1200,30,243,1.4f,bone,bone.fade(0));
    headline(p,title+"   /   "+venue,957,18,19,bone,359,.5f,.15f,1,.045f);
    slashes(p,1147,19,19,bellOrange);
    // A fan of screen-printed rays sits at the crest of the round clock.
    for(int j=0;j<11;++j){
        auto ray=[](float a,float r){return Point2{752+std::cos(a)*r,43-std::sin(a)*r};};
        float a=pi*j/11.f,c=pi*(j+.73f)/11.f;
        p.poly({752,43},ray(a,31),ray(c,31),bellOrange,bellOrange,bellOrange);
    }
    p.slant(824,57,218,140,55,tar.fade(game.prefs.contrast?1:.92f));
    outline(p,824,57,218,140,55,1.4f,bone.fade(.82f));
    p.rect(864,91,215,1.36f,bone.fade(.66f));
    p.slant(858,191,113,9,11,bellOrange);
    headline(p,b.practice?"PRACTICE":"ROUND "+number(b.round),969,66,18,bone,132,.5f,.112f,1,.06f);
    slashes(p,1031,65,19,bellOrange);
    const bool large=game.prefs.hud;
    headline(p,timer,951,large?97:102,large?82:72,sec<=10&&!b.practice?bellOrange:bone,large?195:171,.5f,.145f,1.07f,.005f);
}
}
void Press::ring(Game& g){
    const auto& b=g.bout;
    float l=leftEdge(*this),t=topEdge(*this);
    if(g.page==Page::Walkout){
        bool home=g.age<1.72f;
        const auto& a=athletes[home?0:g.foe()];
        float glide=43*(1-smooth((home?g.age:g.age-1.72f)/.32f));
        shade(l,550,ww,530-t,black.fade(0),black,true);
        rect(l,t,ww,72-t,black);rect(l,1008,ww,72-t,black);
        type((g.exhibition?"EXHIBITION":upper(g.contract().ringNote))+"    /    "+upper(venueLabel(g.arena())),107,31,15,F::Condensed,ash,1.9f);
        float x=home?110-glide:1810+glide,anchor=home?0.f:1.f;
        type(home?"TIDEWAY GYM":"OPPOSING CORNER",x,681,23,F::Condensed,home?red:ice,3,anchor);
        type(upper(a.name),x,745,105,F::Display,chalk,-1.3f,anchor,1159);
        type(a.style,x,899,23,F::Body,ash,.7f,anchor);
        cue(keyFor(Accept,g.padMode,g.psIcons()),"Skip",1612,1029);return;
    }
    if(g.page==Page::Break || g.page==Page::Verdict){
        bool verdict=g.page==Page::Verdict;
        bool win=(verdict?b.winner:b.judge)==0;
        veil(*this,.13f);side(*this,g.prefs.contrast,566);
        corner(*this,verdict?"FINAL BELL":"BACK TO YOUR CORNER",upper(venueLabel(g.arena())));
        const Text label=!verdict?"ROUND "+number(b.round):win?"VICTORY":"DEFEAT";
        type(label,101,190,99,F::Display,win?chalk:red,-1.3f,0,657);
        const Text result=verdict?(b.knockout?"KNOCKOUT":"JUDGES’ DECISION"):win?"ROUND TO MORI":"ROUND TO "+Text(athletes[g.foe()].surname);
        type(result,112,336,20,F::Condensed,win?red:ash,1.9f,0,568);
        type("MORI",113,437,24,F::Condensed,red,1);
        type(athletes[g.foe()].surname,684,437,24,F::Condensed,ice,1,1);
        const Text rows[]={"Landed","Clean slips","Best combo","Rounds"};
        for(int i=0;i<4;++i){
            float y=501+i*54;
            rule(*this,112,y-15,573);
            type(rows[i],399,y,cap(g,17),F::Body,ash,0,.5f);
            for(int j=0;j<2;++j){
                auto& f=b.fighter[j];
                Text value=i==0?number(f.landed)+" / "+number(f.thrown):number(i==1?f.slips:i==2?f.best:j?b.opponentRounds:b.playerRounds);
                type(value,j?684:113,y,21,F::Condensed,chalk,.54f,float(j),155);
            }
        }
        if(!verdict){
            Text hint=win?"Hold the center. A second round wins the fight.":athletes[g.foe()].trait;
            desc(*this,g,hint,113,760,570,18);
        }
        auto count=g.menu().size();
        choices(g,115,963-float(count)*66,548,66);
        return;
    }
    shade(l,t,ww,278-t,black.fade(g.prefs.contrast?1.f:.92f),black.fade(0),true);
    fighter(*this,g,0);fighter(*this,g,1);
    banner(*this,g);
    const auto& p=b.fighter[0];
    shade(l,847,ww,233-t,tar.fade(0),tar.fade(g.prefs.contrast?1:.91f),true);
    bool drive=p.focus>=50&&p.gas>=25;
    slant(48,947,343,109,53,tar.fade(.87f));
    slant(39,947,8,109,53,bellOrange);
    slashes(*this,91,953,28,bellOrange);
    headline(*this,"FOCUS",156,950,32,bone,138);
    headline(*this,number(int(p.focus)),395,948,36,drive?bellOrange:bone,84,1);
    outline(*this,79,997,312,15,7,1.8f,bone);
    if(p.focus>0)slant(79,997,312*clamp(p.focus/100),15,7,bellOrange);
    slant(234,994,3,21,10,bone);
    if(drive)control(*this,keyFor(Finish,g.padMode,g.psIcons()),"Drive ready",73,1018,bellOrange,18,259);
    else headline(*this,p.focus>=50?"RECOVER STAMINA":"DRIVE NEEDS 50",81,1027,cap(g,14),bone,286,0,.09f,1,.285f);
    if(g.prefs.hints){
        const uint32_t keys[]={LightHit,Straight,Hook,RoundKick,Cover,Slip};
        const float x[]={514,701,910,1110,1317,1568,1859};
        shade(419,1014,68,1.5f,bone.fade(.21f),bone);
        if(g.prefs.contrast)slant(477,976,1381,72,37,tar);
        for(int i=0;i<6;++i){
            if(i)slant(x[i]-28,998,2,30,9,bone.fade(.86f));
            control(*this,keyFor(keys[i],g.padMode,g.psIcons()),buttonName(keys[i]),x[i],994,
                (p.guarding&&i==4)||(p.move==Move::Evade&&i==5)||(p.technique==i&&i<4)?bellOrange:bone,
                20,x[i+1]-x[i]-40);
        }
        slant(1828,983,9,56,31,bellOrange);
        shade(1797,1038,39,1.5f,bone.fade(0),bone);
    }else control(*this,keyFor(PauseGame,g.padMode,g.psIcons()),"Pause",1624,988,bone);
    if(b.announce>0&&!b.headline.empty()){
        float fade=clamp(b.announce*6);
        bool start=b.headline.substr(0,5)=="ROUND"||b.headline=="PRACTICE";
        // The opening card clears when a strike starts. The clock already
        // holds the round number, so a fast opener never fights behind it.
        if(start){
            fade*=smooth(b.announce/.34f-.94f);
            if(b.fighter[0].attack()||b.fighter[1].attack())fade=0;
        }
        float size=start?46.f:43.f;
        float y=216.f;
        float width=std::min(start?740.f:473.f,measure(b.headline,F::Display,size,.4f));
        if(g.prefs.contrast)slant(925-.5f*width,y-10,width+61,size+27,22,tar.fade(.91f*fade));
        size_t first=points.size();
        auto ink=(start?bone:bellOrange).fade(fade);
        headline(*this,b.headline,963,y+5,size,tar.fade(.92f*fade),width,.5f,.33f);
        headline(*this,b.headline,960,y,size,ink,width,.5f,.33f);
        for(size_t j=first;j<points.size();++j)points[j].pos.y-=(points[j].pos.x-960)*.063f;
        streak(*this,940-width*.48f,y+size+14,width*1.21f,16,5.4f,bellOrange.fade(fade));
    }
    if(p.chains>1&&p.chainTimer>.04f){
        Ink ink=chalk.fade(smooth(p.chainTimer*5));
        type(number(p.chains),101,307,62,F::Display,ink,-1);
        type("HIT COMBO",106,389,17,F::Condensed,ink,2);
    }
    if((b.fighter[0].glow>0||b.fighter[1].glow>0)&&g.prefs.shake){
        int hit=b.fighter[0].glow>b.fighter[1].glow?0:1;
        float a=clamp(b.fighter[hit].glow/.16f)*.18f;
        Ink edge=hit==0?red:chalk;
        shade(hit==0?l:1920-l-315,t,315,hh,edge.fade(hit==0?a:0),edge.fade(hit==0?0:a));
    }
}
}
