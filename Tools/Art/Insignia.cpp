// The Tideway stamp. Three ring ropes cut through a rising sun.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <string>
#include <cstdint>
#include <fstream>
#include <png.h>
#include "SirajMath.h"
using namespace siraj;
static std::array<float,4> stamp(float x,float y,int n){
    float edge=std::pow(std::pow(std::abs(x),4.f)+std::pow(std::abs(y),4.f),.25f);
    if(edge>.962f)return {0,0,0,0};
    float r=std::sqrt(x*x+y*y);
    float s=y+.246f*x;
    float band=std::min({std::abs(s),std::abs(s-.251f),std::abs(s+.251f)});
    float noise=std::sin(x*755+y*23)*std::cos(213*x-y*339);
    float p=smooth((.94f-edge)/.16f);
    Color c=mix(rgb(0x263232),rgb(0x061012),p*.68f+.31f*smooth(y*.56f+.4f));
    float rope=n>=48?.054f:.059f;
    if(r<.682f){
        c=mix(rgb(0xff902c),rgb(0xee3a13),clamp(.5f+s*.748f));
        if(band<rope)c=rgb(0x0b1617);
        if(band>=rope&&band<rope+.009f&&n>=128)c=rgb(0xbb3414);
        if(r>.671f&&band>rope)c=mix(c,rgb(0xffc46a),.36f);
    }
    if(r>.733f&&r<.748f&&band>.124f&&n>=96)c=rgb(0xb56736);
    if(n>=128)c=c*(1+.038f*noise);
    return {c.r,c.g,c.b,1};
}
static std::vector<unsigned char> icon(int n){
    std::vector<unsigned char> pixels(n*n*4);
    int factor=n<256?8:3;
    for(int j=0;j<n;++j)for(int i=0;i<n;++i){
        float channels[4]={};
        for(int b=0;b<factor;++b)for(int a=0;a<factor;++a){
            auto p=stamp(2*(i+(a+.5f)/factor)/n-1,2*(j+(b+.5f)/factor)/n-1,n);
            for(int k=0;k<4;k++)channels[k]+=p[k];
        }
        for(int k=0;k<4;k++)pixels[(j*n+i)*4+k]=uint8_t(.5f+255*clamp(channels[k]/(k==3?float(factor*factor):std::max(1.f,channels[3]))));
    }
    png_image img{};img.version=PNG_IMAGE_VERSION;img.width=img.height=n;img.format=PNG_FORMAT_RGBA;
    std::size_t size=0;png_image_write_to_memory(&img,nullptr,&size,0,pixels.data(),0,nullptr);
    std::vector<unsigned char> bytes(size);
    png_image_write_to_memory(&img,bytes.data(),&size,0,pixels.data(),0,nullptr);bytes.resize(size);return bytes;
}
static void write(std::ofstream& f,const std::vector<unsigned char>& blob){
    f.write(reinterpret_cast<const char*>(blob.data()),blob.size());
}
static void value(std::ofstream& f,unsigned val,int n=2){
    for(int i=0;i<n;i++)f.put(char(val>>(i*8)));
}
int main(int argc,char**argv){
    if(argc!=3)return 1;
    std::ofstream out(argv[1],std::ios::binary);
    const int sizes[]={16,24,32,48,64,128,256};
    value(out,0);value(out,1);value(out,7);
    std::vector<std::vector<unsigned char>> layers;
    unsigned offset=6+7*16;
    for(int n:sizes){
        layers.push_back(icon(n));auto len=layers.back().size();
        value(out,n,1);value(out,n,1);value(out,0);value(out,1);value(out,32);
        value(out,unsigned(len),4);value(out,offset,4);offset+=len;
    }
    for(const auto& bytes:layers)write(out,bytes);
    for(int n:{16,32,128,256,512})for(int scale:{1,2}){
        auto sz=std::to_string(n);
        std::ofstream f(std::string(argv[2])+"/icon_"+sz+"x"+sz+(scale==2?"@2x":"")+".png",std::ios::binary);
        write(f,icon(n*scale));if(!f)return 2;
    }
    return !out;
}
