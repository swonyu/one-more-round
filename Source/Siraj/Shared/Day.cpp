#include "DayMarks.h"
namespace siraj {
using namespace design;
namespace {
const char* who[]={"Ren","Aya","Sota","Front desk","Fight tonight"};
const char* method[]={"FAST HANDS","HOLD THE LINE","OPEN SPACE","STEP & TURN","READ THE ROOM"};
const char* specialty[]={"Power","Stamina","Health"};
const char* effects[]={
    "Ren will learn to keep the pressure on. Start with two jabs and build a combination.",
    "Show Ren how to slip a strike and answer it. He’ll watch your timing in the final.",
    "Give Ren room to work on his kick. He’ll learn to keep you at the edge of his reach.",
    "Follow Aya’s steps and slip on the count. Moving together builds your stamina.",
    "Catch Sota’s rhythm. Guard on the beat and take the opening he gives you."};
const char* topics[]={"Pad work","Footwork","Defense"};
const char* directions[]={"UP","LEFT","RIGHT","DOWN","RB"};
Text whoKey(int i,const Game& game){return game.padMode?Text(i==4&&game.psIcons()?"R1":directions[i]):number(i+1);}
void footer(Press& p,const Game& g,std::string_view name,float x=112){
    p.cue(keyFor(Accept,g.padMode,g.psIcons()),name,x,957);
    p.cue(keyFor(ReturnTo,g.padMode,g.psIcons()),"Back",x+(g.padMode?201:243),957);
}
}
void Press::chapter(Game& g){
    if(g.page==Page::Epilogue){
        side(*this,true,732);
        const bool home=g.career.paid();
        const bool upstairs=!home&&g.finalWin();
        corner(*this,upstairs?"TWO DAYS LATER":"THE NEXT MORNING",
               home?"TIDEWAY GYM":upstairs?"ABOVE THE BAKERY":"BAYSIDE STATION");
        type(upper(g.ending()),103,188,76,F::Display,chalk,-.8f,0,691);
        Text line;
        if(g.career.paid()){
            line=g.finalWin()?"The envelope was on my desk, full to the flap. Ren beat me to the gym that morning. He’d already put the kettle on.":
                "The rent was paid. At six, Ren turned up with his belt and the little red shoes. He wanted to put them on the same shelf.";
        }else {
            line=g.finalWin()?"I won the belt. Two days later I handed over the keys. Aya found us a room above a bakery. We hung the bell before we brought in the mats.":
                "I locked the shutter for the last time. Under the railway, Ren had chalked a ring on the ground. All three of them were waiting for me.";
        }
        desc(*this,g,line,112,337,635,22);
        rule(*this,112,567,622);
        Text record=number(g.career.wins)+(g.career.wins==1?" WIN     ":" WINS     ")+
            number(g.career.kos)+" KO     "+number(g.career.students)+(g.career.students==1?" CLASS":" CLASSES");
        type(record,112,601,22,F::Condensed,chalk,1.3f,0,613);
        envelope(*this,g,112,680,619);
        choices(g,114,794,485,66);
        return;
    }
    film(g);
}
void Press::gym(Game& g){
    float l=leftEdge(*this),t=topEdge(*this);
    float bg=g.prefs.contrast?.99f:.88f;
    using namespace printshop;
    bool done=g.career.classes()>=2;
    Text detail=done?"CLASSES FINISHED":number(2-g.career.classes())+(g.career.classes()?" CLASS LEFT TODAY":" CLASSES LEFT TODAY");
    ledger(*this,g,upper(g.contract().chapter),detail);
    // A small stamped marker sits above each station in view.
    V f=unit(g.camera.target-g.camera.eye),r=unit(cross(f,up)),u=cross(r,f);
    float focal=hh*.5f/std::tan(g.camera.fov*pi/360);
    if(g.prefs.hints){
        for(int j=0;j<5;++j){
            if((j<3&&(g.career.taughtToday(j)||done))||j==g.nearby)continue;
            V pt=stations[j]+V{j<3?(j==2?.53f:-.53f):0.f,j==4?-.4f:0.f,j<3?2.16f:j==4?2.23f:1.6f};
            V dir=pt-g.camera.eye;
            float z=dot(dir,f);if(z<.58f)continue;
            float x=960+dot(dir,r)*focal/z,y=540-dot(dir,u)*focal/z;
            if(x<90||x>1830||y<201||y>779)continue;
            Text k=whoKey(j,g);
            float w=std::max(41.f,measure(k,F::Condensed,16)+24);
            slant(x-w*.5f,y-19,w,37,3,black.fade(.90f));
            Ink color=g.waypoint==j||j==4?red:chalk;
            poly({x-6,y+24},{x+6,y+24},{x,y+30},color,color,color);
            type(k,x,y-9,16,F::Condensed,color,.6f,.5f);
            g.hotspots.push_back({{x-w*.5f-6,y-24,w+12,56},j});
        }
    }
    shade(l,823,ww,257-t,black.fade(0),black.fade(bg),true);
    if((g.prefs.hints||g.mouseMode)&&g.nearby<0){
        slant(1516,827,340,59,29,black.fade(.89f));
        control(*this,keyFor(g.padMode?Straight:TabNext,g.padMode,g.psIcons()),"Explore harbor",1543,838,chalk,20,298);
        g.hotspots.push_back({{1510,820,389,76},6});
    }
    if(g.nearby>=0 && g.waypoint<0){
        int j=g.nearby;
        Text action=j<3?"Teach "+Text(who[j]):j==3?"Check the desk":"Tonight’s fight";
        if(j<3&&(g.career.taughtToday(j)||done))action="Class finished";
        const Text key=keyFor(Use,g.padMode,g.psIcons());
        float w=measure(action,F::Condensed,25,.5f)+115;
        slant(960-w*.5f,821,w,60,7,black.fade(.98f));
        slant(967-w*.5f,827,51,48,5,red);
        if(!symbol(key,995-w*.5f,851,23,black))type(key,995-w*.5f,840,22,F::Condensed,black,.2f,.5f);
        type(action,1037-w*.5f,839,25,F::Condensed,chalk,.5f);
        g.hotspots.push_back({{960-w*.5f,821,w,61},7});
    }
    if(!g.prefs.hints){
        cue(keyFor(ViewHelp,g.padMode,g.psIcons()),"Controls",95,977);
        g.hotspots.push_back({{81,950,269,82},5});return;
    }
    const float x[6]={71,343,604,864,1184,1630};
    const Ink orange{0xff4c11};
    slant(l-62,927,ww+90,91,46,black.fade(g.prefs.contrast?1.f:.77f));
    shade(52,1017,1815,1.45f,chalk.fade(.63f),chalk.fade(.3f));
    for(int j=0;j<5;++j){
        float pos=x[j],end=x[j+1];
        bool taught=j<3&&(g.career.taughtToday(j)||done);
        Text k=whoKey(j,g);
        bool at=g.waypoint==j||(g.waypoint<0&&g.nearby==j);
        bool selected=!taught&&(at||(j==4&&g.waypoint<0&&g.nearby<0));
        if(selected){
            slant(pos-16,929,end-pos-45,84,41,orange);
            slant(end-49,929,10,84,41,orange);slant(end-33,929,9,84,41,orange);
        }else if(j<4)line(end-23,993,end+2,945,2,chalk.fade(.78f));
        Ink color=(selected?black:chalk).fade(taught?.60f:1);
        Ink ground=selected?orange:black;
        activity(*this,j,pos+7,940,.91f,color,ground);
        float w=std::max(36.f,measure(k,F::Condensed,18,.8f)+18);
        float keyX=pos+77;
        slant(keyX,947,w,32,11,color);
        headline(*this,k,keyX+5+w*.5f,954,18,ground,w-7,.5f,.15f);
        float tx=keyX+w+21,span=end-tx-(selected?36.f:25.f);
        headline(*this,upper(who[j]),tx,selected?943:948,cap(g,selected?34.f:26.f),color,span,0,.185f);
        Text sub=j<3?(taught?(g.career.taughtToday(j)?"DONE":"CLOSED"):topics[j]):j==3?"Repairs":g.contract().venueName;
        headline(*this,upper(sub),tx,986,cap(g,13.5f),color,span,0,.13f,1.f,.18f);
        g.hotspots.push_back({{pos,925,end-pos,90},j});
    }
    Text help=keyFor(ViewHelp,g.padMode,g.psIcons());
    float width=std::max(36.f,measure(help,F::Condensed,18)+18);
    slant(1661,953,width,33,12,chalk);
    headline(*this,help,1666+width*.5f,961,17,black,width-8,.5f);
    headline(*this,"CONTROLS",1684+width,961,19,chalk,1867-(1684+width),0,.15f,1,.045f);
    g.hotspots.push_back({{1642,934,250,82},5});
}
void Press::coach(Game& g){
    const int i=g.selectedPupil;auto& d=g.drill;
    if(g.page!=Page::Lesson){
        side(*this,g.prefs.contrast,511);
        bool results=g.page==Page::Grade;
        corner(*this,results?"CLASS REPORT":"MORNING CLASS","DAY "+two(g.day()+1));
        type(upper(athletes[i+1].name),104,196,75,F::Display,chalk,-1.25f,0,641);
        type((upper(specialty[i])+"    LV "+two(g.career.skill(i))),112,320,23,F::Condensed,red,1.7f);
        if(!results){
            int topic=i==0?g.selection:i+2;
            bool last=g.selection==int(g.menu().size())-1;
            desc(*this,g,last?"Return to the floor. You can still teach this student later today.":effects[std::clamp(topic,0,4)],112,398,538,20);
            choices(g,115,588,542,69);
            footer(*this,g,"Choose drill");return;
        }
        for(int n=0;n<3;++n)slant(113+n*78.f,406,67,13,3,n<d.stars?red:chalk.fade(.22f));
        Text rating=d.stars==3?"Sharp work.":d.stars==2?"Good rhythm.":d.stars==1?"Getting there.":"Back to basics.";
        type(rating,112,465,38,F::Condensed,chalk);
        const Text labels[]={"Correct","Perfect timing","Longest streak","Class fee"};
        const Text values[]={number(d.right)+" / "+number(d.count),number(d.precise),number(d.best),"+"+cash(d.fee)};
        for(int n=0;n<4;++n){
            float y=564+54*n;
            rule(*this,113,y-14,501);
            type(labels[n],113,y,cap(g,18),F::Body,ash);
            type(values[n],614,y,22,F::Condensed,n==3?ice:chalk,.5f,1);
        }
        choices(g,115,844,480,68);
        return;
    }
    float l=leftEdge(*this),t=topEdge(*this);
    shade(l,t,ww,231-t,black.fade(.9f),black.fade(0),true);
    corner(*this,method[d.topic],upper(athletes[i+1].name),108,76);
    type(two(d.right)+" / "+two(d.count),1807,67,37,F::Condensed,chalk,1,1);
    shade(l,534,ww,340,black.fade(0),black.fade(g.prefs.contrast?1.f:.94f),true);
    rect(l,874,ww,206-t,black.fade(g.prefs.contrast?1.f:.94f));
    const float distance=270;
    float window=std::min(d.pace*.4f,g.prefs.difficulty==0?.37f:g.prefs.difficulty==2?.215f:.285f);
    float width=distance*window/d.pace;
    float pos=(d.timer-1.3f)/d.pace;
    rect(960-width,804,width*2,108,red.fade(.19f));
    line(960-width,796,960-width,916,2,red);line(960+width,796,960+width,916,2,red);
    line(960,788,960,921,3,chalk.fade(.6f));
    rule(*this,245,915,1430);
    for(int j=0;j<d.count;++j){
        float x=960+(j-pos)*distance;
        if(x<204||x>1726)continue;
        float fade=smooth((x-204)/162.f)*smooth((1726-x)/162.f);
        bool past=j<d.index||(j==d.index&&d.taken);
        bool on=std::abs(960-x)<=width&&!past;
        const Text key=keyFor(d.queue[j],g.padMode,g.psIcons());
        float w=isSymbol(key)?62.f:std::max(60.f,measure(key,F::Condensed,28,1)+36);
        Ink c=(on?red:chalk).fade(fade*(past?.25f:1));
        slant(x-w*.5f,811,w,55,5,c);
        if(!symbol(key,x+2,838,29,black.fade(fade)))type(key,x+2,824,28,F::Condensed,black.fade(fade),1,.5f);
        type(upper(buttonName(d.queue[j])),x,882,17,F::Condensed,c,2,.5f);
    }
    if(d.feedback>0){
        Text label=d.result==2?"PERFECT":d.result==1?"GOOD":d.result<0?"LATE":"MISSED";
        type(label,960,681+16*smooth(d.feedback/.35f),46,F::Display,(d.result>0?ice:red).fade(clamp(d.feedback*6)),1,.5f);
    }else if(d.timer<1.18f)type("GET READY",960,688,41,F::Display,chalk,1,.5f);
    type("Tap the key as it crosses the center line",960,974,cap(g,18),F::Body,chalk,0,.5f);
    if(d.streak>=2)type(number(d.streak)+" IN A ROW",1784,975,19,F::Condensed,ice,1,1);
}
}
