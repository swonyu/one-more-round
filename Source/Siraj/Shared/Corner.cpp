#include "Design.h"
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
        desc(*this,g,a.trait,x,557,584,19);
        type("WINNER’S PURSE",x,685,19,F::Condensed,ash,1.1f);
        type(cash(entry.purse),700,681,26,F::Condensed,ice,.45f,1);
        if(c.classes()<2)type(c.classes()?"One class left today":"Two classes left today",x,734,17,F::Body,brass);
        choices(g,115,818,531,68);
        return;
    }
    bool won=c.night>0&&(c.record&(1<<(c.night-1)));
    corner(*this,"NIGHT "+two(c.night),"TIDEWAY GYM");
    type(upper(entry.chapter),104,171,72,F::Display,chalk,-1.f,0,679);
    desc(*this,g,won?entry.victoryLine:entry.lossLine,x,301,658,21);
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
void fighter(Press& p,const Game& g,int index){
    const auto& q=g.bout.fighter[index];
    bool away=index==1;
    auto accent=away?ice:red;
    float side=away?1.f:0.f;
    float x=away?1105:91;
    float w=724;
    float start=x+side*w;
    const auto& a=athletes[q.actor];
    if(g.prefs.contrast)p.slant(x-22,43,w+48,126,10,black.fade(.94f));
    p.type(a.surname,start,66,cap(g,31),F::Condensed,chalk,1.25f,side,357);
    if(!away)p.type("YOU",x+153,80,13,F::Condensed,red,1);
    auto rounds=away?g.bout.opponentRounds:g.bout.playerRounds;
    for(int j=0;j<2;++j){
        float tx=away?x+8+20*j:x+w-18-20*j;
        p.slant(tx,81,14,14,3,j<rounds?accent:chalk.fade(.25f));
    }
    float life=clamp(q.hp/q.maxHp),trail=clamp(q.trail/q.maxHp);
    p.slant(x-3,110,w+6,29,5,black.fade(.92f));
    meter(p,x,113,w,23,trail,chalk.fade(.68f),away);
    float fill=w*life;
    if(fill>.1f){
        p.slant(away?x+w-fill:x,113,fill,23,3,accent);
        p.slant(away?x+w-fill:x,113,fill,3,2,chalk.fade(.38f));
        if(life<.22f)p.slant(away?x+w-fill:x,113,fill,23,3,chalk.fade(.23f*(1+std::cos(9*g.global))));
    }
    for(int i=1;i<=9;++i)p.slant(x+i*w*.1f,113,1.8f,23,3,black.fade(.46f));
    float gas=clamp(q.gas/q.maxGas);
    meter(p,x,145,w,7,gas,gas<.21f?brass:chalk,away);
    if(g.bout.practice||g.prefs.hints){
        p.type("STAMINA",start,165,12,F::Condensed,ash,1.5f,side);
    }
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
    int sec=std::clamp(int(std::ceil(b.remaining)),0,75);
    Text timer=b.practice?"FREE":number(sec/60)+":"+two(sec%60);
    slant(864,48,190,111,12,black.fade(g.prefs.contrast?1:.92f));
    type(b.practice?"PRACTICE":"ROUND "+number(b.round),960,62,16,F::Condensed,ash,2,.5f);
    type(timer,960,93,cap(g,40),F::Display,sec<=10&&!b.practice?red:chalk,0,.5f,163);
    const auto& p=b.fighter[0];
    shade(l,795,ww,285-t,black.fade(0),black.fade(g.prefs.contrast?1:.87f),true);
    bool drive=p.focus>=50;
    type("FOCUS",96,916,17,F::Condensed,chalk,2);
    type(number(int(p.focus)),420,907,27,F::Condensed,drive?red:chalk,.4f,1);
    meter(*this,96,950,324,13,p.focus/100,drive?red:brass);
    slant(256,946,4,22,3,black);
    if(drive)cue(keyFor(Finish,g.padMode,g.psIcons()),"Drive ready",96,987,true);
    else type("Drive needs 50",96,990,15,F::Body,ash,.3f);
    if(g.prefs.hints){
        const uint32_t keys[]={LightHit,Straight,Hook,RoundKick,Cover,Slip};
        const float x[]={594,758,958,1148,1319,1598};
        for(int i=0;i<6;++i)cue(keyFor(keys[i],g.padMode,g.psIcons()),buttonName(keys[i]),x[i],955,p.guarding&&i==4);
    }else cue(keyFor(PauseGame,g.padMode,g.psIcons()),"Pause",1624,970);
    if(b.announce>0&&!b.headline.empty()){
        float fade=clamp(b.announce*6);
        bool start=b.clock<1.15f;
        float size=start?67:39;
        float y=start?285.f:225.f;
        float width=measure(b.headline,F::Display,size,.5f)+62;
        slant(960-.5f*width,y-17,width,size+34,10,black.fade(.83f*fade));
        type(b.headline,960,y,size,F::Display,(start?chalk:red).fade(fade),.5f,.5f,942);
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
