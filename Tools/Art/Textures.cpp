// Build the rest-space UVs and surface texture pages for both render targets.
#include "NeutralHead.h"
#include "SirajMath.h"
#include <string>
#include <vector>
#include <fstream>
#include <iostream>
#include <png.h>
#include <jpeglib.h>
using namespace siraj;
using Byte=unsigned char;
int channel(float v){return int(clamp(v)*255+.5f);}
struct Pixels{
    int w=0,h=0;std::vector<Byte> data;
    Pixels()=default;
    Pixels(int width,int height):w(width),h(height),data(w*h*4,255){}
    void png(const std::string& filename){
        png_image im{};im.version=PNG_IMAGE_VERSION;
        if(!png_image_begin_read_from_file(&im,filename.c_str()))throw std::runtime_error(filename);
        im.format=PNG_FORMAT_RGBA;
        w=im.width;h=im.height;data.resize(w*h*4);
        if(!png_image_finish_read(&im,nullptr,data.data(),0,nullptr))throw std::runtime_error(filename);
        png_image_free(&im);
    }
    void jpeg(const std::string& filename){
        FILE *f=fopen(filename.c_str(),"rb");if(!f)throw std::runtime_error(filename);
        jpeg_decompress_struct ctx{};jpeg_error_mgr errors{};
        ctx.err=jpeg_std_error(&errors);jpeg_create_decompress(&ctx);jpeg_stdio_src(&ctx,f);
        jpeg_read_header(&ctx,TRUE);ctx.out_color_space=JCS_EXT_RGBA;jpeg_start_decompress(&ctx);
        w=ctx.output_width;h=ctx.output_height;data.resize(w*h*4);
        while(ctx.output_scanline<ctx.output_height){
            JSAMPROW ptr=data.data()+ctx.output_scanline*w*4;
            jpeg_read_scanlines(&ctx,&ptr,1);
        }
        jpeg_finish_decompress(&ctx);jpeg_destroy_decompress(&ctx);fclose(f);
    }
    void write(const std::string& path){
        png_image im{};im.version=PNG_IMAGE_VERSION;im.width=w;im.height=h;im.format=PNG_FORMAT_RGBA;im.flags=PNG_IMAGE_FLAG_FAST;
        if(!png_image_write_to_file(&im,path.c_str(),0,data.data(),0,nullptr))throw std::runtime_error(path);
    }
    Color get(int x,int y)const{
        auto p=data.data()+4*(w*y+x);return Color(p[0],p[1],p[2])*(1.f/255);
    }
    Color at(float x,float y)const{
        x=clamp(x,0,w-1.001f);y=clamp(y,0,h-1.001f);
        int a=int(x),b=int(y);
        return mix(mix(get(a,b),get(a+1,b),x-a),mix(get(a,b+1),get(a+1,b+1),x-a),y-b);
    }
    void put(int x,int y,Color c,float alpha=1){
        auto p=data.data()+4*(w*y+x);p[0]=channel(c.r);p[1]=channel(c.g);p[2]=channel(c.b);p[3]=channel(alpha);
    }
};
float brightness(Color c){return c.r*.27f+c.g*.65f+c.b*.08f;}
struct Fitter {
    float eyeL,eyeR,eyeY,noseY,mouthY,chinY; uint32_t skin,hair;
};
static const Fitter fits[]={
    {0,0,0,0,0,0,0xb07d5f,0x14151a},
    {157,291,190,292,349,439,0xbc8869,0x16151b},
    {599,733,193,289,351,439,0xc48f71,0x261b20},
    {1045,1179,190,286,349,438,0xbc8768,0x38271f},
    {1478,1631,173,256,321,436,0x995f46,0x201919},
    {158,293,625,731,794,883,0xcc9972,0x503629},
    {598,739,625,725,785,882,0xb07759,0x1c1819},
    {1045,1182,619,706,771,880,0x84482f,0x201719},
    {1490,1630,621,721,789,883,0xa86f52,0x353138}
};
float remap(float t,float a,float b,float c,float d){return mix(c,d,clamp((t-a)/(b-a)));}
float ramp(float t,float a,float b){return smooth((t-a)/(b-a));}
Color pigment(int i,float u,float v,const Pixels& source,const Pixels& team){
    auto p=cast_map::sample(i,u,v);
    const auto& fit=fits[i];
    Color skin=rgb(fit.skin),hair=rgb(fit.hair);
    if(i==0){
        // The 3D scan basis is the actual neutral, unposed cross section. Only
        // the bind-pose vertices are projected. No runtime view-facing layer.
        float x=455-3390*p.x,y=455-3390*p.z;
        float sx=1392-3260*p.y,sy=446-3260*p.z;
        Color front=source.at(x,y),side=source.at(sx,sy);
        float q=ramp(p.facing,.155f,.63f);
        Color c=mix(side,front,q);
        float sideCoverage=ramp(p.facing,-.96f,-.51f)*ramp(p.z,-.125f,-.090f);
        float h=ramp(p.z,.036f,.083f);
        Color soft=mix(skin,hair,h);
        float use=std::max(q,sideCoverage);
        if(p.facing<-.40f)use*=ramp(p.z,-.086f,-.017f);
        // The neck junction is a skin surface, behind the visible beard.
        if(p.z<-.083f&&p.facing<.58f)use*=ramp(p.y,.016f,.074f);
        float haircap=ramp(p.z,.103f,.129f);
        c=mix(soft,c,use);
        return mix(c,hair,haircap);
    }
    const auto& body=cast_map::roster[i];
    float y=0;float down=-p.z;
    if(down<.0013f)y=fit.eyeY+(down-.0013f)*2050.f;
    else if(down<.0407f)y=remap(down,.0013f,.0407f,fit.eyeY,fit.noseY);
    else if(down<.0645f)y=remap(down,.0407f,.0645f,fit.noseY,fit.mouthY);
    else y=remap(down,.0645f,.117f,fit.mouthY,fit.chinY);
    float x=.5f*(fit.eyeL+fit.eyeR)-p.x*(fit.eyeR-fit.eyeL)/(.062f*body.cheek);
    float x0=((i-1)%4)*443.5f,y0=(i>4?443.5f:0);
    Color sample=team.at(clamp(x,x0+8,x0+435),clamp(y,y0+4,y0+438));
    Color neutral=mix(skin,hair,ramp(p.z,.059f,.078f));
    float coverage=ramp(p.facing,.135f,.62f)*ramp(y,y0+1,y0+25);
    if(i==4||i==8)neutral=mix(skin,hair,.36f*ramp(p.z,.060f,.078f));
    float stubble=ramp(-p.z,.045f,.093f)*ramp(p.facing,.01f,.73f)*body.stubble;
    neutral=mix(neutral,hair,stubble*.68f);
    return mix(neutral,sample,coverage);
}
void human(const std::string& base,const std::string& dest){
    Pixels face(4096,2048),pore(4096,2048),daigo,team;
    daigo.png(base+"DaigoFace.png");team.png(base+"Team.png");
    for(int id=0;id<=8;++id){
        int side=id==0?2048:1024,rows=side/2;
        int startX=id?((id-1)%4)*side:0,startY=id?1024+((id-1)/4)*512:0;
        for(int y=0;y<rows;++y)for(int x=0;x<side;++x){
            float u=clamp((x-5.5f)/(side-12)),v=clamp((y-5.5f)/(rows-12));
            face.put(startX+x,startY+y,pigment(id,u,v,daigo,team));
        }
        Rand random{uint32_t(118+id)};
        auto at=[&](int x,int y){return brightness(face.get(startX+std::clamp(x,0,side-1),startY+std::clamp(y,0,rows-1)));};
        for(int y=0;y<rows;++y)for(int x=0;x<side;++x){
            float dx=at(x-1,y)-at(x+1,y),dy=at(x,y+1)-at(x,y-1);
            float grain=random.real(-.06f,.06f);
            float rx=clamp(dx*.53f,-.16f,.16f)+grain;
            float ry=clamp(dy*.47f,-.16f,.16f)+random.real(-.05f,.05f);
            float wetness=.36f+.20f*(1-at(x,y))+grain;
            pore.put(startX+x,startY+y,{.5f+.5f*rx,.5f+.5f*ry,wetness});
        }
    }
    face.write(dest+"Faces.png");pore.write(dest+"Pores.png");
}
void surfaces(const std::string& base,const std::string& dest){
    // Store material albedo, pore direction, roughness and occlusion separately
    // from the artist's pigment. Repeated surfaces get their own physical scale.
    const char* labels[]={"Concrete046","Asphalt033","Bricks075A","Metal064","Metal049A","Fabric086",
        "Leather037","Planks037A","Rubber004","Fabric084"};
    Pixels pigmentPage(4096,4096),micro(4096,4096);
    std::string paths=base;
    for(int id=0;id<10;++id){
        std::string name=labels[id];
        Pixels albedo,normal,rough,ao;albedo.jpeg(paths+name+"_Color.jpg");normal.jpeg(paths+name+"_NormalGL.jpg");
        rough.jpeg(paths+name+"_Roughness.jpg");
        auto occlusion=paths+name+"_AmbientOcclusion.jpg";if(std::ifstream(occlusion).good())ao.jpeg(occlusion);
        int left=(id%4)*1024,top=(id/4)*1024;
        Color average{};
        average={0,0,0};
        for(int y=0;y<albedo.h;y+=8)for(int x=0;x<albedo.w;x+=8)average=average+albedo.get(x,y);
        average=average*(64.f/(albedo.w*albedo.h));
        std::cout<<name<<"  "<<brightness(average)<<std::endl;
        for(int y=0;y<1024;++y)for(int x=0;x<1024;++x){
            float u=((x-8+1008)%1008+.5f)/1008,v=((y-8+1008)%1008+.5f)/1008;
            Color c=albedo.at(u*albedo.w-.5f,v*albedo.h-.5f);
            auto fold=[&](float value,float avg){return .5f+clamp((value-avg)/std::max(.24f,avg)*.58f,-.49f,.48f);};
            Color grain{fold(c.r,average.r),fold(c.g,average.g),fold(c.b,average.b)};
            Color n=normal.at(u*normal.w-.5f,v*normal.h-.5f);float r=rough.at(u*rough.w-.5f,v*rough.h-.5f).r;
            float o=ao.w?ao.at(u*ao.w-.5f,v*ao.h-.5f).r:1;
            pigmentPage.put(left+x,top+y,grain,o);micro.put(left+x,top+y,{n.r,1-n.g,r});
        }
    }
    Rand noise{412697};
    for(int j=10;j<16;j++){
        int left=(j%4)*1024,top=(j/4)*1024;
        for(int y=0;y<1024;y++)for(int x=0;x<1024;x++){
            float g=noise.real(-1,1)*.65f+noise.real(-1,1)*.35f;
            float weave=std::sin(.61f*x+.002f*y)*std::sin(.61f*y);
            float tex=j==10?g*.061f:(j==11?weave*.1f+g*.1f:0);
            Color c{.5f+tex,.5f+tex,.5f+tex};
            pigmentPage.put(left+x,top+y,c);
            micro.put(left+x,top+y,{.5f+tex*.8f,.5f+tex*.45f+noise.real(-.04f,.04f),j==10?.43f+tex:.62f});
        }
    }
    pigmentPage.write(dest+"Finish.png");micro.write(dest+"Relief.png");
}
int main(int argc,char **argv) {
    if(argc!=4)return 1;
    std::string job=argv[1];
    if(job!="hall")human(argv[2],argv[3]);
    if(job!="face")surfaces(argv[2],argv[3]);
}
