#include "RoundGame.h"
#include <cstring>
namespace siraj {
bool Game::loadTrophy(const unsigned char* bytes,std::size_t size){
    if(!bytes||size<12||std::memcmp(bytes,"OMT1",4)!=0)return false;
    uint32_t n=0;std::memcpy(&n,bytes+4,4);
    if(n<12||n>300000||n%3||size!=8u+n*36u)return false;
    Mesh cup;cup.v.reserve(n);cup.idx.reserve(n);
    for(uint32_t i=0;i<n;++i){
        const auto* ptr=bytes+8+36*i;
        float q[8];std::memcpy(q,ptr,32);
        for(float f:q)if(!std::isfinite(f))return false;
        V point{q[0],q[1],q[2]},axis{q[3],q[4],q[5]};
        if(std::abs(point.x)>.46f||std::abs(point.y)>.405f||point.z<-.002f||point.z>1.89f||
            len2(axis)<.78f||len2(axis)>1.22f||ptr[35]>19||q[7]<0||q[7]>3)return false;
        Color c{ptr[32]/255.f,ptr[33]/255.f,ptr[34]/255.f};
        cup.v.push_back({point,unit(axis),Paint{c,q[7],q[6],Surface(ptr[35])},point,true});
        cup.idx.push_back(i);
    }
    trophy=std::move(cup);return true;
}
}
