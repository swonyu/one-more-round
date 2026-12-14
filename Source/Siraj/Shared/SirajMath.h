#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <array>
#include <vector>
#include <utility>
namespace siraj {
constexpr float pi=3.14159265359f, tau=2*pi;
inline float clamp(float v,float lo=0,float hi=1){return std::min(hi,std::max(lo,v));}
inline float sq(float x){return x*x;}
inline float mix(float a,float b,float t){return a+(b-a)*t;}
inline float smooth(float t){t=clamp(t);return t*t*(3-2*t);}
inline float approach(float v,float goal,float maxStep){return v+clamp(goal-v,-maxStep,maxStep);}
inline float wrap(float a){return std::remainder(a,tau);}
inline float turn(float a,float b,float t){return wrap(a+wrap(b-a)*t);}
struct V {
    float x=0,y=0,z=0;
    constexpr V()=default;
    constexpr V(float a,float b,float c=0):x(a),y(b),z(c){}
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator-()const{return {-x,-y,-z};}
    V operator*(float s)const{return {x*s,y*s,z*s};}
    V operator/(float s)const{return {x/s,y/s,z/s};}
    V& operator+=(V b){return *this=*this+b;}
    V& operator-=(V b){return *this=*this-b;}
    V& operator*=(float s){return *this=*this*s;}
    V xy()const{return {x,y,0};}
};
inline V operator*(float t,V a){return a*t;}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float len2(V a){return dot(a,a);}
inline float len(V a){return std::sqrt(len2(a));}
inline V unit(V a,V fallback={0,1,0}){float l=len(a);return l>0.00001f?a/l:fallback;}
inline V mix(V a,V b,float t){return a+(b-a)*t;}
constexpr V up{0,0,1};
inline V fwd(float a){return {std::sin(a),std::cos(a),0};}
inline V right(float a){return {std::cos(a),-std::sin(a),0};}
inline float yaw(V a){return std::atan2(a.x,a.y);}
inline V local(V p,float a){return right(a)*p.x+fwd(a)*p.y+up*p.z;}
struct Color {
    float r=1,g=1,b=1;
    constexpr Color()=default;
    constexpr Color(float R,float G,float B):r(R),g(G),b(B){}
    Color operator*(float s)const{return {r*s,g*s,b*s};}
    Color operator+(Color c)const{return {r+c.r,g+c.g,b+c.b};}
    Color operator*(Color c)const{return {r*c.r,g*c.g,b*c.b};}
};
// Display RGB (0..1). Linearization and tone mapping are handled by the renderer.
constexpr Color rgb(uint32_t h){return {float((h>>16)&255u)/255.f,float((h>>8)&255u)/255.f,float(h&255u)/255.f};}
inline Color mix(Color a,Color b,float t){return a*(1-t)+b*t;}
struct Rand {
    uint32_t s=17;
    uint32_t next(){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
    float real(float a=0,float b=1){return mix(a,b,(next()&0xffffffu)/16777216.f);}
    int integer(int n){return int(next()%uint32_t(n));}
};
}
