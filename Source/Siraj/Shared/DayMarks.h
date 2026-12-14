#pragma once
#include "Lettering.h"
#include "Design.h"
namespace siraj::printshop {
// Five signs from the training board. Coordinates use a 64-unit lino block.
inline void activity(Press& p,int kind,float x,float y,float k,Ink ink,Ink cut){
    auto v=[&](float a,float b){return Point2{x+k*a,y+k*b};};
    auto bar=[&](float a,float b,float c,float d,float t,Ink color){
        p.line(x+k*a,y+k*b,x+k*c,y+k*d,k*t,color);
    };
    auto wedge=[&](float a,float b,float c,float d,float e,float f,Ink color){
        p.poly(v(a,b),v(c,d),v(e,f),color,color,color);
    };
    auto disk=[&](float a,float b,float r,Ink color){
        for(int i=0;i<18;++i){
            float lo=tau*i/18,hi=tau*(i+1)/18;
            p.poly(v(a,b),v(a+r*std::cos(lo),b+r*std::sin(lo)),
                v(a+r*std::cos(hi),b+r*std::sin(hi)),color,color,color);
        }
    };
    if(kind==0||kind==2){
        // Instructor and pupil use different guards, one extended and one tucked in.
        disk(33,11,7,ink);wedge(34,9,43,13,37,18,ink);
        bar(29,14,24,22,7,ink);bar(19,25,30,24,15,ink);
        wedge(12,26,35,25,17,51,ink);wedge(34,24,27,51,16,51,ink);
        bar(17,44,10,61,11,ink);bar(21,46,31,60,10,ink);
        bar(11,39,26,43,1.6f,cut);bar(14,35,23,27,1.5f,cut);
        if(kind==0){
            bar(30,24,43,29,7,ink);bar(42,30,54,19,6,ink);
            disk(55,18,5.2f,ink);bar(25,23,40,35,11,cut);
            bar(24,23,41,37,7.5f,ink);bar(40,36,45,21,6,ink);
            disk(45,21,5,ink);bar(43,27,48,29,1.5f,cut);
        }else{
            bar(28,22,46,35,7.4f,ink);bar(46,36,49,14,6,ink);
            disk(49,12,5.5f,ink);bar(19,23,36,31,12,cut);
            bar(35,33,39,16,11,cut);bar(21,23,37,32,8,ink);
            bar(36,33,39,16,7,ink);disk(39,15,5.5f,ink);
            bar(34,21,42,23,1.8f,cut);
        }
    }else if(kind==1){
        disk(45,8,6.5f,ink);bar(37,15,45,9,5,ink);
        bar(37,16,23,34,12,ink);bar(36,16,22,17,5,ink);bar(22,15,14,26,5,ink);
        bar(34,19,45,28,10,cut);bar(35,20,46,28,6,ink);bar(44,29,56,19,5,ink);disk(56,19,3.3f,ink);
        bar(24,32,42,37,8,ink);bar(41,34,32,52,6.7f,ink);bar(30,51,42,53,4.5f,ink);
        bar(23,35,17,47,8.5f,ink);bar(19,45,4,55,6,ink);bar(3,52,2,60,5,ink);
        bar(10,60,44,58,1.6f,ink);bar(18,63,38,62,1,ink);bar(42,57,57,54,1.6f,ink);
    }else if(kind==3){
        bar(9,9,51,54,8,ink);bar(3,16,18,3,6,ink);bar(49,47,55,54,8,ink);
        bar(8,54,49,11,15,cut);bar(9,54,49,11,8,ink);
        disk(11,52,8,ink);disk(11,52,3.3f,cut);disk(48,13,10,ink);
        bar(47,14,56,3,9,cut);bar(18,46,39,24,1.7f,cut);
    }else{
        bar(32,3,17,29,2.4f,ink);bar(32,3,47,24,2.4f,ink);bar(32,3,36,24,2,ink);
        disk(32,4,3.5f,ink);
        for(int i=0;i<2;++i){
            float s=i?1.f:-1.f,m=i?44:19,b=i?4:11;
            bar(m-2*s,15+b,m+2*s,31+b,14,ink);
            bar(m-2*s-8,18+b+s*2,m-2*s+7,18+b-s*2,1.6f,cut);
            disk(m+3*s,38+b,12,ink);disk(m-7*s,34+b,5,ink);
            bar(m-10,27+b+s*2,m+10,27+b-s*2,1.7f,cut);
            bar(m-7*s,35+b,m-3*s,30+b,1.5f,cut);
            bar(m-5*s,43+b,m+8*s,40+b,1.4f,cut);
        }
    }
}
inline void ledger(Press& p,const Game& g,const std::string& title,const std::string& detail){
    using namespace design;
    const Ink orange{0xff4f16};
    float l=leftEdge(p),t=topEdge(p);
    float alpha=g.prefs.contrast?1.f:.83f;
    p.shade(l,t,p.ww,275-t,black.fade(alpha),black.fade(0),true);
    p.slant(l-124,35,735-l,167,66,black.fade(g.prefs.contrast?.96f:.62f));
    p.shade(597,35,93,167,black.fade(.32f),black.fade(0));
    stamp(p,102,95,44,orange,-.365f);
    slashes(p,169,48,24,orange);
    headline(p,"DAY "+two(g.day()+1)+" / 06",225,48,26,orange,174,0,.24f,1.03f,.009f);
    p.shade(396,60,201,1.45f,chalk.fade(.77f),chalk.fade(0));
    auto h=cap(g,53);
    headline(p,title,159,106-h*.5f,h,chalk,468,0,.225f,1.07f);
    p.slant(157,142,233,7,4,orange);p.shade(390,142,203,7,orange,orange.fade(0));
    headline(p,detail,157,163,cap(g,16),chalk,435,0,.085f,1.1f,.22f);
    bool paid=g.career.paid();Ink primary=paid?ice:orange;
    float progress=clamp(g.career.cash/float(rent));
    p.slant(1330,51,681-l,97,42,black.fade(g.prefs.contrast?1:.71f));
    slashes(p,1362,71,25,primary);
    headline(p,paid?"RENT PAID":"RENT DUE",1418,69,27,primary,147);
    headline(p,cash(g.career.cash)+" / "+cash(rent),1861,67,28,chalk,272,1,.15f,1.03f,.005f);
    outline(p,1363,112,446,14,6,1.6f,chalk.fade(.92f));
    if(progress>0)p.slant(1363,112,446*progress,14,6,primary);
    headline(p,number(int(progress*100))+"%",1861,109,18,chalk,40,1);
}
}
