#include "DayMarks.h"
namespace siraj {
using namespace design;
using namespace printshop;
void Press::film(Game& g){
    float l=leftEdge(*this),t=topEdge(*this);
    const bool intro=g.page==Page::Opening;
    const int speakerId=g.speaker();
    const float in=smooth(g.age/.39f);
    const bool lock=g.prefs.contrast!=0;
    auto key=[&](uint32_t button){return keyFor(button,g.padMode,g.psIcons());};
    rect(l,t,ww,82-t,Ink(0x040505));
    shade(l,645,ww,317,black.fade(0),black.fade(lock?1.f:.91f),true);
    rect(l,959,ww,121-t,Ink(0x040505));
    const bool ending=g.page==Page::AfterBell;
    const Text day=ending?(g.finishBranch()==1?"TWO DAYS LATER":"THE NEXT MORNING"):intro?"YOKOHAMA":"DAY "+two(g.day()+1);
    const Text chapter=ending?g.lastPlace():intro?"05:12     /     TIDEWAY GYM":upper(g.contract().chapter);
    stamp(*this,94,40,16,red,-.36f);
    float labelWidth=type(day,130,30,20,F::Condensed,chalk,2.2f);
    rect(150+labelWidth,31,2,18,ash.fade(.71f));
    type(chapter,174+labelWidth,33,15,F::Condensed,ash,2.06f);
    const int count=(intro||ending)?3:2;
    const float spacing=69.f,start=1840.f-count*spacing;
    for(int i=0;i<count;++i){
        slant(start+i*spacing,38,60,5,3,chalk.fade(.23f));
        float span=i<g.story?1:i>g.story?0:clamp(g.age/g.shotDuration());
        if(span>0)slant(start+i*spacing,38,60*span,5,3,red);
    }
    // Balance two subtitle lines by measuring the actual glyph runs.
    const float font=cap(g,22.5f);
    Text line=g.subtitle(),first=line,second;
    if(measure(line,F::Body,font)>1376.f){
        float best=100000.f;
        for(std::size_t i=1;i+2<line.size();++i)if(line[i]==' '){
            auto a=line.substr(0,i),b=line.substr(i+1);
            float leftWidth=measure(a,F::Body,font),rightWidth=measure(b,F::Body,font);
            float rag=std::abs(leftWidth-rightWidth)+4*std::max(0.f,std::max(leftWidth,rightWidth)-1421);
            if(a.back()=='.'||a.back()=='?'||a.back()==',')rag-=217.f;
            if(rag<best){first=a;second=b;best=rag;}
        }
    }
    float base=(second.empty()?881.f:838.f)+7.f*(1-in);
    if(lock)rect(177,base-57,1566,second.empty()?109:157,black);
    Text who=speakerId<0?"DAIGO MORI":upper(athletes[speakerId].name);
    type(who,960,base-43,cap(g,17),F::Condensed,red,2.8f,.5f);
    auto subtitleLine=[&](const Text& text,float y){
        type(text,962,y+2,font,F::Body,black,.18f,.5f,1480);
        type(text,960,y,font,F::Body,chalk,.18f,.5f,1480);
    };
    subtitleLine(first,base);if(!second.empty())subtitleLine(second,base+font*1.69f);
    control(*this,key(PauseGame),"Pause",86,1000,chalk,18,248);
    control(*this,key(LightHit),g.holdDialogue?"Resume auto":"Hold line",352,1000,ash,18,279);
    control(*this,key(Accept),"Next",1384,1000,chalk,19,206);
    control(*this,key(ReturnTo),"Skip scene",1613,1000,chalk,19,238);
    g.hotspots.push_back({{75,980,252,77},10});
    g.hotspots.push_back({{345,980,301,77},11});
    g.hotspots.push_back({{1371,980,227,77},12});
    g.hotspots.push_back({{1597,980,274,77},13});
    if(g.age<.29f)veil(*this,.6f*(1-smooth(g.age/.29f)));
}
} // namespace siraj
