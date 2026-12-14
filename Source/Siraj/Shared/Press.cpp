#include "Press.h"
#include "RoundGame.h"
#include <cctype>
namespace siraj {
static int nextLetter(std::string_view s,size_t& i){
    unsigned c=uint8_t(s[i++]);
    int extra=c<128?0:(c<224?1:c<240?2:3);
    if(extra>0){
        c&=(1u<<(6-extra))-1u;
        for(int t=0;t<extra;++t){
            if(i==s.size()||(s[i]&192)!=128)return Fonts::glyph('?');
            c=(c<<6)|(uint8_t(s[i++])&63);
        }
    }
    return Fonts::glyph(c);
}
void Press::viewport(int width,int height){
    scale=std::min(float(height)/1080,float(width)/1920);
    if(scale<=0)scale=1;
    ww=width/scale;hh=height/scale;
    left=.5f*(width-1920*scale);top=.5f*(height-1080*scale);
}
void Press::begin(){
    groups.clear();points.clear();
    points.reserve(12500);groups.reserve(24);
}
void Press::batch(Sheet kind){
    if(groups.empty() || groups.back().sheet!=kind)groups.push_back({kind,unsigned(points.size()),0});
}
void Press::poly(Point2 a,Point2 b,Point2 c,Ink ca,Ink cb,Ink cc){
    constexpr Point2 center{4.f/Fonts::side,4.f/Fonts::side};
    batch(Sheet::Ink);
    points.insert(points.end(),{{a,center,ca},{b,center,cb},{c,center,cc}});
    groups.back().count+=3;
}
void Press::pic(Sheet sheet,float x,float y,float w,float h,Ink ink,float u,float v,float du,float dv){
    batch(sheet);
    const UIPlane a{{x,y},{u,v},ink},b{{x+w,y},{u+du,v},ink},c{{x+w,y+h},{u+du,v+dv},ink},d{{x,y+h},{u,v+dv},ink};
    points.insert(points.end(),{a,b,c,a,c,d});
    groups.back().count+=6;
}
void Press::rect(float x,float y,float w,float h,Ink color){
    if(w!=0 && h!=0 && color.alpha>0)slant(x,y,w,h,0,color);
}
void Press::slant(float x,float y,float w,float h,float skew,Ink color){
    Point2 a{x+skew,y},b{x+w+skew,y},c{x+w,y+h},d{x,y+h};
    poly(a,b,c,color,color,color);poly(a,c,d,color,color,color);
}
void Press::shade(float x,float y,float w,float h,Ink a,Ink b,bool vertical){
    Point2 p{x,y},q{x+w,y},r{x+w,y+h},s{x,y+h};
    poly(p,q,r,a,vertical?a:b,b);poly(p,r,s,a,b,vertical?b:a);
}
void Press::line(float x,float y,float x1,float y1,float size,Ink color){
    float dx=x1-x,dy=y1-y;
    float sc=size*.5f/std::max(.0001f,std::sqrt(dx*dx+dy*dy));
    float ox=dy*sc,oy=-dx*sc;
    Point2 a{x+ox,y+oy},b{x1+ox,y1+oy},c{x1-ox,y1-oy},d{x-ox,y-oy};
    poly(a,b,c,color,color,color);poly(a,c,d,color,color,color);
}
float Press::measure(std::string_view s,Face face,float size,float tracking) const{
    int f=int(face),prev=-1;
    const float k=size/std::max(1.f,fonts.cap[f]);
    float length=0;
    for(size_t i=0;i<s.size();){
        int ch=nextLetter(s,i);
        if(prev>=0)length+=tracking+.25f*fonts.kern[f][prev][ch]*k;
        length+=fonts.glyphs[f][ch].advance*k;prev=ch;
    }
    return length;
}
float Press::type(std::string_view s,float x,float y,float size,Face face,Ink ink,float tracking,float align,float maxWidth){
    const int f=int(face);
    float width=measure(s,face,size,tracking);
    const float shrink=maxWidth>0&&width>maxWidth?maxWidth/width:1;
    width*=shrink;
    const float h=size*shrink,k=h/std::max(1.f,fonts.cap[f]);
    x-=align*width;
    y+=.5f*(size-h);
    const float base=y+h;
    constexpr float scaleUV=1.f/Fonts::side;
    int prev=-1;
    for(size_t i=0;i<s.size();){
        int ch=nextLetter(s,i);
        auto& g=fonts.glyphs[f][ch];
        if(prev>=0)x+=tracking*shrink+.25f*k*fonts.kern[f][prev][ch];
        if(g.w>0&&g.h>0)pic(Sheet::Ink,x+(g.left-1)*k,base-(g.top+1)*k,(g.w+2)*k,(g.h+2)*k,ink,
            (g.x-1)*scaleUV,(g.y-1)*scaleUV,(g.w+2)*scaleUV,(g.h+2)*scaleUV);
        x+=g.advance*k;
        prev=ch;
    }
    return width;
}
float Press::paragraph(std::string_view s,float x,float y,float w,float size,Face face,Ink ink,float leading){
    size_t start=0;
    while(start<s.size()){
        size_t end=start;
        while(end<s.size()){
            size_t next=s.find_first_of(" \n",end+1);
            if(next==std::string_view::npos)next=s.size();
            if(end>start&&measure(s.substr(start,next-start),face,size)>w)break;
            end=next;
            if(end==s.size()||s[end]=='\n')break;
        }
        type(s.substr(start,end-start),x,y,size,face,ink,0,0,w);
        start=end+1;y+=size*leading;
    }
    return y;
}
void Press::badge(float x,float y,float r,Ink ink,bool solid){
    // Three ring ropes run through the morning sun on the gym's old hand stamp.
    auto edge=[&](float a){return Point2{x+r*std::cos(a),y+r*std::sin(a)};};
    for(int j=0;j<48;++j){
        auto a=edge(tau*j/48.f),b=edge(tau*(j+1)/48.f);
        if(solid)poly({x,y},a,b,ink,ink,ink);else line(a.x,a.y,b.x,b.y,.11f*r,ink);
    }
    for(int j=-1;j<=1;++j){
        float oy=j*.28f*r;
        line(x-r*1.06f,y+oy+.27f*r,x+r*1.06f,y+oy-.27f*r,r*.13f,solid?Ink{0x101615,ink.alpha}:ink);
    }
}
bool Press::isSymbol(std::string_view k){
    return k=="CROSS"||k=="SQUARE"||k=="TRIANGLE"||k=="CIRCLE";
}
bool Press::symbol(std::string_view k,float x,float y,float size,Ink ink){
    if(!isSymbol(k))return false;
    const float r=size*.5f;
    const auto stroke=[&](float a,float b,float c,float d){
        line(x+a*r,y+b*r,x+c*r,y+d*r,size*.129f,ink);
    };
    if(k=="CROSS"){
        stroke(-.79f,-.79f,.79f,.79f);stroke(-.79f,.79f,.79f,-.79f);
    }else if(k=="CIRCLE"){
        for(int i=0;i<32;++i){
            float a=tau*i/32,b=tau*(i+1)/32;
            stroke(std::cos(a),std::sin(a),std::cos(b),std::sin(b));
        }
    }else if(k=="TRIANGLE"){
        stroke(.055f,-1.10f,-1.06f,.86f);stroke(-.055f,-1.10f,1.06f,.86f);
        stroke(-1.13f,.78f,1.13f,.78f);
    }else{
        for(int j:{-1,1}){stroke(-.98f,.86f*j,.98f,.86f*j);stroke(.86f*j,-.86f,.86f*j,.86f);}
    }
    return true;
}
void Press::cue(std::string_view key,std::string_view meaning,float x,float y,bool active){
    Ink ink=active?Ink{0xff6322}:Ink{0xf8f3e8};
    float w=isSymbol(key)?38.f:std::max(35.f,measure(key,Face::Condensed,17,1)+22);
    slant(x,y,w,34,3,ink);
    if(!symbol(key,x+w*.5f+1,y+17,18,{0x0a1012}))type(key,x+w*.5f+1,y+8,17,Face::Condensed,{0x0a1012},1,.5f);
    type(meaning,x+w+15,y+9,15,Face::Body,ink,.5f);
}
} // namespace siraj
