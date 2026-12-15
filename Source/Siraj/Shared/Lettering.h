#pragma once
#include "Press.h"
namespace siraj::printshop {
// Transform the actual ink quads so headings retain their weight at different widths.
inline float headline(Press& p,std::string_view text,float x,float y,float h,Ink color,
                float maxWidth=0,float anchor=0,float shear=.185f,float squeeze=1.f,float track=-.012f){
    auto first=p.points.size();
    float n=p.type(text,0,y,h,Face::Display,color,track*h);
    if(n<1)return 0;
    float sx=maxWidth>0?std::min(squeeze,maxWidth/n):squeeze;
    float start=x-sx*n*anchor;
    for(auto i=first;i<p.points.size();i++){
        auto& pt=p.points[i].pos;
        pt.x=start+pt.x*sx+(y+.5f*h-pt.y)*shear;
    }
    return sx*n;
}
inline void slashes(Press& p,float x,float y,float h,Ink ink,int n=3){
    for(int j=0;j<n;j++)p.slant(x+j*h*.55f,y,h*.31f,h,h*.55f,ink);
}
inline void stamp(Press& p,float x,float y,float r,Ink ink,float angle=0){
    float cs=std::cos(angle),sn=std::sin(angle);
    // Intersect separately inked bands with the perimeter. The gaps show the world.
    auto edge=[&](float z,float side){
        float dx=std::sqrt(std::max(0.f,1-z*z))*side;
        return Point2{x+r*(cs*dx-sn*z),y+r*(sn*dx+cs*z)};
    };
    float lo[] = {-1,-.47f,-.21f,.065f,.35f,.62f,.865f};
    float hi[] = {-.54f,-.305f,-.04f,.24f,.51f,.75f,1.f};
    for(int i=0;i<7;++i){
        float a=std::asin(lo[i]),b=std::asin(hi[i]);
        for(int j=0;j<10;++j){
            float u=std::sin(mix(a,b,j*.1f)),v=std::sin(mix(a,b,(j+1)*.1f));
            auto A=edge(u,-1),B=edge(u,1),C=edge(v,1),D=edge(v,-1);
            p.poly(A,B,C,ink,ink,ink);p.poly(A,C,D,ink,ink,ink);
        }
    }
}
inline void streak(Press& p,float x,float y,float w,float lift,float weight,Ink color,uint32_t seed=41){
    Rand rng{seed};
    for(int band=0;band<17;++band){
        float a=rng.real(.006f,.16f),b=rng.real(.68f,1.f);
        float tilt=rng.real(-.5f,.5f),bias=rng.real(-.52f,.52f);
        float thick=rng.real(.02f,.17f);
        Ink ink=color.fade(rng.real(.47f,1.f));
        auto point=[&](float q,float edge){
            float s=mix(a,b,q);
            return Point2{x+w*s,y-lift*s*(2.f-s)+weight*(bias+tilt*q+edge*std::sin(q*pi)*thick)};
        };
        for(int j=0;j<15;j++){
            float q=j/15.f,r=(j+1)/15.f;
            auto A=point(q,-1),B=point(r,-1),C=point(r,1),D=point(q,1);
            p.poly(A,B,C,ink,ink,ink);p.poly(A,C,D,ink,ink,ink);
        }
    }
}
inline void outline(Press& p,float x,float y,float w,float h,float skew,float t,Ink ink){
    p.slant(x,y,t,h,skew,ink);p.slant(x+w-t,y,t,h,skew,ink);
    p.rect(x+skew,y,w,t,ink);p.rect(x,y+h-t,w,t,ink);
}
inline float control(Press& p,std::string_view key,std::string_view label,float x,float y,Ink color,
                     float size=21,float total=205,float labelSize=16.5f){
    float w=p.isSymbol(key)?47.f:std::max(44.f,p.measure(key,Face::Condensed,size,.6f)+29);
    outline(p,x,y,w,37,11,2,color);
    if(!p.symbol(key,x+w*.5f+5,y+18.5f,20,color)){
        headline(p,key,x+w*.5f+4,y+8,size,color,w-12,.5f,.13f);
    }
    p.type(label,x+w+25,y+18.5f-labelSize*.5f,labelSize,Face::Body,color,.5f,0,total-w-24);
    return w+25+p.measure(label,Face::Body,labelSize,.5f);
}
} // namespace siraj::printshop
