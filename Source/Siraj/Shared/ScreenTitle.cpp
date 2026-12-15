#include "Lettering.h"
#include "RoundGame.h"
namespace siraj {
using namespace printshop;
namespace titleart {
constexpr Ink red{0xff4a10},paper{0xffefd8},night{0x07100f},fog{0xc6cec9};
}
void Press::title(Game& game){
    using namespace titleart;
    const float l=960-.5f*ww,t=540-.5f*hh;
    // Match the photograph's right side to the right third of the safe area.
    const float artH=std::max(1080.f,hh);
    const float artW=artH*1672.f/941.f;
    rect(l,t,ww,hh,night);
    const float ax=1385-artW*.721f,ay=350-artH*.324f;
    pic(Sheet::Photo,ax,ay,artW,artH);
    if(ax>l+.1f)shade(ax,t,240,hh,night,night.fade(0));
    if(ax+artW<l+ww-.1f)shade(ax+artW-235,t,235,hh,night.fade(0),night);
    shade(l,t,ww*.5f,hh,{0x080e0e,.62f},{0x080e0e,0});
    shade(l,820,ww,260-t,{0x050909,0},{0x050909,.87f},true);
    Rand seeds{51927};
    for(int i=0;i<56;++i){
        float x=seeds.real(680,1090);
        float y=std::fmod(seeds.real(0,820)+game.global*seeds.real(1,8),820.f)+75;
        x+=9*std::cos(.2f*game.global+i);
        float size=seeds.real(.65f,2.4f),a=seeds.real(.03f,.24f)*sq(std::sin(game.global*.6f+i));
        rect(x,y,size,size,{0xffebbf,a});
    }
    // Slashes on the old fight posters line up with the angle of the nameplate.
    shade(l,t,670-l,hh,night.fade(.92f),night.fade(.67f));
    shade(670,t,300,hh,night.fade(.67f),night.fade(0));
    const Ink soot{0x090d0d};
    slant(-720,-260,1055,1570,837,soot.fade(.42f));
    auto ribbon=[&](float x,float y,float w,float h,float power,bool upside){
        float dx=h*.53f;
        auto color=[&](float alpha){return red.fade(power*alpha);};
        auto A=Point2{x+dx,y},B=Point2{x+dx+w,y},C=Point2{x+w,y+h},D=Point2{x,y+h};
        auto topColor=color(upside?1:0),lowColor=color(upside?0:1);
        poly(A,B,C,topColor,topColor,lowColor);poly(A,C,D,topColor,lowColor,lowColor);
        for(int j=0;j<390;j++){
            float q=seeds.real(0,1),s=seeds.real(0,w);
            float f=power*(upside?1-q:q);
            slant(x+s+dx*(1-q),y+h*q,seeds.real(.6f,3.7f),seeds.real(1,7),1.7f,soot.fade(f*seeds.real(.25f,.9f)));
        }
    };
    ribbon(-76,-65,137,356,.45f,true);
    ribbon(500,-23,103,441,.48f,true);
    ribbon(637,-23,106,441,.72f,true);
    ribbon(-91,210,83,306,.92f,false);
    ribbon(-76,561,72,384,.85f,false);
    ribbon(-67,765,62,330,.72f,false);
    stamp(*this,143,82,39,red);
    headline(*this,"TIDEWAY GYM",203,66,30,paper,203,0,.2f);
    rect(423,65,2,34,paper);
    headline(*this,"YOKOHAMA",444,69,26,paper,160,0,.15f,1.f,.032f);
    shade(618,81,321,1.6f,paper,paper.fade(.42f));
    slashes(*this,950,68,25,red);
    auto logo=[&](const char* text,float x,float y,float h,float w,Ink ink){
        const float spacing=-.031f;
        float sx=w/measure(text,Face::Display,h,h*spacing);
        headline(*this,text,x+3,y+7,h,soot.fade(.83f),w,0,.26f,sx,spacing);
        headline(*this,text,x,y,h,ink,w,0,.26f,sx,spacing);
        for(int j=0;j<815;j++){
            float px=seeds.real(x,x+w),py=seeds.real(y,y+h);
            float k=seeds.real(0,1);
            slant(px,py,.55f+2.3f*k,seeds.real(.45f,2.9f),.8f,night.fade(seeds.real(.07f,.39f)));
        }
    };
    logo("ONE MORE",123,146,115,731,paper);
    logo("ROUND",91,275,162,740,red);
    streak(*this,41,510,726,52,18,red);
    choices(game,99,game.career.has?512.f:523.f,569,game.career.has?60.f:66.f,1);
    control(*this,keyFor(Accept,game.padMode,game.psIcons()),"Select",81,990,paper);
    if(game.padMode)control(*this,keyFor(ReturnTo,true,game.psIcons()),"Back",263,990,paper);
    else control(*this,"W / S","Navigate",315,990,paper,20,240);
    shade(546,1009,542,1.4f,paper,paper.fade(.19f));
    slant(1462,945,304,58,29,paper);
    headline(*this,"DAIGO MORI",1627,954,40,night,249,.5f,.205f);
    slashes(*this,1778,945,58,red);
    type("FORMER PORT CHAMPION",1852,1016,16,Face::Condensed,paper,5.1f,1,372);
    shade(1470,1041,385,1.65f,paper.fade(.34f),paper);
    const float right=1793;
    if(game.restored||game.saveFailed){
        type(game.saveFailed?"Save unavailable. Progress is only in memory.":"Recovered your last intact save.",right,80,19,Face::Body,red,0,1);
    }
}
void Press::choices(Game& game,float x,float y,float w,float h,int style){
    using namespace titleart;
    const Menu entries=game.menu();
    for(int i=0;i<int(entries.size());++i){
        const auto& item=entries[i];float py=y+i*h;
        const bool active=game.selection==i&&item.enabled;
        const float pulse=.5f+.5f*std::sin(game.global*2.9f);
        const float indent=active?10.f-5.f*clamp(game.menuTween/.15f):0;
        const bool adjust=!item.detail.empty()&&(game.page==Page::Options||
            (game.page==Page::Exhibition&&i<3)||(game.practicePause()&&i==4));
        const float center=x+w*.80f;
        if(item.enabled)game.hotspots.push_back({{x-10,py,w+20,h},i,adjust?center:0.f});
        Ink label=item.enabled?(active?night:paper.fade(.88f)):fog.fade(.34f);
        if(style==1){
            const float cy=py+h*.5f;
            if(active){
                slant(x-22,py+1,w,h-2,h*.52f,red);
                Rand grain{7134};
                for(int j=0;j<323;j++){
                    float dy=grain.real(2,h-4);
                    float dx=grain.real(0,w-3);
                    float k=x-22+dx+(h-dy)*.52f;
                    line(k,py+dy,k+grain.real(1,6),py+dy-.4f,grain.real(.55f,1.4f),night.fade(grain.real(.03f,.22f)));
                }
                for(int j=0;j<12;++j){
                    float o=grain.real(-7,11);
                    slant(x-29+o,py+1,grain.real(1,3),h-2,h*.51f,red.fade(grain.real(.18f,.77f)));
                }
                const float arrow=x+w-72+4*pulse;
                slant(arrow-30,cy-4,45,8,4,night);
                line(arrow+1,cy-18,arrow+20,cy+1,9,night);
                line(arrow+1,cy+18,arrow+20,cy-1,9,night);
            }else{
                shade(x+45,py+h-.7f,444-i*20,1.4f,paper.fade(.63f),paper.fade(.12f));
            }
            float cap=active?h*.615f:h*.465f;
            headline(*this,item.name,x+46+indent,cy-.5f*cap,cap,active?night:paper,item.detail.empty()?w-148:w-251,0,.185f,1.f,.004f);
            if(!item.detail.empty())headline(*this,item.detail,x+w-117,cy-10,20,label,.28f*w,1);
        }else{
            if(active){
                slant(x-3,py+2,w-3,h-4,5,red);
                slant(x-14,py+2,5,h-4,5,red);
            }else{
                rect(x,py+h-1,w,1,paper.fade(.14f));
            }
            float cap=(style==2?20.f:26.f)*(game.prefs.hud?1.15f:1.f);
            float col=item.detail.empty()?w-50:w*.61f;
            type(item.name,x+17+indent,py+(h-cap)*.5f,cap,Face::Condensed,label,.65f,0,col);
            if(!item.detail.empty()){
                if(adjust){
                    // The arrows and the mouse hit areas share the same midpoint,
                    // even when the setting changes from On to a long label.
                    float line=py+(h-cap*.8f)*.5f;
                    type(item.detail,center,line,cap*.8f,Face::Condensed,label,.3f,.5f,w*.26f);
                    if(active)for(float side:{-1.f,1.f}){
                        type(side<0?"<":">",center+side*w*.16f,line,cap*.8f,Face::Condensed,label,.3f,.5f,w*.04f);
                    }
                }else type(item.detail,x+w-20,py+(h-cap*.8f)*.5f,cap*.8f,Face::Condensed,label,.3f,1,w*.35f);
            }
        }
    }
}
} // namespace siraj
