#include "Press.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <png.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace siraj;
static void check(bool b){if(!b)throw std::runtime_error("could not rasterize type");}
int main(int argc,char** argv){
    check(argc==3);
    const std::string root=argv[1],dst=argv[2];
    FT_Library library;
    check(!FT_Init_FreeType(&library));
    const char* files[]={"BarlowCondensed-BlackItalic.ttf","BarlowCondensed-Bold.ttf","Barlow-SemiBold.ttf","Barlow-Medium.ttf"};
    Fonts pack{};
    int side=Fonts::side;
    std::vector<unsigned char> px(side*side*4,255);
    for(int i=0;i<side*side;++i)px[i*4+3]=0;
    for(int y=0;y<8;y++)for(int x=0;x<8;++x)px[(y*side+x)*4+3]=255;
    int ox=14,oy=5,h=0;
    int sizes[]={210,132,80,76};
    for(int f=0;f<4;++f) {
        FT_Face face;
        check(!FT_New_Face(library,(root+"/"+files[f]).c_str(),0,&face));
        FT_Set_Pixel_Sizes(face,0,sizes[f]);
        check(!FT_Load_Char(face,'H',FT_LOAD_RENDER|FT_LOAD_NO_HINTING));
        pack.size[f]=float(sizes[f]);pack.cap[f]=float(face->glyph->bitmap_top);
        for(int i=0;i<Fonts::chars;++i){
            auto ch=Fonts::unicode(i);
            unsigned code=FT_Get_Char_Index(face,ch);
            if(!code)code=FT_Get_Char_Index(face,ch==0x2212?'-':ch==0x2192?'>':ch==0x2190?'<':'?');
            check(!FT_Load_Glyph(face,code,FT_LOAD_RENDER|FT_LOAD_NO_HINTING));
            auto slot=face->glyph;
            auto& g=pack.glyphs[f][i];
            if(ox+slot->bitmap.width+6>unsigned(side)) {ox=5;oy+=h+9;h=0;}
            check(oy+slot->bitmap.rows+5<unsigned(side));
            g.x=ox;g.y=oy;g.left=slot->bitmap_left;g.top=slot->bitmap_top;g.w=slot->bitmap.width;g.h=slot->bitmap.rows;
            g.advance=slot->advance.x/64.f;
            for(int y=0;y<g.h;y++)for(int x=0;x<g.w;x++)
                px[((oy+y)*side+(ox+x))*4+3]=slot->bitmap.buffer[y*slot->bitmap.pitch+x];
            for(int j=0;j<Fonts::chars;++j){
                FT_Vector k{};
                FT_Get_Kerning(face,code,FT_Get_Char_Index(face,Fonts::unicode(j)),FT_KERNING_UNFITTED,&k);
                pack.kern[f][i][j]=int8_t(std::max(-127L,std::min(127L,std::lround(k.x/16.f))));
            }
            ox+=int(g.w)+9;h=std::max(h,int(g.h));
        }
        std::cout<<files[f]<<" cap "<<pack.cap[f]<<" last row "<<oy+h<<"\n";
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
    std::ofstream file(dst+"/Press.bin",std::ios::binary);
    check(bool(file.write((const char*)&pack,sizeof(pack))));
    png_image out{};out.version=PNG_IMAGE_VERSION;out.width=side;out.height=side;out.format=PNG_FORMAT_RGBA;
    check(png_image_write_to_file(&out,(dst+"/Type.png").c_str(),0,px.data(),0,nullptr)!=0);
}
