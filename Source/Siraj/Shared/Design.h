#pragma once
#include "Press.h"
#include "RoundGame.h"
#include <string>
namespace siraj::design {
using F=Face;
using Text=std::string;
constexpr Ink chalk{0xfff8e9},ash{0xbecbc9},red{0xff6326},ice{0x75e4d3},black{0x080e0e},deep{0x111916},brass{0xecbd76};
inline float cap(const Game& g,float size){return size*(g.prefs.hud?1.19f:1.f);}
inline float leftEdge(const Press& p){return 960.f-.5f*p.ww;}
inline float topEdge(const Press& p){return 540.f-.5f*p.hh;}
inline void veil(Press& p,float strength){
    p.rect(leftEdge(p),topEdge(p),p.ww,p.hh,black.fade(strength));
}
inline Text number(int n){return std::to_string(n);}
inline Text upper(std::string v){
    for(char& c:v)if(c>='a'&&c<='z')c=char(c-32);
    return v;
}
inline float desc(Press& p,const Game& g,const Text& v,float x,float y,float width,float sz=20,Ink ink=chalk){
    return p.paragraph(v,x,y,width,cap(g,sz),F::Body,ink,1.64f);
}
inline void rule(Press& p,float x,float y,float width,Ink ink=chalk.fade(.28f)){
    p.rect(x,y,width,1.5f,ink);
}
inline void corner(Press& p,std::string_view a,std::string_view b,float x=110,float y=91){
    p.badge(x+17,y+11,17,red);
    float w=p.type(a,x+47,y,21,F::Condensed,chalk,2.1f);
    p.rect(x+68+w,y+1,1.5f,21,chalk.fade(.42f));
    p.type(b,x+90+w,y+4,14,F::Body,ash,2.4f);
}
inline void back(Press& p,const Game& g,float x,float y){
    p.cue(keyFor(Accept,g.padMode,g.psIcons()),"Select",x,y);
    p.cue(keyFor(ReturnTo,g.padMode,g.psIcons()),"Back",x+(g.padMode?153:191),y);
}
inline void side(Press& p,bool solid=false,float size=780){
    const float l=leftEdge(p),t=topEdge(p);
    Ink left=black.fade(solid?.995f:.938f);
    p.shade(l,t,size-l,p.hh,black,left);
    p.shade(size,t,480,p.hh,left,black.fade(0));
}
inline void portrait(Press& p,int id,float x,float y,float size){
    int i=std::clamp(id-1,0,7);
    p.pic(Sheet::Cast,x,y,size,size,chalk,.25f*(i%4)+.003f,.50f*(i/4)+.006f,.244f,.488f);
}
inline void meter(Press& p,float x,float y,float width,float height,float f,Ink color,bool reverse=false){
    p.slant(x,y,width,height,3,chalk.fade(.17f));
    float fill=clamp(f)*width;
    if(fill>.2f)p.slant(reverse?x+width-fill:x,y,fill,height,3,color);
}
inline void envelope(Press& p,const Game& g,float x,float y,float width){
    int n=g.career.cash;
    Ink accent=n>=rent?ice:red;
    p.type(n>=rent?"RENT COVERED":"RENT DUE",x,y,17,F::Condensed,accent,1.7f);
    Text value=cash(n)+" / "+cash(rent);
    p.type(value,x+width,y-4,21,F::Condensed,chalk,.8f,1,width*.65f);
    meter(p,x,y+34,width,7,n/float(rent),accent);
    for(int i=1;i<=5;++i)p.rect(x+width*i/6.f,y+33,2,9,black.fade(.6f));
}
}
