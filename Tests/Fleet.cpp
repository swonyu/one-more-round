#include "Fleet.h"
#include "RoundGame.h"
#include <cstdio>
#include <cstdlib>

using namespace siraj;
namespace {
void require(bool pass,const char* why){
    if(!pass){std::fprintf(stderr,"Fleet check failed: %s\n",why);std::exit(1);}
}
// The two tree representations use the same physical street. Check both
// times of day because the wet reflections and shop lights change at dusk.
void checkCanopy(bool late){
    Harbor basic,full;
    basic.build(late,false);
    full.build(late,true);
    require(full.solids.size()==basic.solids.size(),"foliage added a collider");
    for(size_t i=0;i<full.solids.size();++i){
        const auto& a=basic.solids[i];const auto& b=full.solids[i];
        require(len2(a.center-b.center)==0&&len2(a.half-b.half)==0,"street geometry shifted");
    }
    require(full.lights.size()==basic.lights.size(),"street light count differs by quality");
    for(size_t i=0;i<full.lights.size();++i){
        const auto& a=basic.lights[i];const auto& b=full.lights[i];
        require(len2(a.p-b.p)==0&&a.radius==b.radius&&a.power==b.power&&
            a.color.r==b.color.r&&a.color.g==b.color.g&&a.color.b==b.color.b,"street lights shifted");
    }
    size_t dayLeaves=0;
    for(const auto& vert: full.fixed.v){
        if(vert.ink.surface!=Surface::Leaf)continue;
        require(std::isfinite(len2(vert.p))&&std::abs(len2(vert.n)-1.f)<.04f,"invalid foliage normal");
        if(vert.p.y>0&&vert.p.y<3.9f&&vert.p.x< -21.f&&vert.p.x> -36.f&&vert.p.z>.048f){
            require(vert.p.z>2.48f,"overhanging market branch below delivery clearance");
            ++dayLeaves;
        }
    }
    size_t ordinary=basic.fixed.idx.size()/3,detailed=full.fixed.idx.size()/3;
    require(dayLeaves>500&&detailed>ordinary&&detailed-ordinary<92000,"unexpected tree detail cost");
    std::printf("Market at %s, %zu collision boxes, %zu to %zu fixed triangles, %zu leaf vertices above road.\n",
        late?"dusk":"opening",basic.solids.size(),ordinary,detailed,dayLeaves);
}
void pressKey(Game& g,uint32_t key){
    Controls c;c.pressed=key;c.held=key;
    g.tick(c);
}
void checkBodies(const Harbor& fleet,const Harbor& district){
    require(fleet.solids.size()==3,"truck, scooter and bicycle");
    require(fleet.fixed.idx.size()%3==0&&fleet.fixed.idx.size()/3<38000,"parked triangle budget");
    for(const auto& b:fleet.solids){
        int copies=0;
        for(const auto& existing:district.solids)
            copies+=len2(b.center-existing.center)<.000001f&&len2(b.half-existing.half)<.000001f;
        require(copies==1,"each parked body integrated once");
        for(float side:{-1.f,1.f}){
            V start=b.center.xy()+V{side*(b.half.x+.619f),0};
            V wall=district.move(start,{-side*3.9f,0});
            require(district.clear(start)&&district.clear(wall),"standing space at either end");
            float gap=(wall.x-b.center.x)*side-b.half.x;
            require(gap>=.36f&&gap<.37f,"high-speed movement stopped outside the body");
            V focus=start+up*1.32f;
            V lens=district.camera(focus,focus+V{-side*3.34f,0,.64f});
            require(district.visible(focus,lens,.099f),"shoulder camera clipped vehicle");
        }
    }
    for(const auto& v:fleet.fixed.v){
        if(v.p.z<.005f)continue;
        bool inside=false;
        for(auto& s:fleet.solids){
            V d=v.p-s.center;
            inside|=std::abs(d.x)<=s.half.x&&std::abs(d.y)<=s.half.y&&std::abs(d.z)<=s.half.z;
        }
        require(inside,"visible body or mirror protrudes beyond collision box");
    }
    for(int j=0;j<Harbor::pedestrianCount;++j){
        for(int k=0;k<1600;++k){
            float heading;
            require(fleet.clear(district.pedestrian(j,k*.18f,heading),.36f),"pedestrian path clips a parked vehicle");
        }
    }
}
void visitStall(Game& g){
    pressKey(g,Quick2);
    for(int i=0;i<76;++i)g.tick({});
    require(g.street.assisted&&g.street.target==Place::Noodles,"scripted walk to the noodle stall");
    V stop=g.walking;
    pressKey(g,LightHit);
    for(int i=0;i<45;++i)g.tick({});
    require(g.street.marked&&!g.street.assisted&&len2(g.walking-stop)<1e-8f,"stop input left residual movement");
    pressKey(g,LightHit);
    require(g.street.assisted,"resume after stop");
    pressKey(g,East);
    require(!g.street.assisted&&g.street.marked,"manual input did not take over");
    pressKey(g,LightHit);
    for(int i=0;i<900&&g.street.assisted;++i){
        g.tick({});
        require(g.street.block.clear(g.walking,.359f),"walk crossed a parked vehicle");
    }
    require(!g.street.assisted&&g.street.near==Place::Noodles,"arrival after manual override");
    pressKey(g,Use);
    require(g.page==Page::Visit&&g.menu().size()==3,"stall entry");
    pressKey(g,ReturnTo);
    require(g.page==Page::District&&!g.career.visited(0),"stall exit without selecting a choice");
}
}
int main(){
    checkCanopy(false);checkCanopy(true);
    Game g;
    g.startCareer();g.enterGym(true);pressKey(g,TabNext);
    require(g.page==Page::District&&g.outside,"street from Tideway");
    Harbor fleet;parkFleet(fleet);
    checkBodies(fleet,g.street.block);
    visitStall(g);
    std::printf("Fleet %zu triangles. Both ends of three vehicles, 19200 pedestrian samples, stop, takeover, resume and stall passed.\n",
                fleet.fixed.idx.size()/3);
}
