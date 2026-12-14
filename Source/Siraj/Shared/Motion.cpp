#include "Motion.h"
#include <cstring>
#include <type_traits>
namespace siraj {
namespace {
struct ReadClip {
    const unsigned char* raw;
    size_t left;
    bool valid=true;
    template<class T> T take(){
        T n{};
        if(sizeof(T)>left){valid=false;return n;}
        std::memcpy(&n,raw,sizeof(T));left-=sizeof(T);raw+=sizeof(T);return n;
    }
};
uint32_t motionCRC(const unsigned char* p,std::size_t n){
    uint32_t c=~0u;
    for(std::size_t i=0;i<n;++i){
        c^=p[i];
        for(int b=0;b<8;++b)c=(c>>1)^((0u-(c&1u))&0xedb88320u);
    }
    return ~c;
}
using Points=std::array<V,22>;
inline Points flatten(const Skeleton& s){
    return {{s.pelvis,s.chest,s.neck,s.eyes,s.gaze,s.crown,s.hips[0],s.hips[1],s.knees[0],s.knees[1],
        s.ankles[0],s.ankles[1],s.toes[0],s.toes[1],s.shoulders[0],s.shoulders[1],s.elbows[0],s.elbows[1],
        s.wrists[0],s.wrists[1],s.knuckles[0],s.knuckles[1]}};
}
inline Skeleton expandPose(const Points& p){
    return {p[0],p[1],p[2],p[3],p[4],p[5],{p[6],p[7]},{p[8],p[9]},{p[10],p[11]},{p[12],p[13]},
            {p[14],p[15]},{p[16],p[17]},{p[18],p[19]},{p[20],p[21]}};
}
constexpr float heights[]={1,1.021f,.926f,.98f,.976f,1.047f,1.061f,1.009f,1.084f};
}
bool MotionLibrary::load(const unsigned char* bytes,std::size_t size){
    if(!bytes||size<16||std::memcmp(bytes,"OMC1",4)!=0)return false;
    ReadClip in{bytes+4,size-4};
    uint32_t count=in.take<uint32_t>(),length=in.take<uint32_t>(),digest=in.take<uint32_t>();
    if(count!=8||length!=in.left||motionCRC(in.raw,in.left)!=digest)return false;
    MotionLibrary replacement;
    for(uint32_t i=0;i<count;++i){
        int id=in.take<uint16_t>(),n=in.take<uint16_t>();
        if(!in.valid||id<1||id>8||n<3||n>1200||replacement.clips[id].samples!=0)return false;
        Clip& q=replacement.clips[id];q.samples=n;
        q.impact=in.take<float>();const float expected=in.take<float>();q.blend=in.take<float>();
        if(!in.valid||!(q.impact>=0&&q.impact<1&&q.blend>0&&q.blend<=1&&expected>=0&&expected<=1))return false;
        if(id>=4&&(std::abs(expected-contactPhases[id-4])>.0001f||q.impact<=0))return false;
        if(in.left<std::size_t(n)*22*6)return false;
        q.poses.resize(n);
        for(auto& s:q.poses){
            Points pts;
            for(V& v:pts){
                v.x=in.take<int16_t>()*.001f;
                v.y=in.take<int16_t>()*.001f;
                v.z=in.take<int16_t>()*.001f;
                if(len2(v)>6.25f)return false;
            }
            s=expandPose(pts);
            if(s.eyes.z<.80f||s.pelvis.z<.40f||s.pelvis.z>1.31f)return false;
        }
    }
    if(!in.valid||in.left)return false;
    clips.swap(replacement.clips);return true;
}
bool MotionLibrary::sample(Pose& pose,Skeleton& baked)const{
    int id=int(pose.move);if(id<=0||id>8||pose.kind!=Kind::Fighter)return false;
    const Clip& clip=clips[id];
    if(clip.samples<=0||!std::isfinite(pose.t))return false;
    float t=clamp(pose.t),phase=t;
    float amount=clip.blend;
    if(id<=2) {
        // Side steps in the ring need planted feet and a raised guard.
        if(pose.fighting)return false;
        amount*=smooth(pose.speed/.46f);
    }else if(id==3){
        // Settle in a compact guard. Do not restart the block every stride.
        phase=.54f+.121f*std::sin(pose.time*3.25f);
    }else{
        float at=contactPhases[id-4];
        phase=t<at?t*clip.impact/at:mix(clip.impact,1.f,(t-at)/(1-at));
        amount*=smooth(t/(.41f*at))*smooth((1-t)/(.56f*(1-at)));
    }
    if(amount<.001f)return false;
    float s=clamp(phase)*float(clip.samples-1);
    int a=std::min(clip.samples-2,int(s));
    float f=s-a;
    float scale=heights[std::clamp(pose.variant,0,8)]*pose.size;
    Points lo=flatten(clip.poses[a]);
    const Points hi=flatten(clip.poses[a+1]);
    const V x=right(pose.angle)*scale,y=fwd(pose.angle)*scale,z=up*scale;
    for(int i=0;i<22;++i){
        V v=mix(lo[i],hi[i],f);lo[i]=pose.pos+x*v.x+y*v.y+z*v.z;
    }
    baked=expandPose(lo);
    pose.captureMix=amount;
    return true;
}
}
