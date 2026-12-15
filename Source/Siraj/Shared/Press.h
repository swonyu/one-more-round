#pragma once
#include "SirajMath.h"
#include <string>
#include <string_view>
#include <vector>
namespace siraj {
struct Game;
enum class Face : int { Display=0, Condensed=1, Body=2, Detail=3 };
enum class Sheet : int { Ink=0, Photo=1, Cast=2 };
struct Glyph {
    float x=0,y=0,w=0,h=0,left=0,top=0,advance=0;
};
struct Fonts {
    static constexpr int chars=112,faces=4;
    static constexpr int side=2048;
    float size[faces]{},cap[faces]{};
    Glyph glyphs[faces][chars]{};
    int8_t kern[faces][chars][chars]{};
    static constexpr uint32_t extra[17]={0xa5,0x2019,0x2022,0x2018,0x201c,0x201d,0x00d7,0x2026,0x2013,0x2212,0x203a,0xb7,0x2192,0x2190,0x00b0,0xe9,0x2122};
    static uint32_t unicode(int i){return i<95?i+32:extra[i-95];}
    static int glyph(uint32_t c){
        if(c>=32&&c<127)return int(c)-32;
        for(int i=0;i<17;++i)if(extra[i]==c)return 95+i;
        return '?'-32;
    }
};
struct Point2 {float x=0,y=0;};
struct Ink {
    uint32_t color;
    float alpha;
    constexpr Ink(uint32_t rgb=0xffffff,float opacity=1):color(rgb),alpha(opacity){}
    Ink fade(float a) const{return {color,alpha*a};}
};
struct UIPlane {
    Point2 pos,uv;
    Ink color;
};
struct UIGroup {Sheet sheet;unsigned offset,count;};
class Press {
public:
    Fonts fonts{};
    std::vector<UIPlane> points;
    std::vector<UIGroup> groups;
    float ww=1920,hh=1080,left=0,top=0,scale=1;
    void viewport(int width,int height);
    Point2 toGame(float x,float y)const {return {(x-left)/scale,(y-top)/scale};}
    void begin();
    void batch(Sheet texture);
    void poly(Point2 a,Point2 b,Point2 c,Ink ca,Ink cb,Ink cc);
    void pic(Sheet sheet,float x,float y,float w,float h,Ink ink={},float u=0,float v=0,float du=1,float dv=1);
    void rect(float x,float y,float w,float h,Ink ink);
    void slant(float x,float y,float w,float h,float skew,Ink ink);
    void shade(float x,float y,float w,float h,Ink start,Ink end,bool vertical=false);
    void line(float x,float y,float endX,float endY,float size,Ink ink);
    float measure(std::string_view text,Face face,float size,float spacing=0) const;
    // Size is the actual cap height in the 1920 x 1080 reference frame.
    float type(std::string_view text,float x,float y,float size,Face face,Ink ink,float spacing=0,float align=0,float maxWidth=0);
    float paragraph(std::string_view s,float x,float y,float width,float cap,Face face,Ink ink,float line=1.62f);
    void frame(Game& game,int width,int height);
    void title(Game& game);
    void front(Game& game);
    void chapter(Game& game);
    void film(Game& game);
    void gym(Game& game);
    void district(Game& game);
    void coach(Game& game);
    void ring(Game& game);
    void bill(Game& game);
    void overlayMenu(Game& game);
    void badge(float x,float y,float r,Ink color,bool solid=true);
    static bool isSymbol(std::string_view key);
    bool symbol(std::string_view key,float x,float y,float size,Ink color);
    void cue(std::string_view key,std::string_view meaning,float x,float y,bool active=false);
    void choices(Game& game,float x,float y,float w,float rowHeight,int style=0);
};
}
