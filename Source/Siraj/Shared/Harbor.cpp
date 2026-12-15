#include "Harbor.h"
#include "Fleet.h"
#include <cstring>
#include <queue>

namespace siraj {
namespace quay {

constexpr V east{1,0}, north{0,1}, west{-1,0}, south{0,-1};
constexpr float edgeX=72, bottomY=-51, topY=51.7f;

Landmark address(const char* name,V wall,V outward){
    return {name,wall+outward*.9f,wall+outward*3.1f,outward,
            wall+outward*1.12f+cross(up,outward)*1.4f};
}

const std::array<Landmark,int(Place::Count)> map={{
    address("Tideway Gym",    {-18,-6.4f},north),
    address("Pier Nine",      {55,6.2f},south),
    address("Highline",       {-54.5f,6.2f},south),
    address("Bay Arena",      {52,31.1f},south),
    address("Bayside Station",{16,-43},north),
    address("Shoe Repair",    {10,-6.4f},north),
    address("Harbor Baths",   {-57,-22.5f},south),
    address("Night Noodles",  {-27.4f,6.2f},south),
    address("Corner Market",  {24.9f,21.8f},north),
    address("Bay Lookout",    {-18,51.7f},south)
}};

// The same swept box is used by walking, route shortcuts and shoulder camera.
// Keep a 3 mm separation after impact so sliding never starts inside a wall.
struct Hit {
    float t=1;
    V normal{};
    bool blocked=false;
};

constexpr float foot=.025f, head=1.93f;
bool atStreet(const Solid& b){
    return b.center.z+b.half.z>foot && b.center.z-b.half.z<head;
}

Hit sweep(const std::vector<Solid>& solids,V p,V d,float radius,bool walking){
    Hit hit;
    for(const auto& b:solids){
        if(walking && !atStreet(b))continue;
        V q=p-b.center;
        V h=b.half+V{radius,radius,radius};
        if(std::abs(q.x)>h.x+std::abs(d.x) || std::abs(q.y)>h.y+std::abs(d.y))continue;
        float enter=0,leave=hit.t;
        V normal{};
        auto slab=[&](float pos,float step,float extent,V axis){
            if(std::abs(step)<1e-8f)return std::abs(pos)<=extent;
            float first=(-extent-pos)/step,last=(extent-pos)/step;
            if(first>last)std::swap(first,last);
            if(first>=enter){
                enter=first;
                normal=step>0?-axis:axis;
            }
            leave=std::min(last,leave);
            return enter<=leave;
        };
        if(!slab(q.x,d.x,h.x,east) || !slab(q.y,d.y,h.y,north))continue;
        if(!walking && !slab(q.z,d.z,h.z,up))continue;
        hit={enter,normal,true};
        if(hit.t<=0)break;
    }
    return hit;
}

bool inside(V p,float r){
    return std::abs(p.x)<edgeX-r && p.y>bottomY+r && p.y<topY-r;
}

} // namespace quay

const Landmark& landmark(Place place){
    auto i=std::size_t(place);
    return quay::map[i<quay::map.size()?i:0];
}

bool Harbor::clear(V p,float radius)const{
    if(radius<0 || !quay::inside(p,radius))return false;
    for(const auto& b:solids){
        if(std::abs(p.x-b.center.x)<=b.half.x+radius &&
           std::abs(p.y-b.center.y)<=b.half.y+radius && quay::atStreet(b))return false;
    }
    return true;
}

bool Harbor::visible(V a,V b,float radius)const{
    return !quay::sweep(solids,a,b-a,radius,false).blocked;
}

V Harbor::move(V from,V delta,float radius)const{
    V p=from.xy(),d=delta.xy();
    for(int i=0;i<3 && len2(d)>1e-12f;i++){
        auto hit=quay::sweep(solids,p,d,radius,true);
        if(!hit.blocked)return p+d;
        float k=std::max(0.f,hit.t-.003f/len(d));
        p+=d*k;
        d=(d-hit.normal*dot(d,hit.normal))*(1-k);
        if(len2(hit.normal)==0)break;
    }
    return p;
}

V Harbor::camera(V focus,V desired)const{
    auto clip=[&](V delta){
        auto hit=quay::sweep(solids,focus,delta,.125f,false);
        if(!hit.blocked)return delta;
        return delta*std::max(0.f,hit.t-.042f/std::max(.001f,len(delta)));
    };
    V d=clip(desired-focus);
    // In very narrow spaces, gain a high angle without pushing the lens
    // backwards through the wall or up through a low awning.
    if(len2(d)<1.44f){
        V lifted=clip(d+up*(1.55f*(1-smooth(len(d)/1.2f))));
        if(len2(lifted)>len2(d))d=lifted;
    }
    return focus+d;
}

std::vector<V> Harbor::route(V from,V to,float radius)const{
    from=from.xy();
    to=to.xy();
    if(!clear(from,radius)||!clear(to,radius))return {};
    auto link=[&](V a,V b){return !quay::sweep(solids,a,b-a,radius,true).blocked;};
    if(link(from,to))return {to};

    // Rasterize just the expanded footprints, never the triangles. At half a
    // metre per cell even bollards block a full grid interval at walking size.
    constexpr int w=289,h=207,count=w*h;
    constexpr float step=.5f;
    auto point=[](int id){
        return V{(id%w)*step-quay::edgeX,(id/w)*step+quay::bottomY};
    };
    std::vector<uint8_t> state(count,0);
    float pad=std::max(.255f,radius+.035f);
    for(const auto& b:solids){
        if(!quay::atStreet(b))continue;
        V low=b.center-b.half,high=b.center+b.half;
        int x0=std::max(0,int(std::ceil((low.x-pad+quay::edgeX)/step)));
        int x1=std::min(w-1,int(std::floor((high.x+pad+quay::edgeX)/step)));
        int y0=std::max(0,int(std::ceil((low.y-pad-quay::bottomY)/step)));
        int y1=std::min(h-1,int(std::floor((high.y+pad-quay::bottomY)/step)));
        if(x1<x0)continue;
        for(int y=y0;y<=y1;y++)std::fill_n(state.begin()+y*w+x0,x1-x0+1,1);
    }
    auto anchor=[&](V p){
        int ix=int(std::round((p.x+quay::edgeX)/step));
        int iy=int(std::round((p.y-quay::bottomY)/step));
        for(int ring=0;ring<=10;ring++){
            int selected=-1;
            float nearest=1e6f;
            for(int y=std::max(0,iy-ring);y<=std::min(h-1,iy+ring);y++){
                for(int x=std::max(0,ix-ring);x<=std::min(w-1,ix+ring);x++){
                    int i=y*w+x;
                    if(std::max(std::abs(y-iy),std::abs(x-ix))!=ring || state[i])continue;
                    V q=point(i);
                    float distance=len2(p-q);
                    if(distance<nearest && link(p,q)){nearest=distance;selected=i;}
                }
            }
            if(selected>=0)return selected;
        }
        return -1;
    };
    int start=anchor(from),goal=anchor(to);
    if(start<0||goal<0)return {};
    struct Node {
        int i,g,f;
        bool operator<(const Node& b)const{
            if(f!=b.f)return f>b.f;
            if(g!=b.g)return g<b.g;
            return i>b.i;
        }
    };
    auto estimate=[&](int i){
        int x=std::abs(i%w-goal%w),y=std::abs(i/w-goal/w);
        return 10*std::max(x,y)+4*std::min(x,y);
    };
    std::priority_queue<Node> open;
    std::vector<int> g(count,1000000),parent(count,-1);
    g[start]=0;
    open.push({start,0,estimate(start)});
    while(!open.empty()){
        int i=open.top().i;
        open.pop();
        if(i==goal)break;
        if(state[i])continue;
        state[i]=2;
        int cx=i%w,cy=i/w;
        for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
            if(cx+x<0||cx+x>=w||cy+y<0||cy+y>=h)continue;
            int j=i+y*w+x;
            if(state[j])continue;
            bool diagonal=x!=0&&y!=0;
            if(diagonal && (state[i+x]==1||state[i+y*w]==1))continue;
            int cost=g[i]+(diagonal?14:10);
            if(cost<g[j]){
                g[j]=cost;parent[j]=i;
                open.push({j,cost,cost+estimate(j)});
            }
        }
    }
    if(start!=goal && parent[goal]<0)return {};

    // Retain exact endpoints, then pull the path taut around street furniture.
    std::vector<V> reverse{to};
    int next=-1;
    for(int i=goal;i>=0;){
        int prev=parent[i];
        if(next<0||prev<0||next-i!=i-prev)reverse.push_back(point(i));
        next=i;i=prev;
    }
    std::vector<V> result;
    V here=from;
    for(int i=int(reverse.size())-1;i>=0;){
        if(!link(here,reverse[i]))return {};
        while(i>0&&link(here,reverse[i-1]))i--;
        if(len2(reverse[i]-here)>1e-10f)result.push_back(reverse[i]);
        here=reverse[i--];
    }
    return result;
}

namespace quay {

using S=Surface;
constexpr Paint ink{0x1b2227,0,.17f,S::Rubber};
constexpr Paint rubber{0x28282b,0,.18f,S::Rubber};
constexpr Paint iron{0x394246,0,.42f,S::Metal};
constexpr Paint pewter{0x666e70,0,.43f,S::Metal};
constexpr Paint zinc{0x909493,0,.50f,S::Metal};
constexpr Paint silver{0xbabbb2,0,.54f,S::Metal};
constexpr Paint rust{0x874832,0,.30f,S::Metal};
constexpr Paint coal{0x322a23,0,.25f,S::Wood};
constexpr Paint pine{0xb48255,0,.24f,S::Wood};
constexpr Paint oak{0x734732,0,.24f,S::Wood};
constexpr Paint teak{0x513227,0,.22f,S::Wood};
constexpr Paint plaster{0xc1b49d,0,.16f,S::Concrete};
constexpr Paint stone{0x88847e,0,.26f,S::Concrete};
constexpr Paint basalt{0x4d5352,0,.26f,S::Stone};
constexpr Paint brick{0x9c5842,0,.18f,S::Brick};
constexpr Paint butter{0xf1e3bf,0,.16f,S::Canvas};
constexpr Paint indigo{0x24395b,0,.13f,S::Canvas};
constexpr Paint teal{0x175151,0,.27f,S::Metal};
constexpr Paint moss{0x486147,0,.18f,S::Leaf};
constexpr Paint plum{0x833a32,0,.15f,S::Canvas};
constexpr Paint red{0xb73b29,0,.34f,S::Metal};
constexpr Paint orange{0xe46627,0,.17f,S::Canvas};
constexpr Paint gold{0xd7a852,0,.54f,S::Brass};
constexpr Paint white{0xdedcd0,0,.25f,S::Metal};
constexpr Paint chalk{0xd7d3c2,0,.33f,S::Concrete};
constexpr Paint road{0x535456,0,.49f,S::Asphalt};
constexpr Paint darkGlass{0x223139,.035f,.78f,S::Glass};
constexpr Paint glass{0x3e5460,.072f,.74f,S::Glass};
constexpr Paint amber{0xffbd74,1.45f,.1f,S::Light};
constexpr Paint milk{0xffeac4,1.42f,.12f,S::Light};
constexpr Paint pearl{0xdbedff,1.07f,.12f,S::Light};
constexpr Paint signal{0xff4026,1.29f,.1f,S::Light};

Paint tint(Paint p,float factor){
    p.color={clamp(p.color.r*factor),clamp(p.color.g*factor),clamp(p.color.b*factor)};
    return p;
}

Paint lit(uint32_t rgb0,float value){
    return {rgb0,value,.14f,S::Light};
}

// Extend the local paint under each panel so gradients stay in the vertex
// stream. A wall has a cool base at pavement level and a warm weathered top.
void panel(Mesh& m,V c,V a,V b,Paint p){
    m.quad(c-a-b,c+a-b,c+a+b,c-a+b,p);
}

void wash(Mesh& m,V c,V a,V b,Paint bottom,Paint top){
    auto base=m.v.size();
    panel(m,c,a,b,bottom);
    if(m.v.size()==base+4)m.v[base+2].ink=m.v[base+3].ink=top;
}

void beam(Mesh& m,V a,V b,float width,float thickness,Paint p){
    V along=(b-a)*.5f;
    V side=unit(cross(along,up),east);
    m.obox((a+b)*.5f,along,side*(width*.5f),unit(cross(along,side))*(thickness*.5f),p);
}

void cable(Mesh& m,V a,V b,float sag,float gauge,Paint p,int count=7){
    V last=a;
    for(int i=1;i<=count;i++){
        float t=float(i)/count;
        V v=mix(a,b,t)-up*(4*sag*t*(1-t));
        m.line(last,v,gauge,p,3);
        last=v;
    }
}

V compass(float a){return {std::cos(a),std::sin(a)};}

struct Face {
    Mesh& mesh;
    V base,n,u;
    Face(Mesh& m,V origin,V normal):mesh(m),base(origin),n(normal),u(cross(up,normal)){}
    V at(float x,float z,float d=0)const{return base+u*x+n*d+up*z;}
    Face offset(float x,float z,float d=0)const{return {mesh,at(x,z,d),n};}
    void patch(float x,float z,float d,float w,float h,Paint p)const{
        panel(mesh,at(x,z,d),u*(w*.5f),up*(h*.5f),p);
    }
    void blend(float x,float z,float d,float w,float h,Paint low,Paint high)const{
        wash(mesh,at(x,z,d),u*(w*.5f),up*(h*.5f),low,high);
    }
    void box(float x,float z,float d,float w,float h,float depth,Paint p)const{
        mesh.obox(at(x,z,d),u*(w*.5f),up*(h*.5f),n*(depth*.5f),p);
    }
    void disc(float x,float z,float d,float radius,Paint p,int sides=16)const{
        V c=at(x,z,d),last=c+u*radius;
        for(int i=1;i<=sides;i++){
            float a=tau*i/sides;
            V next=c+(u*std::cos(a)+up*std::sin(a))*radius;
            mesh.tri(c,last,next,p);
            last=next;
        }
    }
    void slash(float ax,float az,float bx,float bz,float d,float width,Paint p)const{
        V a=at(ax,az,d),b=at(bx,bz,d);
        V v=unit(b-a),s=cross(n,v)*(.5f*width);
        panel(mesh,(a+b)*.5f,(b-a)*.5f+v*(width*.41f),s,p);
    }
};

// A narrow signwriter's face on a 5 by 8 grid, with alternate short
// crossbars and a clipped corner on the round letters. Spaces lift the brush.
const char* letter(char c){
    static const char* alphabet[]={
        "000718485750 0353", "00084857463404 344352514000", "5748180701104051",
        "00083857513000", "58080050 0444", "580800 0444", "57481807011040515434",
        "0008 5058 0454", "0858 2820 0050", "185851400001", "0008 580350",
        "080050", "000824355850", "00085058", "100107184857514010", "00084857554404",
        "100107184857514010 3350", "00084857554404 2450", "571808061534445351401001",
        "0858 2820", "080110405158", "08203058", "080123335158", "0850 0058",
        "08243558 2420", "08580050",
        "100107184857514010 0157", "073830 1050", "071848575544030050",
        "071848575534 24545351401001", "380353 5850", "580805455451401001",
        "57180701104051534404", "085810", "04445557481807061404011040515344",
        "01505157481807051454"
    };
    if(c>='A'&&c<='Z')return alphabet[c-'A'];
    if(c>='0'&&c<='9')return alphabet[26+c-'0'];
    if(c=='-')return "0444";
    if(c=='/')return "0058";
    return "";
}

void lettering(Face face,const char* words,float w,float h,Paint p,float weight=1.07f,float lean=0){
    int count=int(std::strlen(words));
    if(count<1)return;
    float dx=w/(count*7.4f-2.4f),dy=h/8.f;
    float width=weight*std::min(dx,dy);
    for(int i=0;i<count;i++){
        auto point=[&](const char* a){
            float z=(a[1]-'0'-4)*dy;
            return std::pair<float,float>{(7.4f*i+a[0]-'0')*dx-w*.5f+z*lean,z};
        };
        const char* path=letter(words[i]);
        while(*path){
            if(*path==' '){path++;continue;}
            auto a=point(path);path+=2;
            while(*path&&*path!=' '){
                auto b=point(path);path+=2;
                if(a!=b)face.slash(a.first,a.second,b.first,b.second,0,width,p);
                a=b;
            }
        }
    }
}

void plaque(Face f,float width,float height,const char* words,Paint plate,Paint text){
    f.box(0,0,0,width,height,.082f,plate);
    for(float side:{-1.f,1.f}){
        f.patch(0,side*(height*.5f-.041f),.0425f,width-.08f,.014f,tint(text,.81f));
        f.patch(side*(width*.5f-.045f),0,.043f,.012f,height-.079f,tint(text,.81f));
    }
    float span=std::min(width*.83f,height*.5f*float(std::strlen(words)));
    lettering(f.offset(0,0,.049f),words,span,height*.512f,text,1.13f,.035f);
}

void tide(Face f,float radius,Paint p){
    f.disc(0,0,0,radius,p,32);
    for(int i=-1;i<=1;i++){
        float z=i*radius*.46f;
        float x=radius*std::sqrt(1-sq(z/radius))*.946f;
        f.slash(-x+.13f*z,z-.27f*x,x+.13f*z,z+.27f*x,.003f,radius*.112f,ink);
    }
}

struct Builder {
    Harbor& harbor;
    Mesh& m;
    bool dusk;
    Rand rng{5330221};
    bool foliage=false;
    explicit Builder(Harbor& h,bool fullTrees=false):harbor(h),m(h.fixed),dusk(h.evening),foliage(fullTrees){}
    Face front(Place p)const{
        const auto& mark=landmark(p);
        return {m,mark.door-mark.outward*.9f,mark.outward};
    }
    void solid(V c,V full){harbor.solids.push_back({c,full*.5f});}
    void solid(Face f,float x,float z,float d,float w,float h,float depth){
        V a=f.u*w+f.n*depth;
        solid(f.at(x,z,d),{std::abs(a.x),std::abs(a.y),h});
    }
    void lamp(V p,Color color,float radius,float power){
        harbor.lights.push_back({p,color,radius,power});
    }
    Paint light(Paint litColor,float day=.07f)const{
        if(!dusk)litColor.glow*=day;
        return litColor;
    }
    Paint pane(int i,bool shop=false)const{
        constexpr uint32_t warm[]={0xc78751,0xd1a471,0xf2c797,0xad6949,0xd4bca4,0x88a4ac};
        unsigned key=(unsigned(i)*273326509u+8277u)^((unsigned(i)*17731u)>>6);
        if(dusk && (shop||key%11<4))return {warm[(key>>5)%6],shop?.5f:.27f,.57f,S::Glass};
        return dusk?tint(darkGlass,.67f+float(key%5)*.12f):tint(glass,.88f+float(key%7)*.071f);
    }
    void shadow(V c,V x,V y,Paint ground,float strength=.7f);
    void contact(Face f,float width,float length,Paint ground);
    void street();
    void paving(V c,V x,V y,Paint p,int cols,int rows);
    void wornLine(V a,V b,float width,Paint p);
    void channel(V c,V along,float width,int bars);
    void crossing(V c,V along);
    void puddle(V c,V x,V y);
    void neighborhood();
    void market();
    void gym();
    void garage();
    void highline();
    void arena();
    void station();
    void repair();
    void baths();
    void noodles();
    void store();
    void shell(Face f,float w,float h,float depth,Paint wall,int levels,int sides=7,float opening=0,float clearance=3.32f,float jambDepth=.149f);
    void windows(Face f,float w,float h,int levels,int seed,bool balconies=false);
    void rowShop(Face f,float w,float depth,int levels,int style,const char* name);
    void shopGlass(Face f,float w,float h,int panes,Paint frame,bool open=false);
    void canopy(Face f,float w,float depth,Paint p,float drop=.29f);
    void awning(Face f,float w,float depth,Paint p,int cuts,bool stitched=false);
    void service(Face f,float w,float height);
    void cooler(Face f,float width=1);
    void shutter(Face f,float width,float height,Paint p);
    void roof(Face f,float w,float depth,float rise,Paint p);
    void utilityPole(V p,V side,bool cables);
    void cityLights();
    void lampPost(V p,V direction,bool active);
    void traffic(V p,V n);
    void waterfront();
    void skyline();
    void crossingTower();
    void horizon();
    void truss();
    void crane(V root,float heading);
    void props();
    void bench(Face f,float w);
    void bicycle(Face f,Paint body);
    void cart(Face f,Paint body);
    void truck(Face f,Paint body,bool van);
    void crates(Face f,int stack,bool catchOfDay);
    void machine(Face f,Paint p);
    void tree(V p,float scale,int variety);
    void pot(V p,float size,int variety);
    void lantern(Face f,float size,Paint shade);
    void menuBoard(Face f,const char* title);
    void enamelLamp(Face f,float size);
    void build();
};

#include "MorningCatch.inl"

void Builder::shadow(V c,V x,V y,Paint ground,float strength){
    // A narrow baked contact term for small supports. Directional and local
    // lamps still cast their actual shadow in the renderer.
    int count=10;
    if(cross(x,y).z<0)y=-y;
    V old=c+x;
    for(int i=1;i<=count;i++){
        V dir=compass(i*tau/count);
        V next=c+x*dir.x+y*dir.y;
        auto first=m.v.size();
        m.tri(c,old,next,ground);
        if(m.v.size()==first+3)m.v[first].ink=tint(ground,1-strength);
        old=next;
    }
}

void Builder::contact(Face f,float width,float length,Paint ground){
    V a=f.at(-width*.5f,.003f),b=f.at(width*.5f,.003f);
    auto first=m.v.size();
    m.quad(b,a,a+f.n*length,b+f.n*length,tint(ground,.41f));
    m.v[first+2].ink=m.v[first+3].ink=ground;
}

constexpr float tileInset=.006f;
void Builder::paving(V c,V x,V y,Paint p,int cols,int rows){
    // x and y span half of a paved apron. The seams expose the recessed
    // mortar bed, so grazing views and wet reflections keep their scale.
    panel(m,c-up*tileInset,x,y,tint(p,.66f));
    V a=x/float(cols),b=y/float(rows),u=unit(a),v=unit(b);
    for(int j=0;j<rows;j++)for(int i=0;i<cols;i++){
        float dye=rng.real(.934f,1.055f);
        float gloss=p.gloss+rng.real(-.08f,.12f);
        Paint tile=tint(p,dye);
        tile.gloss=gloss;
        V middle=c+a*(2*i-cols+1.f)+b*(2*j-rows+1.f);
        panel(m,middle,a-u*tileInset,b-v*tileInset,tile);
    }
}

void Builder::wornLine(V a,V b,float width,Paint p){
    V along=(b-a),side=unit(cross(up,along))*(width*.5f);
    int steps=std::max(1,int(len(along)/.91f));
    for(int i=0;i<steps;i++){
        V root=a+along*(float(i)/steps);
        V tip=root+along/float(steps);
        float s=rng.real(.78f,1.f);
        m.quad(root-side,tip-side*s,tip+side,root+side*s,tint(p,rng.real(.82f,1.f)));
        if(i%4==1 || width>.18f){
            for(int k=0;k<3;k++){
                V middle=mix(root,tip,rng.real(.09f,.92f))+side*rng.real(-.69f,.69f)+up*.001f;
                panel(m,middle,along*(rng.real(.008f,.045f)/steps),side*rng.real(.07f,.27f),road);
            }
        }
    }
}

void Builder::channel(V c,V along,float width,int bars){
    V side=unit(cross(up,along))*(width*.5f);
    panel(m,c,along,side,ink);
    for(float t:{-1.f,1.f})panel(m,c+side*t+up*.001f,along,unit(side)*.012f,pewter);
    for(int j=0;j<bars;j++){
        V p=c+along*((j+.5f)*2/bars-1)+up*.0016f;
        panel(m,p,along*(.44f/bars),side,pewter);
    }
}

void Builder::crossing(V c,V along){
    V side=cross(up,along);
    for(int j=-4;j<=4;j++){
        V p=c+along*(.754f*j);
        wornLine(p-side*1.37f,p+side*1.37f,.419f,chalk);
    }
    V yellow=side*1.11f;
    for(float sign:{-1.f,1.f}){
        V p=c+along*(sign*3.89f)+up*.006f;
        panel(m,p,along*.18f,yellow,{0xd0a555,0,.33f,S::Concrete});
        for(int k=-8;k<=8;k++){
            panel(m,p+side*(k*.128f)+up*.0016f,along*.142f,side*.021f,gold);
        }
    }
}

void Builder::puddle(V c,V x,V y){
    // A scalloped edge and mixed roughness break up the asphalt's specular
    // response instead of coating every street in a continuous mirror.
    int lobes=15;
    // Surface IDs interpolate in the material. Keep the entire fan on
    // asphalt, with only the moisture and reflected pigment changing.
    Paint pool{dusk?0x34383eU:0x535759U,.018f,.91f,S::Asphalt};
    Paint edge{0x3d4041,.01f,.66f,S::Asphalt};
    V old=c+x;
    for(int j=1;j<=lobes;j++){
        V dir=compass(tau*j/lobes);
        V q=j==lobes?c+x:c+(x*dir.x+y*dir.y)*rng.real(.58f,1.2f);
        auto first=m.v.size();
        m.tri(c,old,q,pool);
        if(m.v.size()==first+3){
            m.v[first+1].ink=m.v[first+2].ink=edge;
        }
        old=q;
    }
}

constexpr float asphaltZ=-.019f,slabZ=-.004f,bedZ=slabZ-.009f;
template<class Lay>
void pavements(Lay sidewalk){
    for(float sign:{-1.f,1.f}){
        float x0=sign<0?-72.f:43.f,x1=sign<0?-43.f:72.f;
        sidewalk(x0,x1,-51,-29.5f);
        sidewalk(x0,x1,-23.8f,-3.9f);
        sidewalk(x0,x1,3.9f,23.7f);
        if(sign<0)sidewalk(x0,x1,29.3f,42);
    }
    sidewalk(-37,-3.45f,-51,-29.5f);
    sidewalk(-37,-3.45f,-23.8f,-3.9f);
    sidewalk(-37,-21.2f,3.9f,23.7f);
    sidewalk(-14.8f,-3.45f,3.9f,23.7f);
    sidewalk(-37,-21.2f,29.3f,42);
    sidewalk(-14.8f,-3.45f,29.3f,42);
    sidewalk(3.45f,37,-51,-29.5f,true);
    sidewalk(3.45f,37,-23.8f,-3.9f);
    sidewalk(3.45f,37,3.9f,23.7f);
    sidewalk(3.45f,37,29.3f,42);
    sidewalk(37,72,29.3f,51.7f,true);
}

constexpr float paintWidth=.109f,curbRise=.0025f,curbInset=.094f,curbHalf=.089f;
constexpr V promenade{-17.5f,46.85f,slabZ},promenadeHalf{54.5f,4.85f};
template<class Draw>
void edgeLines(Draw draw){
    for(float x:{-60.f,-20.f,20.f,60.f})for(float sign:{-1.f,1.f}){
        float w=std::abs(x)>40?10.1f:12.4f;
        draw(V{x,sign*3.5f,-.012f},w,sign);
    }
}

void Builder::street(){
    // The playable floor is flush for feet, wheels and assists. Kerbs are
    // shallow poured edging, with deeper drainage channels inset beside it.
    panel(m,{0,0,asphaltZ},east*72.1f,north*51.9f,road);
    auto sidewalk=[&](float lo,float hi,float a,float b,bool stationPlaza=false){
        float cx=(lo+hi)*.5f,cy=(a+b)*.5f,dx=(hi-lo)*.5f,dy=(b-a)*.5f;
        V c{cx,cy,slabZ};
        Paint pavingStone=stationPlaza?Paint(0x9c9287,0,.35f,S::Stone):Paint(0x858583,0,.37f,S::Concrete);
        panel(m,{cx,cy,bedZ},east*dx,north*dy,pavingStone);
        // Individual paving is reserved for exposed edges, not under buildings.
        float pattern=stationPlaza?1.12f:1.45f;
        int nx=std::max(2,int((hi-lo)/pattern));
        int ny=std::max(2,int((b-a-4)/pattern));
        for(float sign:{-1.f,1.f}){
            if(!stationPlaza){
                paving(c+north*(sign*(dy-1)),east*dx,north,pavingStone,nx,3);
                paving(c+east*(sign*(dx-1)),east,north*(dy-2),pavingStone,3,ny);
            }
            V ex=c+east*(sign*(dx-curbInset))+up*curbRise;
            V ey=c+north*(sign*(dy-curbInset))+up*curbRise;
            panel(m,ex,east*curbHalf,north*dy,chalk);
            panel(m,ey,east*(dx-.187f),north*curbHalf,chalk);
            for(int i=1;i<nx;i++){
                V gap=ey+east*((2.f*i/nx-1)*dx)+up*.0012f;
                panel(m,gap,east*.009f,north*.087f,basalt);
            }
            for(int i=1;i<ny;i++){
                V gap=ex+north*((2.f*i/ny-1)*dy)+up*.0012f;
                panel(m,gap,east*.087f,north*.009f,basalt);
            }
        }
        if(stationPlaza)paving(c,east*dx,north*dy,pavingStone,2*nx,2*ny);
    };
    pavements(sidewalk);
    paving(promenade,east*promenadeHalf.x,north*promenadeHalf.y,
           {0x777776,0,.41f,S::Concrete},88,10);
    // Raised tactile guide from the platform forecourt to the waterfront.
    for(int side:{-1,1}){
        for(auto span:std::array<std::pair<float,float>,3>{{{-46,-30},{-23,-5},{5,23}}}){
            V c{side*4.29f,(span.first+span.second)*.5f,.0002f};
            V y=north*((span.second-span.first)*.5f);
            panel(m,c,east*.164f,y,{0xbd9854,0,.24f,S::Concrete});
            for(int j=-2;j<=2;j++)panel(m,c+east*(j*.06f)+up*.0014f,east*.013f,y,gold);
        }
    }

    for(float x:{-40.f,0.f,40.f}){
        for(float sign:{-1.f,1.f}){
            V c{x+sign*5.33f,0,-.009f};
            crossing(c,north);
            if(x==0){
                crossing({0,sign*5.8f,-.009f},east);
                crossing({0,sign*26.43f,-.009f},east);
            }
        }
        int end=x==40?22:39;
        for(int i=-41;i<end;i+=5){
            if(std::abs(i)<8||std::abs(std::abs(i)-26)<5)continue;
            V p{x,float(i),-.012f};
            wornLine(p,p+north*2.37f,.096f,tint(chalk,.9f));
        }
        for(float sign:{-1.f,1.f}){
            float xy=x+sign*(x==0?3.14f:2.74f);
            for(float y:{-22.6f,7.3f}){
                V start{xy,y,-.012f};
                wornLine(start,start+north*15.37f,.09f,chalk);
                channel(start+north*7.8f+east*(sign*.125f),north*.487f,.172f,14);
            }
        }
    }
    for(int i=-65;i<67;i+=5){
        if(std::abs(i)<=7||std::abs(std::abs(i)-40)<8)continue;
        V start{float(i),0,-.012f};
        wornLine(start,start+east*2.44f,.083f,{0xdda759,0,.39f,S::Asphalt});
    }
    edgeLines([&](V c,float w,float sign){
        wornLine(c-east*w,c+east*w,paintWidth,tint(chalk,.93f));
        channel(c+east*5.4f+north*(sign*.245f),east*.461f,.202f,16);
    });
    for(float sign:{-1.f,1.f}){
        // Traffic keeps left. The arrow tails have chipped paint.
        V p{-1.64f*sign,-13.8f*sign,-.011f};
        V f=north*sign,u=east*sign;
        wornLine(p-f*1.79f,p+f*.7f,.22f,chalk);
        m.tri(p-u*.52f+f*.56f,p+u*.52f+f*.56f,p+f*1.94f,chalk);
        wornLine(p-f*.59f,p-u*.42f+f*.1f,.178f,chalk);
        m.tri(p-u*.17f+f*.16f,p-u*.74f+f*.69f,p-u*.81f-f*.19f,chalk);
        V q{sign*7.6f,-1.72f*sign,-.012f};
        wornLine(q-north*1.38f,q+north*1.38f,.225f,chalk);
    }
    for(float y:{6.85f,19.08f,32.51f,41.59f})channel({-18,y,-.008f},east*3.17f,.178f,72);

    // Drain covers, service cuts, salt stains and short asphalt repairs.
    for(int i=0;i<23;i++){
        V c=i<12?V{-63.1f+i*11.6f,rng.real(-3.07f,3.07f),-.006f}:
            V{(i%3-1)*40.f+rng.real(-2.45f,2.45f),rng.real(-30.4f,23.3f),-.006f};
        m.tube(c-up*.026f,c,.368f,.368f,iron,16,true);
        m.ring(c+up*.0015f,.314f,.039f,pewter,16);
        m.ring(c+up*.002f,.174f,.013f,zinc,14);
        for(int j=-3;j<=3;j++){
            panel(m,c+east*(j*.071f)+up*.0025f,east*.0125f,north*(.262f-.01f*j*j),basalt);
        }
    }
    for(int i=0;i<93;i++){
        V c=i<35?V{rng.real(-69,69),rng.real(-3.65f,3.65f),-.015f}:
            V{(i%3-1)*40.f+rng.real(-2.68f,2.68f),rng.real(-39,27),-.015f};
        V dir=compass(rng.real(0,tau));
        Paint stain=tint(road,rng.real(.7f,.96f));
        for(int j=0;j<4;j++){
            V q=c+dir*rng.real(.13f,.68f)+cross(up,dir)*rng.real(-.16f,.16f);
            panel(m,(c+q)*.5f,(q-c)*.5f,cross(up,unit(q-c))*rng.real(.004f,.021f),stain);
            c=q;
        }
        if(i%3==0){
            V center=c+up*.0015f;
            panel(m,center,east*rng.real(.19f,1.04f),north*rng.real(.11f,.63f),tint(road,rng.real(.75f,.92f)));
        }
    }
    for(int i=0;i<69;i++){
        V p=i<19?V{rng.real(-20.33f,-15.62f),rng.real(4.7f,41.4f)}:
            i<42?V{rng.real(-67,67),rng.real(-3.2f,3.2f)}:
            V{rng.real(-2.7f,2.7f),rng.real(-30.4f,41)};
        p.z=-.0128f+rng.real(-.0005f,.0005f);
        V d=compass(rng.real(-.35f,.35f));
        puddle(p,d*rng.real(.23f,1.24f),cross(up,d)*rng.real(.12f,.72f));
    }
}

void Builder::cooler(Face f,float w){
    // Exterior condenser with a slotted grille, bolted frame and drain.
    f.box(0,0,.184f,w,.61f*w,.36f,white);
    f.patch(w*.318f,.031f,.366f,w*.246f,w*.352f,tint(zinc,.8f));
    f.disc(-w*.127f,0,.366f,.254f*w,iron,14);
    f.disc(-w*.127f,0,.368f,.067f*w,zinc,8);
    for(int i=-3;i<=3;i++){
        f.patch(-w*.127f,i*.061f*w,.371f,w*(.491f-.013f*i*i),.014f,zinc);
    }
    f.patch(.29f*w,.167f*w,.372f,.136f*w,.057f*w,teal);
    for(float sign:{-1.f,1.f})f.box(.34f*w*sign,-.341f*w,.19f,.072f,.081f,.42f,pewter);
}

void Builder::shutter(Face f,float w,float h,Paint p){
    f.patch(0,h*.5f,.007f,w+.08f,h+.06f,iron);
    f.blend(0,h*.5f,.011f,w,h,tint(p,.67f),p);
    for(int i=1;i<int(h/.123f);i++)f.patch(0,i*.123f,.014f,w-.066f,.018f,tint(p,.64f));
    f.box(0,.077f,.051f,w,.142f,.068f,pewter);
    f.box(0,h+.12f,.096f,w+.19f,.31f,.28f,p);
    solid(f,0,h+.12f,.096f,w+.19f,.31f,.28f);
    for(float s:{-1.f,1.f}){
        f.box(s*(w*.5f+.02f),h*.5f,.048f,.128f,h+.1f,.096f,pewter);
        f.patch(.33f*w*s,.845f,.02f,.21f,.074f,iron);
    }
}

void Builder::service(Face f,float w,float height){
    float x=w*.37f,h=std::max(2.6f,height-.19f);
    m.line(f.at(x,.04f,.118f),f.at(x,h,.118f),.068f,pewter,5);
    m.line(f.at(x,.179f,.12f),f.at(x,.028f,.287f),.067f,iron,5);
    for(float z=.54f;z<h;z+=2.99f)f.box(x,z,.085f,.19f,.068f,.201f,zinc);
    f.patch(-w*.24f,1.109f,.017f,1.12f,2.218f,iron);
    f.blend(-w*.24f,1.104f,.02f,.993f,2.14f,tint(zinc,.61f),zinc);
    f.patch(-w*.24f,1.63f,.024f,.488f,.37f,darkGlass);
    f.patch(-w*.24f+.36f,1.08f,.029f,.141f,.069f,silver);
    for(int i=0;i<5;i++)f.patch(-w*.24f,.285f+.053f*i,.031f,.71f,.019f,iron);
    f.box(.149f*w,1.24f,.127f,.513f,.74f,.214f,zinc);
    solid(f,.149f*w,1.24f,.127f,.516f,.748f,.221f);
    f.patch(.149f*w,1.375f,.236f,.35f,.139f,iron);
    m.line(f.at(.148f*w,1.61f,.112f),f.at(.148f*w,2.69f,.112f),.026f,iron,4);
    if(w>8.1f){
        cooler(f.offset(.077f*w,2.39f),.866f);
        solid(f,.077f*w,2.39f,.179f,.866f,.659f,.35f);
    }
    if(w>10.8f){
        shutter(f.offset(-.006f*w,0),1.99f,1.785f,zinc);
        for(int i=0;i<3;i++)f.patch(-.42f*w,i*.329f+.91f,.012f,.252f,.24f,i==1?teal:butter);
    }
}

void Builder::windows(Face f,float w,float h,int levels,int seed,bool balconies){
    if(levels<2||h<4.8f)return;
    Rand varied{unsigned(seed)*100003u+19u};
    float pitch=(h-3.28f)/(levels-1);
    int count=std::max(1,int((w-.22f)/(balconies?3.25f:2.81f)));
    float dx=(w-.58f)/count;
    for(int floor=1;floor<levels;floor++){
        float z=3.28f+(floor-.5f)*pitch;
        f.patch(0,z-pitch*.49f,.018f,w-.043f,.09f,tint(stone,.72f));
        for(int j=0;j<count;j++){
            float x=(j+.5f-count*.5f)*dx;
            float width=dx*(balconies?.71f:.59f),height=std::min(1.91f,pitch*(balconies?.72f:.49f));
            Paint reflected=pane(seed+101*j+17*floor);
            f.patch(x,z,.022f,width+.166f,height+.151f,iron);
            f.blend(x,z,.029f,width,height,tint(reflected,.68f),tint(reflected,1.24f));
            f.patch(x,z,.032f,.054f,height+.051f,zinc);
            if(varied.integer(3)==1){
                float side=varied.integer(2)?1.f:-1.f;
                Paint curtain=varied.integer(2)?tint(butter,.56f):tint(indigo,1.27f);
                f.patch(x+side*width*.295f,z,.033f,width*.348f,height*.974f,curtain);
                f.patch(x+side*width*.244f,z,.035f,width*.062f,height*.971f,tint(curtain,.73f));
            }else{
                f.patch(x,z+height*.22f,.034f,width,.039f,iron);
            }
            if(!balconies && (floor==1||floor==levels-1)){
                f.box(x,z-height*.5f-.094f,.07f,width+.29f,.081f,.175f,zinc);
            }
        }
        if(!balconies)continue;
        float base=z-pitch*.425f;
        f.box(0,base,.414f,w-.25f,.154f,.861f,stone);
        f.patch(0,base+.443f,.801f,w-.32f,.59f,tint(darkGlass,1.58f));
        f.box(0,base+.95f,.838f,w-.29f,.071f,.053f,zinc);
        for(int j=0;j<=count*2;j++){
            float x=(w-.35f)*(float(j)/(count*2)-.5f);
            f.patch(x,base+.512f,.866f,.043f,.875f,iron);
            if(j%4==0)f.box(x,base+.83f,.4f,.067f,1.62f,.84f,tint(white,.8f));
        }
        if(floor<4 && varied.integer(4)!=0){
            // Linen hung from the wall to dry. Deliberately uneven hems.
            float x=(varied.real(-.22f,.22f))*w;
            m.line(f.at(x-1.1f,base+1.985f,.68f),f.at(x+1.1f,base+1.985f,.68f),.027f,zinc,4);
            for(int k=-1;k<=1;k++){
                float drop=varied.real(.56f,.947f);
                Paint fabric=tint(k==0?butter:k<0?indigo:plum,varied.real(.66f,1.08f));
                f.blend(x+k*.58f,base+1.984f-drop*.5f,.71f,.48f,drop,tint(fabric,.71f),fabric);
                f.patch(x+k*.58f+.12f,base+1.984f-drop*.5f,.713f,.049f,drop,tint(fabric,.72f));
            }
        }
    }
}

void Builder::shell(Face f,float w,float h,float depth,Paint wall,int levels,int sides,float opening,float clearance,float jambDepth){
    solid(f,0,h*.5f,-depth*.5f+.035f,w+.12f,h,depth+.21f);
    auto wallPanel=[&](Face side,float span){
        side.blend(0,h*.5f,0,span,h,tint(wall,.69f),wall);
        side.blend(0,.236f,.009f,span,.472f,tint(basalt,.55f),stone);
        side.box(0,h-.066f,.017f,span+.048f,.181f,.147f,pewter);
        contact(side,span,.324f,stone);
    };
    if(opening>0){
        float pier=(w-opening)*.5f;
        for(float s:{-1.f,1.f}){
            Face flank=f.offset(s*(opening+pier)*.5f,0);
            wallPanel(flank,pier);
        }
        f.blend(0,(h+clearance)*.5f,0,opening,h-clearance,tint(wall,.82f),wall);
        f.box(0,h-.066f,.017f,opening,.181f,.147f,pewter);
        f.box(0,clearance+.14f,.009f,opening+.12f,.281f,.22f,iron);
        f.box(0,-.031f,-.5f*depth,w,.069f,depth,tint(oak,.82f));
        f.box(0,clearance+.17f,-.5f*depth,w,.329f,depth,coal);
        f.blend(0,clearance*.5f,-depth+.074f,w,clearance,ink,tint(wall,.51f));
        for(float s:{-1.f,1.f}){
            f.box(s*(opening*.5f+.042f),clearance*.5f,.069f,.145f,clearance,jambDepth,iron);
        }
    }else wallPanel(f,w);
    windows(f,w,h,levels,rng.integer(9000),false);
    Face rear(m,f.at(0,0,-depth),-f.n);
    wallPanel(rear,w);
    if(sides&4){
        service(rear,w,h);
        windows(rear,w,h,levels,rng.integer(9000),w>8&&levels<=5);
    }
    for(int sign:{-1,1}){
        Face flank(m,f.at(sign*w*.5f,0,-depth*.5f),f.u*float(sign));
        wallPanel(flank,depth);
        if(!(sides&(sign<0?1:2)))continue;
        service(flank,depth,h);
        windows(flank,depth,h,levels,rng.integer(8999),sign>0&&levels<=5);
    }
    panel(m,f.at(0,h,-depth*.5f),f.u*(w*.5f),-f.n*(depth*.5f),stone);
    if(h>7.f){
        // Rooftop mechanical penthouses and slender aerials break the roof line.
        float bay=w*.182f;
        f.box(-bay,h+.781f,-depth*.61f,bay*1.64f,1.56f,depth*.26f,tint(wall,.93f));
        f.box(-bay,h+1.594f,-depth*.61f,bay*1.7f,.081f,depth*.271f,zinc);
        V a=f.at(bay,h,-depth*.29f);
        m.line(a,a+up*2.6f,.04f,zinc,5);
        for(int i=0;i<3;i++){
            V q=a+up*(2.43f-i*.31f);
            m.line(q-f.u*.84f,q+f.u*.84f,.019f,iron,3);
        }
    }
}

void Builder::shopGlass(Face f,float w,float h,int panes,Paint frame,bool open){
    float dx=w/panes;
    f.patch(0,h*.5f,.049f,w+.186f,h+.117f,iron);
    for(int j=0;j<panes;j++){
        float x=(j+.5f-panes*.5f)*dx;
        Paint color=pane(rng.integer(9000),true);
        f.blend(x,h*.5f,.061f,dx-.057f,h-.088f,tint(color,.53f),tint(color,1.07f));
        if(open){
            // Layer the shop contents behind the near window bars.
            f.patch(x,h*.763f,.064f,dx-.096f,.088f,tint(coal,.8f));
            f.patch(x,h*.916f,.068f,dx*.52f,.041f,light(milk,.4f));
            for(int k=0;k<2;k++){
                float shelf=h*(.149f+k*.158f);
                f.patch(x,shelf,.065f,dx-.069f,.04f,teak);
                for(int i=-2;i<=2;i++){
                    float size=rng.real(.082f,.24f);
                    Paint pack=i==0?orange:i<0?butter:teal;
                    f.patch(x+i*dx*.159f,shelf+size*.5f+.014f,.068f,dx*.112f,size,tint(pack,rng.real(.56f,1.f)));
                }
            }
        }else{
            f.patch(x,h*.81f,.066f,dx-.056f,.068f,frame);
            if(j%3==1)f.patch(x+dx*.14f,h*.53f,.069f,dx*.5f,.319f,butter);
        }
        f.slash(x-dx*.414f,h*.603f,x+dx*.234f,h*.796f,.071f,.026f,tint(color,1.28f));
        f.box(x-dx*.5f,h*.5f,.102f,.071f,h,.074f,frame);
    }
    f.box(w*.5f,h*.5f,.102f,.081f,h,.083f,frame);
    for(float z:{.066f,h})f.box(0,z,.111f,w+.141f,.098f,.091f,frame);
}

void Builder::canopy(Face f,float w,float depth,Paint p,float drop){
    V across=f.u*(w*.5f),slope=f.n*depth-up*drop;
    m.obox(f.base+slope*.5f,-across,slope*.5f,unit(cross(slope,across))*.048f,p);
    f.box(0,-drop-.084f,depth,w,.211f,.051f,p);
    f.patch(0,-drop-.137f,depth+.027f,w,.043f,tint(butter,.86f));
    for(float sign:{-1.f,1.f}){
        float x=sign*(w*.5f-.14f);
        m.line(f.at(x,-drop-.63f,.031f),f.at(x,-drop-.063f,depth-.081f),.036f,iron,4);
    }
    solid(f,0,-drop*.5f-.061f,depth*.5f,w,drop+.28f,depth+.09f);
}

void Builder::awning(Face f,float w,float depth,Paint p,int cuts,bool stitched){
    canopy(f,w,depth,p,.32f);
    // Cloth valance, back folds and a short split at each door.
    float dx=w/cuts;
    for(int i=0;i<cuts;i++){
        float x=(i+.5f-cuts*.5f)*dx,drop=rng.real(.303f,.442f);
        float shift=rng.real(-.035f,.035f);
        Paint cloth=tint(p,rng.real(.82f,1.1f));
        if(stitched){
            catchMarket::curtain(f,x,dx,depth,drop,shift,cloth);
            continue;
        }
        V a=f.at(x-dx*.495f,-.51f,depth),b=f.at(x+dx*.495f,-.51f,depth);
        V c=f.at(x+dx*.467f+shift,-.51f-drop,depth+.032f);
        V d=f.at(x-dx*.467f+shift,-.51f-drop,depth+.032f);
        m.quad(d,c,b,a,cloth);
        m.quad(a,b,c,d,tint(cloth,.81f));
        f.patch(x,-.519f,depth+.049f,dx*.963f,.034f,butter);
    }
    solid(f,0,-.697f,depth,w,.431f,.086f);
}

void Builder::roof(Face f,float w,float depth,float rise,Paint p){
    for(float side:{-1.f,1.f}){
        V ridge=f.at(0,rise,.331f);
        V eave=f.at(side*(w*.5f+.345f),0,.331f);
        V direction=-f.n*(depth+.663f);
        V slant=ridge-eave;
        m.obox(eave+(slant+direction)*.5f,slant*.5f,direction*.5f,
               unit(cross(slant,direction))*.068f,p);
        for(int i=0;i<=int(w*1.7f);i++){
            V a=mix(eave,ridge,float(i)/(int(w*1.7f)))+up*.084f;
            m.line(a,a+direction,.032f,tint(p,1.29f),4);
        }
        beam(m,eave,eave+direction,.16f,.21f,iron);
        beam(m,eave,ridge,.174f,.22f,pewter);
    }
    auto triangle=[&](Face side){
        side.mesh.tri(side.at(-w*.5f,0),side.at(w*.5f,0),side.at(0,rise),tint(p,1.15f));
    };
    triangle(f);
    triangle({m,f.at(0,0,-depth),-f.n});
    m.tube(f.at(0,rise+.053f,.38f),f.at(0,rise+.053f,-depth-.38f),.142f,.142f,pewter,8,true);
}

void Builder::enamelLamp(Face f,float size){
    V mount=f.base,tip=f.at(0,.07f*size,.531f*size);
    m.line(mount,tip,.024f*size,iron,5);
    m.line(tip,tip-up*.181f*size,.035f*size,iron,5);
    m.tube(tip-up*.301f*size,tip-up*.141f*size,.216f*size,.063f*size,iron,10,true);
    m.ball(tip-up*.321f*size,{.076f*size,.076f*size,.109f*size},light(amber,.65f),7,4);
}

void Builder::lantern(Face f,float size,Paint shade){
    V c=f.base;
    float r=.172f*size;
    Paint body(shade.color,dusk?.82f:.23f,.12f,S::Fabric);
    m.line(c+up*(2.01f*r),c+up*(2.92f*r),.021f,iron,4);
    m.tube(c-up*(1.39f*r),c+up*(1.39f*r),r,r,body,10,false);
    for(float s:{-1.f,1.f}){
        V end=c+up*(1.39f*r*s);
        m.tube(end,end+up*(.435f*r*s),r,.683f*r,body,10,false);
        m.tube(c+up*(1.833f*r*s),c+up*(2.05f*r*s),.69f*r,.65f*r,ink,9,true);
        for(int i=0;i<3;i++)m.ring(c+up*(s*(.38f+.41f*i)*r),r,.012f,plum,10);
    }
    f.disc(0,0,r+.001f,r*.579f,ink,10);
    f.disc(0,0,r+.004f,r*.366f,body,9);
}

void Builder::menuBoard(Face f,const char* title){
    f.box(0,.503f,0,.621f,1.003f,.27f,oak);
    f.patch(0,.534f,.139f,.54f,.861f,ink);
    lettering(f.offset(0,.831f,.142f),title,.392f,.078f,butter);
    for(int j=0;j<5;j++){
        float z=.696f-.112f*j;
        f.patch(-.06f,z,.145f,.226f+.03f*(j%2),.019f,j%2?white:gold);
        f.patch(.159f,z,.145f,.069f,.02f,white);
    }
    solid(f,0,.502f,0,.64f,1.01f,.33f);
}

void Builder::rowShop(Face f,float w,float depth,int levels,int style,const char* name){
    constexpr Paint shades[]={plaster,brick,stone,{0xb5b6ac,0,.21f,S::Tile},
                            {0x956d58,0,.16f,S::Brick},{0xc3b6a3,0,.19f,S::Stone}};
    constexpr Paint paint[]={teal,indigo,plum,oak,iron,red};
    float h=3.63f+(levels-1)*(2.87f+.13f*(style%3));
    Paint color=paint[style%6];
    if(style==catchMarket::fishShop){
        catchMarket::fishCounter(*this,f,w,depth,h,shades[style%6],levels,name);
        return;
    }
    shell(f,w,h,depth,shades[style%6],levels);
    if(style%4==2){
        shutter(f.offset(-w*.136f,0),w*.56f,2.57f,zinc);
        shopGlass(f.offset(.342f*w,0),w*.204f,2.49f,2,iron,false);
    }else{
        shopGlass(f.offset(0,.131f),w*.864f,2.337f,std::max(4,int(w*.71f)),style%3==0?teak:pewter,style%3!=1);
        f.box(-.164f*w,1.074f,.192f,.045f,.471f,.071f,silver);
        f.box(-.114f*w,1.074f,.192f,.042f,.471f,.071f,silver);
        if(style%3==1){
            for(int j=-4;j<=4;j++)f.box(j*.12f+w*.29f,1.21f,.14f,.048f,2.347f,.139f,oak);
        }
    }
    if(style%4==0)awning(f.offset(0,3.093f,.055f),w*.878f,1.042f,color,int(w+.1f));
    else if(style%4==1)canopy(f.offset(0,2.81f),w*.919f,.934f,color);
    else f.box(0,2.898f,.139f,w+.061f,.137f,.367f,iron);
    if(name&&*name){
        float span=std::min(w*.806f,1.04f+.44f*float(std::strlen(name)));
        plaque(f.offset(0,3.218f,.234f),span,.553f,name,color,light(milk,.242f));
    }
    if(style%2==0)enamelLamp(f.offset(-.379f*w,3.49f),.88f);
    if(style%3==2){
        cooler(f.offset(.317f*w,3.475f),.832f);
        V mount=f.at(-.394f*w,3.47f,.57f);
        m.line(mount,f.at(-.394f*w,3.47f),.053f,iron,4);
        Face blade(m,mount-up*.46f,-f.u);
        blade.box(0,0,0,.81f,1.05f,.141f,color);
        for(float s:{-1.f,1.f}){
            Face label(m,blade.base+blade.n*(.074f*s),blade.n*s);
            label.disc(0,.034f,.003f,.298f,butter);
            label.slash(-.156f,-.079f,.167f,.164f,.006f,.101f,color);
        }
    }
    if(style%5==4 && levels<4)roof(f.offset(0,h),w,depth,w*.148f,basalt);
}

void Builder::gym(){
    Face f=front(Place::Gym);
    constexpr float w=17.7f,depth=15.86f;
    shell(f,w,8.14f,depth,brick,1,7,4.48f,3.15f);
    roof(f.offset(0,8.132f),w,depth,1.281f,tint(pewter,.83f));
    for(int j=-3;j<=3;j++){
        float x=j*2.415f;
        f.patch(x,6.278f,.018f,2.252f,2.586f,iron);
        for(int k=-1;k<=1;k++)for(int l=-1;l<=1;l++){
            float z=6.294f+k*.793f;
            auto p=pane((j+7)*71+k*17+l);
            f.blend(x+l*.689f,z,.029f,.634f,.721f,tint(p,.63f),tint(p,1.23f));
        }
        f.box(x,4.978f,.075f,2.29f,.108f,.21f,tint(zinc,.68f));
    }
    for(float s:{-1.f,1.f}){
        f.box(s*8.558f,4.058f,.063f,.41f,8.116f,.164f,tint(brick,.83f));
        f.box(s*4.761f,4.059f,.063f,.286f,8.118f,.171f,tint(brick,.81f));
        shopGlass(f.offset(s*3.419f,.892f),1.874f,2.138f,3,iron,false);
        shopGlass(f.offset(s*6.61f,.892f),2.658f,2.138f,4,iron,false);
        f.box(s*5.462f,.882f,.117f,5.894f,.121f,.282f,tint(zinc,.72f));
        f.box(s*2.201f,1.557f,.11f,.116f,3.115f,.203f,pewter);
        // Partly folded grid doors and tempered panes, with a clear centre.
        for(int j=0;j<4;j++){
            float x=s*(1.554f+.199f*j);
            f.box(x,1.53f,-.136f,.069f,3.046f,.47f,iron);
            f.patch(x+s*.087f,1.52f,.053f,.141f,2.86f,darkGlass);
            for(int k=0;k<4;k++)f.patch(x+s*.083f,.57f+.677f*k,.066f,.153f,.064f,pewter);
        }
        f.box(s*1.572f,1.121f,.14f,.06f,.47f,.05f,silver);
        f.box(s*1.952f,.262f,.147f,.711f,.466f,.127f,teal);
        enamelLamp(f.offset(s*2.496f,4.579f),1.14f);
        // Drainpipe and chained conduits, oxidised at their clips.
        float drain=s*8.097f;
        m.tube(f.at(drain,.087f,.192f),f.at(drain,8.242f,.192f),.074f,.076f,pewter,7,true);
        for(int k=0;k<5;k++)f.box(drain,.516f+k*1.649f,.14f,.201f,.057f,.292f,rust);
    }
    // The street entrance gives a real view into the training floor. It has
    // its own small ring behind the threshold so no interior mesh is resident.
    f.box(0,.292f,-6.91f,7.38f,.572f,7.38f,tint(teal,.63f));
    f.box(0,.581f,-6.91f,7.42f,.041f,7.42f,tint(teal,1.24f));
    lettering(f.offset(0,.329f,-3.211f),"TIDEWAY",2.013f,.248f,butter,1.34f,.073f);
    for(float side:{-1.f,1.f})for(float end:{-3.36f,-10.46f}){
        f.box(side*3.555f,1.05f,end,.111f,2.077f,.112f,iron);
        f.box(side*3.555f,1.46f,end,.237f,1.09f,.228f,side>0?plum:indigo);
        if(side<0)for(int j=0;j<4;j++){
            V a=f.at(-3.548f,.782f+.353f*j,end);
            m.line(a,a+f.u*7.096f,.026f,j==3?red:j==0?indigo:butter,6);
        }
    }
    for(float side:{-1.f,1.f}){
        float x=side*.992f;
        m.line(f.at(x,3.16f,-1.841f),f.at(x+.104f,2.474f,-1.759f),.018f,zinc,4);
        m.line(f.at(x,3.16f,-1.841f),f.at(x-.104f,2.474f,-1.759f),.018f,zinc,4);
        m.tube(f.at(x,.802f,-1.759f),f.at(x,2.47f,-1.759f),.198f,.183f,
               {side>0?0x4c2a23U:0x342926U,0,.29f,S::Leather},12,true);
        for(float z:{.906f,2.36f})m.tube(f.at(x,z-.033f,-1.759f),f.at(x,z+.033f,-1.759f),.208f,.208f,ink,10,false);
        f.patch(x,2.037f,-1.563f,.211f,.215f,gold);
    }
    f.box(0,3.05f,-5.7f,3.21f,.063f,.257f,milk);
    f.box(0,3.046f,-10.3f,3.21f,.063f,.257f,milk);
    plaque(f.offset(0,2.08f,-depth+.145f),5.1f,1.32f,"TIDEWAY",teal,butter);
    // Scratches on the old enamel and brick spandrels. The crest repeats on
    // both the exterior fascia and the hanging street blade.
    f.box(0,3.915f,.154f,6.556f,1.219f,.258f,rust);
    f.blend(0,3.912f,.291f,6.464f,1.106f,tint(iron,.69f),ink);
    lettering(f.offset(.552f,3.902f,.304f),"TIDEWAY GYM",4.878f,.631f,tint(butter,.94f),1.45f,.079f);
    tide(f.offset(-2.624f,3.903f,.307f),.441f,orange);
    for(int i=0;i<93;i++){
        float x=rng.real(-3.121f,3.166f);
        float z=rng.real()<.48f?rng.real(3.374f,3.581f):rng.real(4.242f,4.465f);
        f.patch(x,z,.314f,rng.real(.011f,.12f),rng.real(.014f,.042f),tint(i%2?rust:zinc,.57f));
    }
    for(int j=0;j<3;j++){
        Face poster=f.offset(2.916f+j*.518f,1.797f,.178f);
        poster.patch(0,0,0,.417f,.608f,j==1?teal:butter);
        poster.disc(0,.027f,.003f,.13f,j==1?orange:plum);
        for(int k=0;k<4;k++)poster.patch(0,-.167f-k*.031f,.005f,.291f,.01f,iron);
        lettering(poster.offset(0,.221f,.006f),j==1?"BAY":"CROWN",.318f,.058f,j==1?butter:ink);
    }
    plaque(f.offset(-2.647f,1.732f,.203f),.579f,.283f,"OPEN",teal,light(milk,.75f));
    f.box(0,.012f,.309f,3.066f,.029f,.671f,basalt);
    for(int j=-8;j<=8;j++)f.patch(j*.166f,.016f,.655f,.052f,.027f,silver);
    bench(f.offset(5.985f,0,.511f),2.246f);
    catchMarket::benchCatch(f.offset(5.985f,0,.511f));
    pot(f.at(-2.83f,0,.579f),.79f,0);
    pot(f.at(-3.432f,0,.472f),.647f,2);
    menuBoard(f.offset(-3.98f,0,.823f),"CLASS");
    bicycle(f.offset(-6.021f,0,.608f),teal);
    lamp(f.at(0,2.698f,-2.611f),rgb(0xffcb85),7.8f,dusk?4.89f:3.24f);
    lamp(f.at(-.92f,3.312f,1.412f),rgb(0xffbb74),6.24f,dusk?3.95f:1.11f);
}

void Builder::garage(){
    Face f=front(Place::Garage);
    constexpr float width=19.63f;
    shell(f,width,8.51f,15.499f,tint(zinc,.77f).as(S::Metal),1,7,5.8f,4.38f);
    roof(f.offset(0,8.51f),width,15.499f,1.173f,pewter);
    for(int j=-46;j<=46;j++){
        float x=.208f*j;
        if(std::abs(j)<15)continue;
        f.patch(x,4.451f,.019f,.045f,7.672f,tint(iron,.92f));
    }
    for(float s:{-1.f,1.f}){
        float x=6.392f*s;
        shutter(f.offset(x,0,.032f),5.172f,4.206f,tint(pewter,.81f));
        f.patch(x,6.283f,.045f,5.466f,1.279f,ink);
        for(int j=-4;j<=4;j++){
            f.blend(x+j*.59f,6.283f,.054f,.533f,1.092f,darkGlass,glass);
            f.patch(x+j*.59f,6.392f,.057f,.532f,.058f,pewter);
        }
        f.box(3.112f*s,4.181f,.103f,.381f,8.362f,.29f,tint(rust,.92f));
        f.patch(3.112f*s,1.214f,.261f,.37f,2.428f,ink);
        for(int j=0;j<7;j++){
            f.slash(3.112f*s-.138f,j*.333f+.126f,3.112f*s+.138f,j*.333f+.342f,.266f,.131f,gold);
        }
        enamelLamp(f.offset(x,4.974f),1.321f);
        for(int j=0;j<3;j++){
            float d=-2.28f-j*4.8f;
            f.box(s*2.67f,2.15f,d,.33f,4.3f,.375f,basalt);
            f.box(s*2.67f,1.86f,d+.207f,.332f,.264f,.042f,orange);
            f.box(s*1.52f,4.26f,d,1.976f,.091f,.164f,j%2?amber:pearl);
            m.line(f.at(s*2.637f,3.91f,d),f.at(-s*.52f,3.91f,d-.431f),.068f,rust,5);
        }
    }
    // Raised shutter, fluorescent interior and worn garage floor chevrons.
    f.blend(0,3.986f,.015f,5.563f,.79f,pewter,iron);
    for(int j=0;j<6;j++)f.patch(0,3.644f+j*.128f,.023f,5.552f,.038f,zinc);
    f.box(0,3.556f,.081f,5.56f,.109f,.123f,ink);
    f.box(0,.022f,-7.54f,5.572f,.063f,15.124f,tint(basalt,.89f));
    for(int j=0;j<11;j++){
        f.box(-2.509f+j*.495f,.064f,-.537f,.28f,.022f,.736f,j%2?gold:ink);
    }
    f.box(0,.633f,-5.461f,5.49f,1.155f,.21f,iron);
    f.patch(0,1.052f,-5.35f,5.41f,.227f,gold);
    f.box(0,6.117f,.171f,5.726f,2.016f,.17f,tint(iron,.71f));
    lettering(f.offset(0,6.379f,.269f),"PIER NINE",4.609f,.774f,light(milk,.31f),1.46f,.111f);
    lettering(f.offset(0,5.576f,.271f),"GARAGE",2.877f,.36f,orange,1.19f,.038f);
    f.patch(0,4.72f,.154f,5.801f,.115f,tint(orange,.89f));
    lettering(f.offset(6.409f,2.371f,.134f),"09",2.283f,1.996f,tint(chalk,.85f),1.18f);
    for(int j=0;j<4;j++){
        V p=f.at(4.47f+j*.843f,0,.571f);
        m.tube(p,p+up*.879f,.092f,.079f,iron,6,true);
        m.tube(p+up*.631f,p+up*.769f,.092f,.091f,gold,6,false);
        solid(p+up*.43f,{.174f,.174f,.893f});
    }
    truck(f.offset(-6.107f,0,2.012f),tint(white,.79f),true);
    lamp(f.at(0,3.215f,-1.492f),rgb(0xb9defe),8.6f,dusk?5.17f:2.53f);
    lamp(f.at(4.312f,3.829f,1.28f),rgb(0xffad64),7.8f,dusk?3.79f:.93f);
}

void Builder::highline(){
    Face f=front(Place::Highline);
    float w=18.8f,depth=15.4f;
    shell(f,w,5.28f,depth,tint(basalt,1.1f),1,7,4.92f,3.66f);
    for(float s:{-1.f,1.f}){
        shopGlass(f.offset(s*5.809f,.198f),6.009f,3.341f,5,iron,false);
        f.box(s*8.98f,2.628f,.192f,.465f,5.256f,.429f,pewter);
        f.box(s*2.499f,1.817f,.227f,.101f,3.63f,.281f,gold);
        solid(f,s*2.499f,1.817f,.227f,.111f,3.63f,.298f);
        f.box(s*2.199f,3.127f,-1.19f,.138f,.443f,2.195f,milk);
        f.box(s*1.279f,1.304f,-2.11f,.146f,2.608f,.163f,silver);
        f.blend(s*.622f,1.271f,-2.103f,1.227f,2.542f,iron,zinc);
        f.patch(s*.622f,1.315f,-2.094f,.892f,.033f,silver);
    }
    f.box(0,1.81f,-2.369f,5.03f,3.62f,.42f,iron);
    plaque(f.offset(0,2.928f,-2.072f),2.611f,.411f,"ROOF LIFT",iron,milk);
    f.box(1.542f,1.066f,-2.069f,.221f,.551f,.123f,pewter);
    f.disc(1.537f,1.19f,-1.989f,.042f,amber,8);
    canopy(f.offset(0,3.957f),6.51f,1.911f,iron,.046f);
    f.box(0,3.891f,1.961f,6.516f,.046f,.029f,light(milk,.41f));
    lettering(f.offset(0,4.632f,.112f),"HIGHLINE",7.108f,.712f,light(milk,.17f),1.01f,.129f);
    for(int storey=0;storey<7;storey++){
        float z=5.28f+storey*3.046f;
        float inset=storey>4?.861f:0;
        float span=w-2*inset,side=depth-2*inset;
        f.box(0,z+1.515f,-depth*.5f,span,3.03f,side,iron);
        f.box(0,z+.084f,-depth*.5f,span+.61f,.24f,side+.61f,tint(white,.73f));
        for(V n:{north,east,south,west}){
            float width=n.y?span:side;
            Face wall(m,f.at(0,z,-depth*.5f)+n*((n.y?side:span)*.5f+.019f),n);
            int pieces=int(width/1.676f);
            for(int j=0;j<pieces;j++){
                float x=((j+.5f)/pieces-.5f)*width;
                Paint p=pane(storey*19+j+int(n.x*5));
                wall.blend(x,1.702f,0,width/pieces-.091f,2.446f,tint(p,.57f),tint(p,1.231f));
                wall.patch(x,2.476f,.004f,width/pieces-.061f,.068f,pewter);
            }
            for(float s:{-1.f,1.f}){
                wall.box(s*(width*.5f-.19f),1.51f,.051f,.337f,3.077f,.259f,zinc);
            }
        }
    }
    float top=26.602f;
    f.box(0,top-.024f,-depth*.5f,w-1.03f,.197f,depth-1.03f,zinc);
    for(float s:{-1.f,1.f}){
        V a=f.at(s*7.962f,top,-1.28f);
        m.line(a,a+up*4.17f,.134f,pewter,6);
        auto lamps=f.offset(s*7.962f,top+4.289f,-1.28f);
        lamps.box(0,0,0,1.97f,1.067f,.249f,iron);
        for(int j=-1;j<=1;j++)for(int k:{-1,1}){
            lamps.disc(j*.577f,k*.252f,.133f,.201f,light(milk),8);
        }
    }
    for(int j=-8;j<=8;j++){
        f.box(j*.963f,top+.511f,-1.171f,.051f,1.164f,.05f,iron);
    }
    f.box(0,top+1.097f,-1.171f,15.563f,.066f,.066f,zinc);
    for(int j=0;j<8;j++){
        f.box(-7.312f,8.063f+j*1.291f,.173f,2.096f,1.24f,.157f,teal);
        char str[2]={"ENILHGIH"[j],0};
        lettering(f.offset(-7.312f,8.063f+j*1.291f,.263f),str,.634f,.812f,light(milk,.23f),1.19f);
    }
    lamp(f.at(0,3.244f,.744f),rgb(0xffe6b7),6.51f,dusk?4.15f:1.72f);
}

void Builder::arena(){
    Face f=front(Place::Arena);
    V center=f.at(0,0,-18.7f);
    constexpr float radius=16.44f;
    constexpr int segments=48;
    float rise=14.68f;
    for(int i=0;i<segments;i++){
        float angle=tau*(i+.5f)/segments;
        V n=compass(angle);
        Face bay(m,center+n*(radius*std::cos(pi/segments)),n);
        float span=2*radius*std::sin(pi/segments);
        Paint paneColor=pane(311+i);
        bay.blend(0,2.42f,0,span+.002f,4.84f,tint(paneColor,.519f),paneColor);
        bay.box(span*.485f,2.42f,.064f,.124f,4.84f,.231f,zinc);
        bay.patch(0,2.682f,.019f,span,.094f,pewter);
        bay.patch(0,3.819f,.024f,span*.689f,.079f,light(milk,.15f));
        bay.box(0,4.926f,.328f,span+.181f,.347f,1.117f,iron);
        V a=compass(tau*i/segments),b=compass(tau*(i+1)/segments);
        V l=center+a*radius+up*4.914f,r=center+b*radius+up*4.914f;
        float zh=rise+.836f*a.y;
        V ll=center+a*(radius+1.193f)+up*zh;
        V rr=center+b*(radius+1.193f)+up*(rise+.836f*b.y);
        m.quad(l,r,rr,ll,i%3?iron:pewter);
        for(int j=0;j<5;j++){
            float t=.171f+j*.153f;
            V p=mix(l,ll,t)+a*.041f,q=mix(r,rr,t)+b*.041f;
            m.quad(p,q,q+up*.593f,p+up*.593f,tint(paneColor,.97f));
        }
        beam(m,l+a*.136f,rr+b*.162f,.313f,.513f,i%4?white:tint(gold,1.03f));
        beam(m,ll,rr,.476f,.577f,zinc);
        beam(m,ll+a*.19f-up*.27f,rr+b*.19f-up*.27f,.079f,.122f,light(amber,.04f));
        m.tri(ll,rr,center+up*17.011f,pewter);
        if(i%3==0){
            bay.box(0,2.43f,.233f,.319f,4.86f,.513f,stone);
            bay.patch(0,2.612f,.497f,.201f,3.849f,light(milk,.091f));
        }
    }
    // Shallow slices follow the drum around both sides of the entrance.
    for(int j=0;j<46;j++){
        float dy=2*radius/46.f;
        float y=-radius+(j+.5f)*dy;
        float span=2*std::sqrt(sq(radius)-sq(std::max(0.f,std::abs(y)-dy*.5f)));
        solid(center+V{0,y,2.55f},{span+.81f,dy+.071f,5.101f});
    }
    solid(f,0,2.041f,-2.619f,13.247f,4.09f,5.379f);
    f.box(0,2.19f,-2.637f,13.2f,4.38f,5.211f,iron);
    for(int j=-3;j<=3;j++){
        float x=j*1.77f;
        Face gate=f.offset(x,0,.027f);
        shopGlass(gate,1.623f,2.834f,2,silver,false);
        gate.patch(0,1.253f,.17f,1.579f,.133f,tint(gold,.84f));
        gate.box(0,1.226f,.214f,.036f,.683f,.061f,silver);
        gate.patch(0,3.273f,.152f,1.176f,.127f,light(milk,.37f));
    }
    f.box(0,3.851f,.272f,14.99f,.384f,3.391f,iron);
    f.box(0,3.748f,1.963f,14.978f,.105f,.112f,light(amber,.091f));
    solid(f,0,3.851f,.272f,14.99f,.426f,3.391f);
    f.box(0,5.116f,-.013f,14.921f,2.311f,.466f,tint(teal,.73f));
    lettering(f.offset(0,5.089f,.237f),"BAY ARENA",11.2f,1.319f,light(milk,.257f),1.242f,.059f);
    for(float side:{-1.f,1.f}){
        Face sign=f.offset(side*8.012f,3.945f,-.329f);
        sign.box(0,0,0,1.09f,7.89f,.629f,pewter);
        sign.patch(0,0,.322f,.906f,7.492f,plum);
        for(int j=0;j<5;j++){
            char letterOnly[2]={"CROWN"[j],0};
            lettering(sign.offset(0,1.981f-j*1.021f,.332f),letterOnly,.551f,.723f,butter,1.26f);
        }
        sign.disc(0,2.99f,.33f,.322f,gold,12);
        solid(sign,0,0,0,1.12f,7.9f,.701f);
        float x=11.463f*side;
        f.box(x,1.232f,-3.609f,3.882f,2.469f,2.806f,tint(white,.69f));
        f.patch(x,1.623f,-2.185f,3.351f,1.045f,darkGlass);
        f.box(x,1.054f,-2.105f,3.484f,.093f,.349f,iron);
        plaque(f.offset(x,2.542f,-2.148f),4.012f,.677f,"TICKETS",iron,light(milk,.241f));
        solid(f,x,1.398f,-3.552f,3.996f,2.798f,3.254f);
        lamp(f.at(side*4.18f,3.327f,1.518f),rgb(side>0?0xffcb80:0xffe5bc),9.261f,dusk?5.12f:1.24f);
    }
    // Elevated ribbon with the Port Crown mark. Visible over the low sheds.
    Face crest=f.offset(0,10.186f,-.843f);
    crest.box(0,0,0,9.152f,4.62f,.324f,ink);
    for(int ray=-3;ray<=3;ray++){
        float angle=ray*.379f;
        crest.slash(.591f*std::sin(angle),-.116f+.591f*std::cos(angle),
                    1.954f*std::sin(angle),-.116f+1.954f*std::cos(angle),.181f,.187f,light(amber,.247f));
    }
    crest.patch(0,.071f,.185f,3.882f,.167f,gold);
    lettering(crest.offset(0,-1.108f,.179f),"PORT CROWN",7.701f,.919f,light(milk,.19f),1.28f,.067f);
}

void Builder::station(){
    // Through-running commuter line, carried clear of the pedestrian arcade.
    for(float y:{-50.66f,-46.721f}){
        m.box({0,y,4.492f},{236.4f,.422f,.746f},stone);
        m.box({0,y,5.231f},{236.4f,.095f,.646f},zinc);
    }
    m.box({0,-48.69f,4.739f},{236.4f,4.19f,.302f},basalt);
    for(float s:{-1.f,1.f})m.box({0,-48.69f+s*.672f,4.947f},{237,.11f,.121f},iron);
    for(int i=-8;i<=8;i++){
        V p{12.243f*i,-48.64f};
        // Leave the service walk behind the station broad enough for both
        // the player and a full navigation grid interval beside each pier.
        V support=p+V{0,.29f,2.182f};
        m.box(support,{1.058f,2.09f,4.365f},stone);
        m.box(p+up*3.986f,{2.861f,4.015f,.501f},stone);
        solid(support,{1.061f,2.093f,4.366f});
        m.line(p+V{0,1.88f,4.875f},p+V{0,1.88f,10.38f},.087f,pewter,6);
        m.line(p+V{0,1.88f,9.935f},p+V{0,-1.661f,9.935f},.079f,pewter,5);
        if(i<8){
            V a=p+up*9.834f;
            cable(m,a,a+east*12.243f,.303f,.023f,iron,5);
        }
        if(i%3==0)m.box(p+V{0,2.168f,4.433f},{3.77f,.09f,.096f},light(milk,.383f));
    }
    Face f=front(Place::Station);
    f.box(0,2.183f,-2.014f,21.095f,4.369f,3.946f,stone);
    solid(f,0,2.22f,-2.044f,21.251f,4.44f,4.413f);
    f.patch(0,1.596f,.018f,13.684f,3.185f,tint(darkGlass,.32f));
    for(int j=-5;j<=5;j++){
        float x=j*1.196f;
        f.patch(x,2.817f,.031f,.724f,.089f,light(milk,.554f));
        f.box(x+.58f,.436f,.237f,.228f,.877f,.452f,pewter);
        f.box(x+.58f,.911f,.24f,.25f,.106f,.463f,silver);
        f.patch(x+.58f,.703f,.471f,.111f,.124f,j>0?signal:lit(0x58e0ab,.91f));
        f.patch(x,1.781f,.034f,.042f,2.972f,iron);
    }
    // Reserve a gap in front of the ticket line for the two arrival marks.
    for(int side:{-1,1}){
        float x=side*8.283f;
        f.box(x,1.14f,.212f,2.388f,2.279f,.466f,silver);
        f.patch(x,1.726f,.451f,2.317f,.651f,tint(butter,.83f));
        for(int j=-2;j<=2;j++){
            f.patch(x+j*.386f,1.734f,.456f,.081f,.485f,j%2==0?teal:red);
        }
        for(float sign:{-1.f,1.f}){
            f.patch(x+sign*.51f,.992f,.459f,.578f,.33f,darkGlass);
            f.patch(x+sign*.51f,.655f,.461f,.31f,.079f,iron);
        }
        solid(f,x,1.162f,.212f,2.416f,2.324f,.469f);
    }
    f.box(0,3.615f,.813f,22.22f,.258f,2.891f,silver);
    f.box(0,3.932f,2.116f,22.206f,.77f,.341f,teal);
    solid(f,0,3.756f,.891f,22.22f,.987f,2.896f);
    lettering(f.offset(0,3.951f,2.304f),"BAYSIDE STATION",8.031f,.492f,light(milk,.288f),1.251f);
    f.patch(0,3.451f,2.221f,22.184f,.13f,orange);
    for(float s:{-1.f,1.f}){
        f.box(s*9.91f,1.762f,1.984f,.324f,3.52f,.342f,zinc);
        solid(f,s*9.91f,1.762f,1.984f,.337f,3.533f,.353f);
    }
    Face clock=f.offset(-5.788f,4.22f,2.402f);
    clock.disc(0,0,0,.853f,iron,32);
    clock.disc(0,0,.006f,.739f,light(milk,.251f),32);
    for(int i=0;i<12;i++){
        float a=tau*i/12;
        clock.slash(.574f*std::sin(a),.574f*std::cos(a),.673f*std::sin(a),.673f*std::cos(a),.012f,.044f,ink);
    }
    clock.slash(0,0,dusk?-.273f:.362f,dusk?-.224f:-.163f,.017f,.067f,ink);
    clock.slash(0,0,-.439f,.301f,.018f,.041f,ink);
    clock.disc(0,0,.02f,.052f,red,10);
    lamp(f.at(0,3.112f,1.557f),rgb(0xffedc7),7.689f,dusk?4.089f:1.325f);
}

void Builder::repair(){
    Face f=front(Place::Repair);
    shell(f,8.817f,10.018f,14.441f,tint(plaster,.87f),3);
    shopGlass(f.offset(0,.087f),2.042f,2.524f,2,teak,false);
    for(float s:{-1.f,1.f}){
        Face window=f.offset(s*2.657f,.711f);
        shopGlass(window,2.69f,1.789f,3,teak,false);
        window.box(0,.05f,.177f,2.715f,.119f,.341f,oak);
        for(int j=-1;j<=1;j++){
            float x=j*.781f;
            Paint leather={j==0?0x984d31U:j<0?0x473121U:0x30333bU,0,.31f,S::Leather};
            m.ball(window.at(x,.243f,.253f),{.238f,.097f,.09f},leather,7,4);
            m.ball(window.at(x-.124f,.324f,.248f),{.116f,.083f,.114f},leather,6,4);
            window.box(x,.159f,.251f,.46f,.048f,.176f,rubber);
        }
        for(int i=0;i<8;i++){
            f.patch(s*2.657f+.197f*(i-3.5f),.444f,.041f,.107f,.414f,i%2?oak:teak);
        }
    }
    canopy(f.offset(0,2.893f),8.147f,.828f,teal);
    plaque(f.offset(0,3.233f,.198f),6.017f,.666f,"SHOE REPAIR",teak,light(milk,.311f));
    // The old boot silhouette is cut from a hanging brass plate.
    Face blade(m,f.at(-3.748f,2.928f,.931f),-f.u);
    m.line(blade.base+up*.678f,f.at(-3.748f,3.606f),.044f,iron,5);
    m.line(blade.base+up*.607f,blade.base+up*.413f,.023f,iron,4);
    for(float s:{-1.f,1.f}){
        Face side(m,blade.base+blade.n*(s*.023f),blade.n*s);
        side.disc(0,0,0,.443f,gold,20);
        side.patch(-.099f,.043f,.003f,.214f,.321f,teak);
        side.patch(.036f,-.119f,.004f,.434f,.132f,teak);
        side.disc(.233f,-.123f,.005f,.063f,teak,9);
        side.patch(.03f,-.217f,.007f,.471f,.038f,ink);
    }
    enamelLamp(f.offset(0,3.698f),.93f);
    menuBoard(f.offset(-2.31f,0,.793f),"SOLES");
    pot(f.at(3.638f,0,.577f),.89f,2);
    lamp(f.at(-.722f,2.487f,.98f),rgb(0xffc88d),5.241f,dusk?2.633f:.51f);
}

void Builder::baths(){
    Face f=front(Place::Baths);
    float w=15.39f;
    shell(f,w,4.285f,15.906f,tint(plaster,.918f),1);
    roof(f.offset(0,4.285f),w,15.906f,2.838f,tint(iron,.939f));
    // Timber gable and raised entrance roof over the indigo split curtain.
    for(int i=-3;i<=3;i++){
        float x=i*1.706f,h=2.74f-.34f*std::abs(x);
        f.box(x,4.29f+h*.5f,.088f,.112f,h,.153f,teak);
    }
    f.box(0,4.198f,.089f,w,.241f,.187f,oak);
    f.patch(0,1.572f,.032f,w-.271f,3.148f,teak);
    shopGlass(f.offset(0,.071f,.057f),3.244f,2.518f,4,oak,false);
    for(float side:{-1.f,1.f}){
        float x=side*4.832f;
        shopGlass(f.offset(x,1.061f,.052f),4.111f,1.567f,7,oak,false);
        for(int i=0;i<11;i++){
            f.box(x+(i-5)*.367f,.548f,.183f,.308f,.869f,.123f,tint(oak,.785f+.071f*(i%4)));
        }
        f.box(1.846f*side,1.592f,.285f,.237f,3.178f,.416f,teak);
        lantern(f.offset(side*2.17f,2.307f,.489f),1.238f,orange);
        solid(f,side*1.846f,1.592f,.285f,.246f,3.182f,.427f);
        solid(f,side*2.17f,2.307f,.489f,.461f,.921f,.466f);
    }
    roof(f.offset(0,3.152f,1.583f),5.266f,1.994f,1.147f,iron);
    plaque(f.offset(0,3.414f,1.684f),3.496f,.589f,"HARBOR BATHS",teak,butter);
    f.box(0,2.826f,.371f,4.482f,.093f,.083f,pine);
    for(int j=-2;j<=2;j++){
        float x=j*.677f;
        f.blend(x,2.18f,.375f,.643f,1.24f,tint(indigo,.59f),indigo);
        f.patch(x+.208f,2.182f,.379f,.061f,1.23f,tint(indigo,.56f));
        f.patch(x,1.692f,.383f,.615f,.051f,butter);
        if(!j){
            f.disc(x,2.177f,.389f,.277f,butter,18);
            for(int k=-1;k<=1;k++)f.slash(k*.098f-.023f,2.059f,k*.098f+.014f,2.307f,.394f,.047f,indigo);
        }
    }
    solid(f,0,2.278f,.38f,3.339f,1.454f,.057f);
    solid(f,0,3.648f,.601f,5.677f,1.36f,2.993f);
    V stack=f.at(-5.22f,0,-9.15f);
    m.tube(stack,stack+up*18.767f,.819f,.593f,brick,14,true);
    for(int j=0;j<5;j++){
        V q=stack+up*(9.252f+j*2.282f);
        float r=.78f-.032f*j;
        m.tube(q,q+up*.214f,r,r,iron,12,false);
    }
    bench(f.offset(-4.264f,0,.794f),2.367f);
    pot(f.at(3.624f,0,.72f),1.061f,1);
    pot(f.at(4.367f,0,.517f),.588f,0);
    lamp(f.at(1.948f,2.262f,1.37f),rgb(0xffac5f),6.53f,dusk?3.038f:.77f);
}

void Builder::noodles(){
    Face f=front(Place::Noodles);
    shell(f,10.42f,3.91f,4.483f,oak,1,3,6.649f,2.917f);
    constexpr Paint enamel{0xf9f2d9,.023f,.49f}, cobalt{0x23476b,.02f,.47f};
    constexpr Paint steel{0xa2aaac,.025f,.57f,S::Metal}, tile{0xa3b4ab,.035f,.28f,S::Tile};
    constexpr Paint vermilion{0xb0442a,.02f,.3f}, lacquer{0x592624,0,.44f,S::Wood};
    constexpr float top=1.088f;

    // The stove and wash station sit on opposite sides of the pass.
    f.box(0,1.45f,-2.922f,6.61f,2.9f,.18f,teak);
    f.blend(0,1.842f,-2.827f,6.58f,1.81f,tint(tile,.64f),tile);
    for(int j=0;j<9;j++){
        float z=.994f+.2f*j;
        f.patch(0,z,-2.822f,6.57f,.009f,tint(teal,.8f));
        for(int k=-8;k<=8;k++)f.patch(.381f*k+.19f*(j%2),z+.1f,-2.821f,.007f,.19f,basalt);
    }
    f.patch(0,1.294f,-2.819f,6.57f,.061f,teal);
    for(float s:{-1.f,1.f}){
        f.box(s*3.315f,1.459f,-1.411f,.104f,2.918f,2.823f,teak);
        f.box(s*3.241f,1.646f,-1.519f,.052f,1.473f,2.391f,tint(tile,.75f));
        for(int j=0;j<8;j++)f.box(s*3.19f,1.414f,-.348f-j*.305f,.062f,2.827f,.041f,oak);
    }
    f.box(0,.457f,-2.486f,6.4f,.892f,.716f,iron);
    f.box(0,.938f,-2.463f,6.407f,.076f,.785f,steel);
    f.box(0,1.032f,-2.786f,6.406f,.134f,.062f,pewter);
    for(int i=-4;i<=4;i++){
        float x=i*.696f;
        f.box(x,.472f,-2.113f,.68f,.799f,.044f,pewter);
        f.box(x,.775f,-2.071f,.35f,.035f,.064f,steel);
    }

    // The pavement board and the kitchen use the same prices, in yen.
    constexpr const char* items[]={"SHOYU","MISO","SHIO","GYOZA","EGG","RICE"};
    constexpr const char* prices[]={"800","850","780","350","100","150"};
    auto menuLine=[&](Face line,int i,float scale,Paint text){
        float w=.073f*float(std::strlen(items[i]));
        lettering(line.offset((w*.5f-.426f)*scale,0),items[i],w*scale,.094f*scale,text,1.27f);
        lettering(line.offset(.308f*scale,0),prices[i],.226f*scale,.094f*scale,text,1.27f);
    };
    Face board=f.offset(-.114f,2.014f,-2.732f);
    board.box(0,0,0,2.27f,.879f,.163f,teak);
    for(int i=0;i<2;i++){
        Face card=board.offset(i? .546f:-.546f,0,.09f);
        card.patch(0,0,0,1.043f,.775f,enamel);
        lettering(card.offset(0,.256f,.005f),i?"SIDES":"RAMEN",.513f,.112f,vermilion,1.45f,.085f);
        card.patch(0,.157f,.005f,.865f,.013f,vermilion);
        for(int j=0;j<3;j++)menuLine(card.offset(0,.063f-j*.166f,.006f),3*i+j,1,ink);
    }
    f.box(-.114f,2.487f,-2.633f,2.375f,.085f,.332f,oak);
    f.box(-.114f,2.438f,-2.495f,2.127f,.025f,.05f,light(milk,.62f));

    // The shared tube faces outward. Wind the inside of each vessel toward
    // its axis so a high camera sees the glazed wall down to the contents.
    auto insideRim=[&](V rim,float upper,float lower,float depth,int sides,Paint glaze,Paint fill){
        V floor=rim-up*depth,last=f.u;
        for(int i=1;i<=sides;i++){
            float a=tau*(i%sides)/sides;
            V next=f.u*std::cos(a)+f.n*std::sin(a);
            m.quad(floor+last*lower,floor+next*lower,rim+next*upper,rim+last*upper,glaze);
            m.tri(floor,floor+next*lower,floor+last*lower,fill);
            last=next;
        }
    };
    // Nested porcelain bowls. The lip of each bowl hides the next foot.
    auto dishes=[&](V base,int count,float radius,Paint glaze){
        for(int i=0;i<count;i++){
            V p=base+up*(i*radius*.353f);
            V rim=p+up*(radius*.80f);
            m.tube(p,rim,radius*.46f,radius,glaze,12,false);
            m.tube(rim-up*(radius*.135f),rim,radius*.947f,radius*1.014f,i%2?cobalt:vermilion,12,false);
            if(i+1==count){
                m.ring(rim,radius*.956f,radius*.122f,enamel,12);
                insideRim(rim,radius*.895f,radius*.568f,radius*.484f,12,enamel,tile);
            }
        }
    };
    auto bottle=[&](V p,float h,Paint body,Paint cap,Paint label){
        float r=h*.169f;
        m.tube(p,p+up*(h*.623f),r*.93f,r,body,9,false);
        m.tube(p+up*(h*.623f),p+up*(h*.793f),r,r*.382f,body,9,false);
        m.line(p+up*(h*.793f),p+up*(h*.923f),r*.382f,body,8);
        m.tube(p+up*(h*.914f),p+up*h,r*.47f,r*.47f,cap,8,true);
        m.tube(p+up*(h*.138f),p+up*(h*.51f),r*.997f,r*1.027f,label,9,false);
        panel(m,p+up*(h*.339f)+f.n*(r*1.018f),f.u*(r*.27f),up*(h*.131f),cap);
    };
    constexpr Paint soy{0x462620,.015f,.57f,S::Glass}, olive{0x425735,.019f,.54f,S::Glass};
    for(float h:{1.58f,2.114f}){
        f.box(-2.294f,h-.034f,-2.589f,1.815f,.068f,.455f,oak);
        f.box(-2.294f,h-.068f,-2.395f,1.718f,.034f,.04f,light(milk,.34f));
        for(float x:{-3.025f,-1.582f}){
            m.line(f.at(x,h-.249f,-2.797f),f.at(x,h-.067f,-2.427f),.016f,iron);
            f.box(x,h-.147f,-2.794f,.038f,.271f,.038f,iron);
        }
    }
    for(int i=0;i<4;i++)dishes(f.at(-2.984f+i*.299f,1.58f,-2.552f),i==1?3:5,.117f,i==2?cobalt:enamel);
    for(int i=0;i<6;i++)bottle(f.at(-3.06f+i*.148f,2.114f,-2.557f),i%3?.338f:.272f,
                                i%2?olive:soy,i%3?gold:red,i%3?butter:vermilion);
    for(int i=0;i<3;i++){
        V p=f.at(-2.067f+i*.213f,2.114f,-2.544f);
        m.tube(p,p+up*.232f,.087f,.088f,i==1?teal:enamel,9,true);
        m.tube(p+up*.232f,p+up*.259f,.091f,.087f,pine,9,true);
        f.patch(-2.067f+i*.213f,2.23f,-2.452f,.072f,.115f,i==1?butter:plum);
    }
    // Deep sink with a swan-neck tap, side drain and a striped towel.
    f.box(-2.633f,.985f,-2.432f,.846f,.026f,.541f,silver);
    f.box(-2.633f,1,-2.432f,.774f,.007f,.474f,iron);
    for(int i=0;i<8;i++)f.box(-2.147f+i*.057f,.982f,-2.423f,.022f,.019f,.48f,zinc);
    V tap=f.at(-2.624f,.977f,-2.718f);
    m.line(tap,tap+up*.289f,.023f,silver,8);
    V end=tap+up*.289f;
    for(int i=1;i<=8;i++){
        float a=i*pi/8;
        V next=tap+up*(.289f+.114f*std::sin(a))+f.n*(.114f*(1-std::cos(a)));
        m.line(end,next,.022f,silver,7);
        end=next;
    }
    m.tube(end,end-up*.059f,.024f,.029f,steel,8,true);
    f.box(-2.395f,1.006f,-2.107f,.236f,.054f,.17f,butter);
    f.box(-2.395f,.878f,-2.036f,.232f,.281f,.038f,butter);
    for(int i=0;i<2;i++)f.patch(-2.395f,.767f+.026f*i,-2.014f,.231f,.013f,teal);

    // Chopping block, leeks and divided garnish tins.
    f.box(-1.216f,1.009f,-2.428f,.799f,.066f,.555f,pine);
    for(int j=0;j<6;j++){
        V p=f.at(-1.533f,1.052f+.008f*(j%2),-2.566f+j*.039f);
        m.line(p,p+f.u*.181f,.015f,chalk,5);
        for(int k=0;k<2;k++)m.line(p+f.u*.181f,p+f.u*(.452f+.054f*(j%3))+f.n*(.046f*(k-.5f)),.012f,
                                       k?moss:Paint(0x76944b),5);
    }
    for(int j=0;j<4;j++){
        float x=.014f+.262f*j;
        f.box(x,1.054f,-2.312f,.248f,.156f,.363f,steel);
        f.box(x,1.129f,-2.312f,.254f,.017f,.372f,silver);
        f.box(x,1.135f,-2.312f,.216f,.016f,.324f,j==0?moss:j==1?plum:j==2?oak:pine);
        for(int k=0;k<12;k++){
            V p=f.at(x+.052f*(k%3-1),1.145f,-2.422f+.069f*(k/3));
            if(j==0)m.ring(p+up*.008f,.019f,.013f,k%3?Paint(0x8ba641):Paint(0xd2dd8e),7);
            if(j==1)m.line(p-f.n*.036f,p+f.n*.045f+f.u*(.04f*std::sin(k))+up*.021f,.01f,
                          k%2?Paint(0xec7254):vermilion,4);
            if(j==2)m.ball(p,{.025f,.032f,.022f},k%2?butter:Paint(0xd3985b),7,3);
            if(j==3)m.box(p,{.034f,.087f,.02f},k%3?Paint(0xd69a47):butter,.41f*std::sin(2.f*k));
        }
    }
    f.box(.45f,1.326f,-2.576f,1.203f,.049f,.432f,steel);
    for(float x:{-.04f,.943f})m.line(f.at(x,1.155f,-2.802f),f.at(x,1.305f,-2.406f),.014f,pewter);
    for(int i=0;i<5;i++)bottle(f.at(.006f+.152f*i,1.351f,-2.556f),i%2?.198f:.169f,
                                i%2?soy:olive,i%2?red:ink,i%3?butter:gold);
    dishes(f.at(.846f,1.351f,-2.532f),3,.095f,enamel);

    // Extraction hood, baffle slats and hanging ladles over the stockpots.
    f.box(2.206f,2.638f,-2.503f,1.087f,.608f,.583f,pewter);
    f.box(2.206f,2.108f,-2.436f,1.952f,.214f,.819f,steel);
    f.box(2.206f,2.29f,-2.544f,1.942f,.152f,.582f,zinc);
    f.box(2.206f,2.011f,-2.017f,1.967f,.052f,.069f,silver);
    f.patch(2.206f,2.119f,-2.021f,1.831f,.123f,iron);
    for(int j=0;j<24;j++)f.slash(1.32f+j*.075f,2.068f,1.351f+j*.075f,2.167f,-2.016f,.024f,pewter);
    f.box(2.21f,1.972f,-2.103f,1.585f,.039f,.053f,light(milk,.61f));
    f.box(2.204f,1.38f,-2.778f,1.932f,.677f,.086f,zinc);
    f.box(2.208f,1.862f,-2.694f,1.905f,.033f,.038f,iron);
    for(float x:{1.31f,3.102f})f.box(x,1.858f,-2.76f,.035f,.054f,.144f,zinc);
    for(int j=0;j<5;j++){
        float x=1.401f+j*.167f;
        float z=1.576f-.054f*(j%3);
        m.line(f.at(x,1.866f,-2.657f),f.at(x-.04f,z,-2.616f),.013f,j%2?pine:iron,6);
        m.line(f.at(x,1.866f,-2.657f),f.at(x,1.872f,-2.705f),.013f,steel,5);
        if(j==1){
            f.box(x-.04f,z-.05f,-2.614f,.081f,.129f,.012f,steel);
            for(int k=-1;k<=1;k++)f.patch(x-.04f+.02f*k,z-.066f,-2.606f,.009f,.058f,iron);
        }else if(j==4){
            m.ring(f.at(x-.044f,z-.057f,-2.616f),.071f,.014f,steel,12,f.n);
            for(int k=-2;k<=2;k++)f.patch(x-.044f+.02f*k,z-.057f,-2.617f,.006f,.137f-.012f*std::abs(k),steel);
        }else{
            m.ball(f.at(x-.047f,z-.038f,-2.615f),{.065f,.032f,.071f},steel,9,4);
            f.disc(x-.047f,z-.038f,-2.581f,.044f,pewter,9);
        }
    }
    f.box(2.223f,1.028f,-2.385f,1.941f,.106f,.762f,iron);
    auto stockpot=[&](float x,float r,float h,bool covered){
        V p=f.at(x,1.123f,-2.353f),lip=p+up*h;
        m.tube(p-up*.042f,p,r*1.048f,r*1.016f,ink,12,true);
        m.tube(p,lip,r*.954f,r,steel,16,false);
        m.line(p+up*.024f,p+up*.044f,r*.976f,pewter,16);
        m.line(lip-up*.025f,lip,r*1.031f,silver,16);
        m.ring(lip,r,.02f,silver,16);
        for(float s:{-1.f,1.f}){
            V handle=lip+f.u*(s*r)-up*.086f;
            m.line(handle,handle+f.u*(s*.078f),.021f,pewter,6);
            m.line(handle+f.u*(s*.078f)-f.n*.071f,handle+f.u*(s*.078f)+f.n*.071f,.019f,iron,6);
        }
        if(covered){
            m.tube(lip,lip+up*.053f,r*1.046f,r*.486f,silver,16,true);
            m.tube(lip+up*.053f,lip+up*.097f,.038f,.056f,ink,10,true);
        }else{
            insideRim(lip,r-.01f,r-.012f,.051f,16,pewter,Paint(0xb77738,0,.73f));
            m.line(lip+f.u*.059f-up*.071f,lip+f.u*.287f+up*.28f,.02f,pine,8);
        }
        f.disc(x,1.03f,-1.996f,.035f,ink,10);
        f.slash(x,1.032f,x+.017f,1.053f,-1.993f,.008f,enamel);
    };
    stockpot(1.694f,.222f,.339f,true);
    stockpot(2.57f,.302f,.471f,false);

    // Eight differently aged boards use the old menu's eight random draws.
    // This keeps the awning folds and the rest of the neighborhood stable.
    f.box(0,.495f,-.248f,6.494f,.981f,.651f,teak);
    f.box(0,1.033f,-.098f,6.659f,.11f,.811f,pine);
    for(int j=0;j<8;j++){
        float x=(j-3.5f)*.806f;
        f.box(x,.548f,.089f,.779f,.769f,.086f,tint(oak,rng.real(.78f,1.18f)));
        for(int k=-2;k<=2;k++)f.patch(x+.147f*k,.545f,.134f,.014f,.766f,teak);
    }
    f.box(0,.94f,.124f,6.481f,.077f,.126f,oak);
    f.box(0,.134f,.126f,6.481f,.104f,.123f,coal);
    f.box(0,1.019f,.306f,6.633f,.026f,.018f,teak);
    for(int j=0;j<28;j++){
        float x=-3.129f+.227f*j+.044f*std::sin(4.3f*j);
        f.slash(x,1.079f,x+.024f+.023f*(j%5),1.073f+.004f*(j%3),.309f,.004f,j%3?oak:butter);
    }
    for(float s:{-1.f,1.f}){
        V stool=f.at(s*(3*.882f),0,.723f);
        m.tube(stool,stool+up*.646f,.049f,.044f,iron,9,true);
        m.tube(stool,stool+up*.056f,.184f,.113f,pewter,14,true);
        m.tube(stool+up*.603f,stool+up*.709f,.212f,.216f,plum.as(S::Leather),16,true);
        m.ring(stool+up*.711f,.197f,.004f,tint(butter,.7f),16);
        m.line(stool+up*.602f,stool+up*.625f,.216f,iron,16);
        m.ring(stool+up*.249f,.172f,.031f,silver,16);
        m.line(stool+up*.229f,stool+up*.249f,.187f,pewter,16);
        for(int j=0;j<3;j++)m.line(stool+up*.239f,stool+up*.239f+compass(tau*j/3)*.175f,.013f,pewter,5);
        solid(stool+up*.34f,{.447f,.447f,.761f});
    }

    // Two empty seats, with the chopsticks resting across porcelain bridges.
    auto setting=[&](float x,Paint glaze){
        V cup=f.at(x+.209f,top,-.121f);
        shadow(cup+up*.001f,f.u*.058f,f.n*.05f,pine,.58f);
        m.tube(cup,cup+up*.102f,.033f,.045f,glaze,12,false);
        m.line(cup+up*.085f,cup+up*.092f,.0445f,enamel,12);
        m.ring(cup+up*.102f,.042f,.006f,enamel,12);
        insideRim(cup+up*.102f,.039f,.037f,.019f,12,enamel,Paint(0x65713e,0,.62f));
        f.box(x+.029f,top+.003f,.128f,.264f,.006f,.108f,butter);
        f.box(x-.045f,top+.012f,.128f,.022f,.012f,.061f,glaze);
        for(float s:{-1.f,1.f}){
            V tip=f.at(x-.087f,top+.023f,.128f+s*.009f);
            V heel=f.at(x+.135f,top+.011f,.128f+s*.009f);
            m.tube(tip,heel,.002f,.005f,oak,6,true);
            m.tube(mix(tip,heel,.71f),heel,.0045f,.0055f,lacquer,6,true);
        }
    };
    setting(-2.64f,cobalt);
    setting(2.64f,vermilion);
    auto caddy=[&](float x){
        f.box(x,top+.014f,-.262f,.483f,.028f,.223f,lacquer);
        for(float side:{-1.f,1.f}){
            f.box(x,top+.036f,-.262f+side*.105f,.483f,.049f,.011f,teak);
            f.box(x+side*.236f,top+.046f,-.262f,.012f,.069f,.21f,teak);
        }
        bottle(f.at(x-.15f,top+.028f,-.273f),.231f,soy,red,enamel);
        bottle(f.at(x-.04f,top+.028f,-.29f),.185f,Paint(0xb47534,0,.6f),ink,butter);
        V jar=f.at(x+.111f,top+.028f,-.242f);
        m.tube(jar,jar+up*.093f,.062f,.071f,vermilion,10,true);
        m.tube(jar+up*.094f,jar+up*.118f,.081f,.033f,ink,10,true);
        m.tube(jar+up*.117f,jar+up*.141f,.016f,.023f,ink,8,true);
        m.line(jar+up*.075f,jar+up*.164f+f.u*.107f,.006f,pine,6);
    };
    caddy(-1.873f);
    caddy(1.648f);
    // An insulated tea server at the end of the counter.
    V flask=f.at(-1.484f,top,-.246f);
    shadow(flask+up*.001f,f.u*.123f,f.n*.108f,pine,.66f);
    m.tube(flask,flask+up*.232f,.087f,.079f,teal,14,true);
    m.tube(flask+up*.232f,flask+up*.264f,.079f,.049f,silver,14,true);
    m.tube(flask+up*.262f,flask+up*.298f,.053f,.067f,ink,12,true);
    m.line(flask+up*.268f,flask+up*.282f-f.u*.111f,.018f,ink,6);
    for(float z:{.091f,.227f})m.line(flask+up*z+f.u*.068f,flask+up*z+f.u*.139f,.014f,ink,6);
    m.line(flask+up*.091f+f.u*.139f,flask+up*.227f+f.u*.139f,.014f,ink,6);
    dishes(f.at(1.102f,top,-.245f),3,.106f,enamel);
    f.box(2.094f,top+.046f,-.282f,.238f,.092f,.123f,tint(teak,.8f));
    f.box(2.094f,top+.106f,-.282f,.164f,.091f,.061f,butter);
    for(int i=0;i<4;i++)f.patch(2.094f,top+.104f+.013f*i,-.25f,.154f,.003f,pine);

    // One bowl on the pass. The cook has a clear reach on either side.
    V bowl=f.at(-.45f,top,-.24f),soup=bowl+up*.091f;
    shadow(bowl+up*.001f,f.u*.123f,f.n*.112f,pine,.79f);
    m.tube(bowl,bowl+up*.014f,.052f,.053f,cobalt,20,true);
    m.tube(bowl+up*.014f,bowl+up*.064f,.053f,.101f,enamel,20,false);
    m.tube(bowl+up*.064f,bowl+up*.093f,.101f,.118f,cobalt,20,false);
    m.tube(bowl+up*.093f,bowl+up*.108f,.118f,.124f,enamel,20,false);
    m.ring(bowl+up*.108f,.121f,.006f,vermilion,20);
    insideRim(bowl+up*.108f,.118f,.111f,.017f,20,enamel,Paint(0x98521b,0,.61f));
    for(int j=0;j<9;j++){
        auto noodle=[&](int k){
            float a=2.41f*j+.52f*k;
            return soup+compass(a)*(.089f-.005f*j+.007f*std::sin(4*a))
                       +up*(.003f+.002f*std::sin(3*a));
        };
        for(int k=0;k<8;k++)m.line(noodle(k),noodle(k+1),.002f,Paint(0xf8ce70),4);
    }
    // Chashu, a soft egg, sheets of nori, bamboo shoots and cut scallions.
    for(int j=0;j<2;j++){
        V cut=soup+f.u*(.028f+.034f*j)+f.n*(.057f-.042f*j)+up*(.007f+.006f*j);
        m.tube(cut-up*.009f,cut,.042f,.041f,Paint(0x8c3e21),14,true);
        m.tube(cut,cut+up*.002f,.037f,.036f,Paint(0xd6875a),14,true);
        auto seam=[&](int i,float width){
            float a=.51f*i+j*2.37f;
            float r=.004f+.00105f*i+.0017f*std::sin(3*a)+width;
            return cut+up*.0027f+compass(a)*r;
        };
        for(int i=0;i<26;i++)m.quad(seam(i,0),seam(i,.004f),seam(i+1,.004f),seam(i+1,0),Paint(0xf1bd91));
    }
    V egg=soup-f.u*.048f+f.n*.047f+up*.005f;
    m.ball(egg,{.038f,.028f,.018f},enamel,14,6,-.66f);
    m.ball(egg+up*.015f,{.019f,.018f,.008f},Paint(0xff9e19,0,.45f),12,4);
    for(int j=-1;j<=1;j++){
        V root=soup-f.n*.055f+f.u*(.044f*j)-up*.009f;
        V stem=up*(.074f+.011f*(j+1))-f.n*.026f+f.u*(j*.016f);
        V span=f.u*.025f+f.n*(.009f*j);
        m.quad(root-span,root+span,root+stem+span,root+stem-span,Paint(0x233526,0,.39f,S::Leaf));
        for(int k=-1;k<=1;k++)m.line(root+span*(.6f*k),root+span*(.6f*k)+stem,.001f,moss,3);
    }
    for(int j=0;j<3;j++){
        V p=soup-f.u*(.04f+.009f*j)-f.n*.008f+up*.009f;
        m.line(p,p-f.u*.032f+f.n*.029f,.005f,Paint(0xefbc6d),5);
    }
    for(int j=0;j<29;j++){
        V p=soup+compass(j*2.4f)*(.008f+.0012f*j)+up*(.012f-.0003f*j);
        m.line(p-up*.004f,p,.00645f,moss,6);
        m.ring(p,.0048f,.0033f,j%3?Paint(0x73a53c):Paint(0xc2d687),6);
    }

    // Two consecutive meal stubs on the little lacquer change tray.
    f.box(.315f,top+.012f,.014f,.337f,.024f,.232f,lacquer);
    for(float s:{-1.f,1.f}){
        f.box(.315f,top+.027f,.014f+s*.109f,.333f,.018f,.009f,teak);
        f.box(.315f+s*.162f,top+.027f,.014f,.009f,.018f,.218f,teak);
        Face stub=f.offset(.315f+s*.073f,top+.027f,.014f-s*.012f);
        stub.box(0,0,0,.127f,.006f,.167f,butter);
        // Rotate a flat sign into the plane of the paper, facing the diner.
        auto first=m.v.size();
        stub.patch(0,.051f,.004f,.115f,.042f,vermilion);
        lettering(stub.offset(0,.051f,.005f),"MEAL",.091f,.026f,enamel);
        lettering(stub.offset(0,-.008f,.005f),s<0?"17":"18",.068f,.041f,ink);
        for(int j=-3;j<=3;j++)stub.patch(.016f*j,-.048f,.005f,.01f,.003f,vermilion);
        for(auto i=first;i<m.v.size();i++){
            auto& v=m.v[i];
            V localPoint=v.p-stub.base;
            v.p=stub.base+f.u*dot(localPoint,f.u)-f.n*localPoint.z+up*dot(localPoint,f.n);
            v.n=up;
        }
    }

    for(float x:{-1.513f,1.368f}){
        V p=f.at(x,2.343f,-.671f);
        m.line(p+up*.139f,p+up*.583f,.014f,ink,6);
        m.tube(p,p+up*.181f,.231f,.058f,teal,14,false);
        m.line(p-up*.012f,p+up*.014f,.232f,butter,14);
        m.ball(p-up*.019f,{.084f,.084f,.078f},light(milk,.83f),10,5);
    }
    f.box(0,2.841f,-1.414f,5.108f,.058f,.163f,amber);
    awning(f.offset(0,3.074f),8.91f,1.162f,catchMarket::madder,11,true);
    plaque(f.offset(0,3.592f,.114f),6.112f,.694f,"NIGHT NOODLES",teak,light(milk,.33f));
    for(float s:{-1.f,1.f}){
        f.box(s*3.4f,2.656f,.689f,1.688f,.066f,.067f,oak);
        for(int j=0;j<3;j++){
            float x=s*(2.814f+j*.59f);
            m.line(f.at(x,2.538f,.689f),f.at(x,2.91f,.689f),.017f,iron,5);
            Face shade=f.offset(x,2.12f,.689f);
            lantern(shade,.847f,j==1?butter:orange);
            for(int k=-5;k<=5;k++){
                if(k==0)continue;
                V rib=shade.base+up*(.038f*k);
                m.line(rib,rib+up*.004f,.147f,j==1?pine:plum,10);
            }
            shade.patch(0,.004f,.153f,.078f,.009f,ink);
            shade.slash(-.032f,-.004f,-.015f,-.023f,.153f,.009f,ink);
            shade.slash(.032f,-.004f,.015f,-.023f,.153f,.009f,ink);
            shade.patch(0,-.025f,.153f,.037f,.009f,ink);
            for(int k=-1;k<=1;k++)shade.slash(.016f*k,.014f,.016f*k+.005f,.029f,.153f,.005f,ink);
        }
        solid(f,s*3.393f,2.123f,.698f,1.513f,.621f,.38f);
    }
    // A sun-faded gym handbill pinned over an older print on Oki's wall.
    Face flyer=f.offset(4.132f,1.237f,.023f);
    flyer.patch(-.038f,-.058f,-.01f,.772f,1.028f,tint(plum,.76f));
    flyer.blend(0,0,0,.784f,1.037f,tint(butter,.66f),butter);
    flyer.patch(0,.03f,.004f,.699f,.535f,ink);
    tide(flyer.offset(0,.03f,.01f),.222f,orange);
    lettering(flyer.offset(0,.396f,.005f),"TIDEWAY GYM",.67f,.096f,ink,1.36f,.055f);
    lettering(flyer.offset(0,-.33f,.005f),"BOXING",.588f,.118f,lacquer,1.56f,.095f);
    lettering(flyer.offset(0,-.45f,.005f),"YOKOHAMA",.396f,.042f,ink);
    for(float s:{-1.f,1.f}){
        flyer.disc(s*.343f,.475f,.009f,.014f,iron,8);
        flyer.slash(s*.359f,.45f,s*.28f,.541f,.012f,.045f,tint(butter,.78f));
    }
    for(int j=0;j<6;j++){
        float x=.051f+.05f*j;
        m.tri(flyer.at(x,-.523f,.014f),flyer.at(x+.031f,-.523f,.014f),
              flyer.at(x+.04f,-.486f-.012f*(j%3),.014f),tint(plum,.76f));
    }
    Face pavement=f.offset(-4.247f,0,1.118f);
    pavement.box(0,.503f,0,.621f,1.003f,.27f,oak);
    pavement.patch(0,.534f,.139f,.54f,.861f,ink);
    lettering(pavement.offset(0,.851f,.143f),"RAMEN",.397f,.094f,butter,1.26f);
    pavement.patch(0,.761f,.145f,.433f,.012f,vermilion);
    for(int i=0;i<6;i++)menuLine(pavement.offset(0,.692f-i*.093f,.145f),i,.527f,i<3?enamel:butter);
    lettering(pavement.offset(0,.16f,.145f),"YEN",.136f,.043f,gold);
    solid(pavement,0,.502f,0,.64f,1.01f,.33f);
    lamp(f.at(.12f,2.397f,-.267f),rgb(0xffa75f),7.027f,dusk?4.356f:1.646f);
}

void Builder::store(){
    Face f=front(Place::Store);
    shell(f,17.224f,4.11f,7.249f,tint(white,.837f).as(S::Tile),1);
    shopGlass(f.offset(0,.122f),15.725f,2.684f,14,zinc,true);
    shopGlass(f.offset(0,0,.091f),2.643f,2.872f,2,pewter,false);
    for(float s:{-1.f,1.f}){
        f.box(s*.122f,1.172f,.281f,.053f,.571f,.071f,white);
        f.patch(s*.668f,1.164f,.268f,1.154f,.094f,teal);
        f.patch(s*.668f,1.073f,.269f,1.154f,.061f,orange);
        f.box(s*7.979f,1.509f,.177f,.221f,3.017f,.537f,silver);
    }
    f.box(0,3.451f,.428f,17.526f,1.021f,1.137f,light(milk,.173f));
    f.patch(0,3.881f,1.019f,17.497f,.121f,teal);
    f.patch(0,3.096f,1.02f,17.491f,.097f,orange);
    lettering(f.offset(0,3.486f,1.032f),"CORNER MARKET",6.274f,.466f,teal,1.314f);
    lettering(f.offset(-6.416f,3.466f,1.03f),"24 H",1.422f,.453f,plum,1.287f);
    solid(f,0,3.451f,.428f,17.526f,1.021f,1.137f);
    machine(f.offset(5.91f,0,.573f),red);
    bicycle(f.offset(-5.043f,0,.713f),rust);
    lamp(f.at(0,2.71f,1.13f),rgb(0xfff4d6),7.4f,dusk?3.76f:1.17f);
}

void Builder::crates(Face f,int stack,bool catchOfDay){
    constexpr Paint marine{0x326889,0,.34f,S::Rubber};
    float w=.754f;
    for(int j=0;j<stack;j++){
        Face base=f.offset(0,j*.273f);
        Paint p=catchOfDay && j+1==stack?white:(j%2?teal:marine);
        base.box(0,.125f,0,w,.245f,.487f,p);
        base.box(0,.252f,0,w+.041f,.043f,.531f,tint(p,1.13f));
        base.patch(0,.161f,.246f,.208f,.071f,tint(p,.38f));
        for(int k=-2;k<=2;k++)base.patch(k*.142f,.07f,.246f,.089f,.043f,tint(p,.7f));
        if(j==0)continue;
        for(float s:{-1.f,1.f})base.patch(s*.329f,.103f,.248f,.042f,.181f,tint(p,1.15f));
    }
    if(catchOfDay)catchMarket::iced(f.offset(0,stack*.273f));
    solid(f,0,stack*.137f,0,.798f,stack*.275f+(catchOfDay?.211f:0.f),.544f);
}

void Builder::cart(Face f,Paint body){
    f.box(0,.207f,0,1.461f,.109f,.721f,body);
    for(float s:{-1.f,1.f})for(float end:{-1.f,1.f}){
        V c=f.at(s*.561f,.083f,end*.252f);
        m.tube(c-f.n*.038f,c+f.n*.039f,.087f,.086f,rubber,7,true);
        f.box(s*.561f,.151f,end*.252f,.073f,.114f,.098f,zinc);
    }
    for(float s:{-1.f,1.f}){
        m.line(f.at(.68f,.26f,.321f*s),f.at(.746f,1.087f,.321f*s),.024f,silver,5);
    }
    m.line(f.at(.746f,1.087f,-.321f),f.at(.746f,1.087f,.321f),.037f,iron,6);
    crates(f.offset(-.225f,.27f),2,false);
    solid(f,0,.543f,0,1.59f,1.114f,.744f);
}

void Builder::market(){
    auto shed=[&](Face f,float width,float depth,int bays,bool fish){
        float h=4.079f;
        Paint zincWall=fish?tint(zinc,.938f):tint(pewter,1.133f);
        // Open-sided market hall, with a sloped roof and deep work bays.
        f.box(0,h*.5f,-depth+.088f,width,h,.171f,zincWall);
        f.box(0,1.683f,-depth*.5f-.862f,width-.11f,3.366f,depth-1.755f,tint(basalt,.772f));
        solid(f,0,1.732f,-depth*.5f-.848f,width,3.464f,depth-1.691f);
        Face rear(m,f.at(0,0,-depth),-f.n);
        service(rear,width,h);
        for(float s:{-1.f,1.f}){
            f.box(s*width*.5f,1.997f,-depth*.5f,.129f,3.99f,depth,zincWall);
            solid(f,s*width*.5f,2.023f,-depth*.5f,.195f,4.046f,depth);
            Face side(m,f.at(s*width*.5f,0,-depth*.5f)+f.u*(s*.078f),f.u*s);
            if(depth>5.1f)shutter(side.offset(0,0,.029f),depth*.532f,2.678f,zinc);
            side.patch(0,3.516f,.087f,depth*.846f,.376f,darkGlass);
            for(int j=-4;j<=4;j++)side.patch(.101f*depth*j,3.513f,.096f,.071f,.39f,pewter);
        }
        roof(f.offset(0,h),width,depth,width*.153f,zincWall);
        float step=width/bays;
        for(int j=0;j<=bays;j++){
            float x=-width*.5f+j*step;
            f.box(x,h*.5f,-.096f,.137f,h,.172f,iron);
            f.box(x,.197f,-.096f,.318f,.374f,.316f,stone);
            solid(f,x,h*.5f,-.096f,.306f,h,.341f);
            beam(m,f.at(x,3.006f,-.722f),f.at(x,4.024f,-.117f),.093f,.082f,iron);
            beam(m,f.at(x,4.024f,-.117f),f.at(x,3.006f,.637f),.07f,.089f,iron);
            if(j==bays)continue;
            Face bay=f.offset(x+step*.5f,0);
            bay.patch(0,1.808f,-1.732f,step-.17f,2.841f,tint(oak,.55f));
            bay.box(0,1.51f,-1.564f,step-.157f,.071f,.436f,teak);
            for(int k=-3;k<=3;k++){
                Paint jar=k%2?butter:teal;
                V p=bay.at(.355f*k,1.56f,-1.519f);
                m.tube(p,p+up*(.147f+.087f*(k%2)),.112f,.093f,jar,6,true);
            }
            bay.box(0,.426f,-.279f,step-.34f,.821f,1.058f,fish?white:oak);
            bay.box(0,.868f,-.279f,step-.278f,.073f,1.122f,fish?zinc:pine);
            solid(bay,0,.608f,-.219f,step-.328f,1.224f,1.036f);
            int samples=std::min(4,int(step/.891f));
            for(int k=0;k<samples;k++){
                Face crate=bay.offset(.837f*(k-(samples-1)*.5f),.908f,-.162f);
                crates(crate,1,fish);
            }
            awning(bay.offset(0,3.519f),step-.071f,1.025f,fish?orange:indigo,5,fish);
            bay.box(0,3.148f,-.879f,1.936f,.079f,.192f,milk);
            enamelLamp(bay.offset(.672f,3.302f,-.437f),.941f);
            bay.patch(0,2.152f,-1.694f,.962f,.421f,butter);
            lettering(bay.offset(0,2.152f,-1.679f),fish?"FRESH":"TEA",.728f,.177f,teak);
        }
        f.box(0,3.938f,.022f,width,.241f,.192f,rust);
        for(int j=0;j<int(width*7);j++){
            float x=rng.real(-width*.46f,width*.46f);
            float height=rng.real(.096f,.426f);
            if(std::abs(x)<width*.328f)continue;
            f.patch(x,4.134f+height*.5f,.016f,rng.real(.02f,.108f),height,tint(rust,rng.real(.72f,.93f)));
        }
        // A hand-painted fish and a brass sun, visible above the cloth.
        auto board=f.offset(0,4.638f,.206f);
        board.box(0,0,0,4.266f,1.124f,.119f,tint(butter,.92f));
        if(fish){
            m.ball(board.at(-1.383f,.013f,.087f),{.061f,.453f,.174f},teal,9,4);
            m.tri(board.at(-1.104f,.018f,.091f),board.at(-.699f,-.235f,.092f),board.at(-.699f,.246f,.092f),teal);
            board.disc(-1.644f,.049f,.147f,.049f,butter,8);
            lettering(board.offset(.583f,.017f,.071f),"FISH MARKET",2.412f,.427f,teal,1.127f);
        }else{
            board.disc(-1.531f,0,.071f,.347f,plum,14);
            lettering(board.offset(.482f,.017f,.079f),"TEA HOUSE",2.681f,.411f,teak,1.064f);
        }
        lamp(f.at(.62f,2.854f,.254f),rgb(fish?0xffcf8a:0xffe4b9),7.36f,dusk?4.047f:1.761f);
    };
    Face left(m,{-22.197f,16.569f},east);
    Face rightBank(m,{-13.741f,14.238f},west);
    shed(left,10.914f,12.04f,3,true);
    shed(rightBank,15.512f,8.076f,4,false);
    crates(left.offset(-3.869f,0,1.032f),3,true);
    crates(left.offset(-2.923f,0,1.108f),2,false);
    crates(left.offset(-3.764f,0,1.757f),1,true);
    crates(left.offset(3.368f,0,.94f),2,false);
    cart(left.offset(2.968f,0,1.998f),zinc);
    cart(rightBank.offset(5.799f,0,1.044f),teal);
    bicycle(rightBank.offset(1.918f,0,1.184f),ink);
    pot(rightBank.at(-6.54f,0,.593f),1.083f,0);
    // Hoses loop over a rusted hook and pool on the paving near the wash bay.
    Face end=left.offset(-4.918f,1.392f,.216f);
    m.line(end.base,end.base+east*.344f,.034f,rust,5);
    for(int j=0;j<5;j++)m.ring(end.at(0,-.251f,.075f+j*.036f),.268f,.033f,teal,16,east);
    cable(m,end.at(.21f,-.342f,.238f),end.at(.49f,-1.34f,.581f),.166f,.019f,teal);
    m.ring(end.at(.217f,-1.358f,.721f),.349f,.039f,teal,18);
    truck({m,{-15.953f,34.684f},west},tint(white,.871f),false);
}

void Builder::crossingTower(){
    // A curved corner carries the evening sky in successive panes above the
    // central crossing. The short shopfronts around it stay in separate lots.
    V center{10.411f,11.027f};
    float radius=4.829f,ridge=23.496f;
    constexpr int curve=10;
    auto glassBay=[&](Face f,float width,int key){
        for(int floor=0;floor<7;floor++){
            float z=3.348f*floor;
            Paint reflection=pane(key*7+floor,key%4==1&&floor<2);
            Paint horizonTint=dusk?Paint(0xb26c56,.161f,.746f,S::Glass):Paint(0x86a1ad,.13f,.77f,S::Glass);
            if((key+floor)%4==0)horizonTint=tint(horizonTint,.83f);
            f.blend(0,z+1.612f,0,width+.006f,3.348f,tint(reflection,.59f),horizonTint);
            f.patch(0,z+2.666f,.015f,width+.01f,.087f,iron);
            f.patch(0,z+.165f,.017f,width+.01f,.301f,iron);
            if(key%3!=2){
                f.patch(0,z+2.369f,.024f,width*.717f,.048f,light(milk,.224f));
                for(int j=-1;j<=1;j++){
                    f.patch(j*width*.246f,z+.794f,.023f,width*.14f,.343f,tint(iron,.76f));
                }
            }
        }
        f.box(-width*.5f,ridge*.5f,.041f,.082f,ridge,.112f,zinc);
        f.box(0,3.39f,.071f,width+.061f,.144f,.217f,pewter);
        f.box(0,ridge,.067f,width+.056f,.39f,.216f,zinc);
    };
    for(int j=0;j<curve;j++){
        V d=compass(pi+(.5f+j)*pi*.5f/curve);
        Face f(m,center+d*(radius*std::cos(pi*.25f/curve)),d);
        glassBay(f,2*radius*std::sin(pi*.25f/curve),j);
        V a=center+compass(pi+j*pi*.5f/curve)*radius;
        V b=center+compass(pi+(j+1)*pi*.5f/curve)*radius;
        m.tri(center+up*ridge,a+up*ridge,b+up*ridge,pewter);
        float dx=b.x-a.x;
        solid({(a.x+b.x)*.5f,(center.y+b.y)*.5f,ridge*.5f},{dx+.087f,center.y-b.y+.22f,ridge});
    }
    V sw=center-east*radius;
    float side=10.819f,frontage=4.924f;
    for(int j=0;j<8;j++){
        Face f(m,sw+north*((j+.5f)*side/8),west);
        glassBay(f,side/8,11+j);
    }
    for(int j=0;j<4;j++){
        Face f(m,center+south*radius+east*((j+.5f)*frontage/4),south);
        glassBay(f,frontage/4,j+19);
    }
    V northSide=center+north*side-east*((radius-frontage)*.5f);
    V rightSide=center+east*frontage+north*((side-radius)*.5f);
    Face rear(m,northSide,north),sideWall(m,rightSide,east);
    for(auto wall:{rear,sideWall}){
        float span=wall.n.x==0?radius+frontage:radius+side;
        wall.blend(0,ridge*.5f,0,span,ridge,basalt,stone);
        windows(wall,span,ridge,7,31);
        service(wall,span,ridge);
    }
    V a=center+V{(frontage-radius)*.5f,side*.5f};
    V b=center+V{frontage*.5f,-radius*.5f};
    solid(a+up*(ridge*.5f),{radius+frontage+.24f,side+.208f,ridge});
    solid(b+up*(ridge*.5f),{frontage+.221f,radius+.219f,ridge});
    panel(m,a+up*ridge,east*((radius+frontage)*.5f),north*(side*.5f),pewter);
    panel(m,b+up*ridge,east*(frontage*.5f),north*(radius*.5f),pewter);
    m.box(a+up*(ridge+1.058f),{7.91f,8.75f,2.161f},tint(zinc,.88f));
    Face lobby(m,center+east*(frontage*.5f)+south*(radius+.173f),south);
    shopGlass(lobby,3.102f,2.763f,3,iron,false);
    canopy(lobby.offset(0,3.225f),4.51f,.97f,zinc,.08f);
    lamp(lobby.at(0,2.611f,.781f),rgb(0xffdc9e),6.417f,dusk?3.279f:.872f);
}

void Builder::neighborhood(){
    gym();
    market();
    garage();
    highline();
    arena();
    station();
    repair();
    baths();
    noodles();
    store();
    crossingTower();

    struct Shop {
        float x,y,width,depth;
        int levels,style;
        const char* sign;
    };
    constexpr Shop southFronts[]={
        {-68.373f,6.832f,5.116f,14.879f,4,11,"PRINT"},
        {20.559f,6.266f,7.423f,6.666f,2,7,"FLOWERS"},
        {30.418f,6.244f,7.592f,6.652f,3,13,"BAY CAFE"},
        {68.343f,6.507f,4.692f,15.011f,2,8,"TOOLS"},
        {-61.761f,31.081f,15.938f,9.837f,3,4,"PIER HALL"},
        {-48.763f,31.793f,7.992f,9.087f,2,1,"COFFEE"},
        {-29.12f,31.228f,11.484f,9.826f,2,6,"WHOLESALE"},
        {-9.566f,31.196f,8.086f,9.721f,2,8,"ICE"},
        {29.274f,30.982f,10.288f,9.827f,3,4,"CUSTOMS"}
    };
    constexpr Shop northFronts[]={
        {-68.481f,-6.57f,5.441f,15.24f,2,9,"BREAD"},
        {-46.612f,-6.55f,4.212f,14.191f,3,1,"FLATS"},
        {-31.382f,-6.521f,6.669f,15.487f,3,catchMarket::fishShop,"FRESH FISH"},
        {22.336f,-6.418f,9.218f,15.487f,4,0,"BOOKS"},
        {31.729f,-6.638f,5.862f,15.014f,3,6,"BIKES"},
        {50.228f,-6.679f,10.118f,15.341f,2,4,"HARBOR INN"},
        {64.671f,-6.448f,11.421f,15.454f,3,2,"MARINE SUPPLY"},
        {-62.118f,-31.212f,15.97f,11.565f,3,10,""},
        {-48.758f,-31.687f,7.763f,10.597f,4,1,"STUDIOS"},
        {-28.546f,-31.413f,12.187f,11.101f,4,3,"TAILOR"},
        {-12.267f,-31.827f,13.957f,10.379f,3,8,"COURIER"},
        {51.683f,-31.32f,13.571f,10.999f,5,3,"BAYSIDE HOTEL"},
        {65.898f,-31.817f,9.12f,10.793f,2,5,"BAKERY"}
    };
    for(auto lot:southFronts){
        rowShop({m,{lot.x,lot.y},south},lot.width,lot.depth,lot.levels,lot.style,lot.sign);
    }
    for(auto lot:northFronts){
        rowShop({m,{lot.x,lot.y},north},lot.width,lot.depth,lot.levels,lot.style,lot.sign);
    }
}

void Builder::bench(Face f,float w){
    for(float s:{-1.f,1.f}){
        float x=s*(w*.5f-.216f);
        f.box(x,.216f,0,.078f,.426f,.481f,iron);
        f.box(x,.396f,0,.123f,.053f,.593f,zinc);
        m.line(f.at(x,.271f,-.211f),f.at(x,.932f,-.284f),.04f,iron,5);
    }
    for(int i=0;i<4;i++)f.box(0,.461f,(i-1.5f)*.138f,w,.074f,.123f,tint(pine,.837f+i*.063f));
    for(int i=0;i<3;i++)f.box(0,.62f+i*.139f,-.194f-i*.018f,w,.124f,.048f,tint(pine,.904f+i*.049f));
    solid(f,0,.47f,0,w,.94f,.619f);
    shadow(f.at(0,.0023f),f.u*(w*.593f),f.n*.532f,stone,.756f);
}

void Builder::bicycle(Face f,Paint body){
    auto a=f.at(-.561f,.337f),b=f.at(.561f,.337f),chain=f.at(-.097f,.304f);
    auto saddle=f.at(-.247f,.856f),fork=f.at(.388f,.788f);
    for(V c:{a,b}){
        for(float s:{-1.f,1.f}){
            m.ring(c+f.n*(s*.016f),.313f,.045f,rubber,22,f.n*s);
            m.ring(c+f.n*(s*.013f),.289f,.017f,silver,18,f.n*s);
        }
        for(int j=0;j<7;j++){
            V axis=(f.u*std::cos(j*pi/7)+up*std::sin(j*pi/7))*.284f;
            panel(m,c,axis,unit(cross(f.n,axis))*.0037f,pewter);
        }
        m.tube(c-f.n*.061f,c+f.n*.063f,.038f,.038f,iron,8,true);
    }
    for(auto edge:std::array<std::pair<V,V>,6>{{
        {saddle,chain},{saddle,a},{a,chain},{chain,fork},{saddle,fork},{fork,b}
    }}){
        m.line(edge.first,edge.second,.019f,body,5);
    }
    m.ring(chain+f.n*.056f,.108f,.023f,pewter,12,f.n);
    m.line(chain+up*.094f+f.n*.057f,a+up*.047f+f.n*.057f,.008f,iron,3);
    m.line(chain-up*.094f+f.n*.057f,a-up*.047f+f.n*.057f,.008f,iron,3);
    m.line(chain,saddle+up*.113f,.02f,silver,5);
    f.box(-.245f,.942f,0,.251f,.068f,.157f,rubber);
    m.line(fork,f.at(.361f,1.096f),.023f,silver,5);
    m.line(f.at(.361f,1.096f,-.281f),f.at(.361f,1.096f,.281f),.019f,silver,5);
    for(float s:{-1.f,1.f}){
        m.line(f.at(.359f,1.096f,s*.283f),f.at(.266f,1.084f,s*.283f),.026f,rubber,5);
        m.line(chain,f.at(.076f,0,s*.216f),.012f,iron,4);
    }
    f.box(.607f,.81f,0,.328f,.033f,.393f,iron);
    for(float sign:{-1.f,1.f}){
        for(int k=0;k<4;k++)f.box(.609f,.862f+.053f*k,sign*.189f,.327f,.009f,.014f,iron);
        for(int k=-2;k<=2;k++)f.box(.609f+.077f*k,.921f,sign*.191f,.012f,.234f,.014f,pewter);
    }
    solid(f,0,.554f,0,1.78f,1.126f,.43f);
    shadow(f.at(0,.0026f),f.u*1.009f,f.n*.317f,stone,.65f);
}

void Builder::truck(Face f,Paint body,bool van){
    // Compact forward-control delivery vehicle. The loading bed is low enough
    // for a full crate to be visible to a pedestrian at the side.
    float rear=-.701f;
    f.box(0,.378f,0,3.384f,.191f,1.272f,iron);
    f.box(1.049f,.717f,0,1.299f,.681f,1.449f,body);
    f.box(1.033f,1.727f,0,1.183f,.108f,1.467f,body);
    f.box(.453f,1.358f,0,.121f,.79f,1.446f,tint(body,.968f));
    f.box(1.144f,1.328f,0,.777f,.626f,1.276f,ink);
    for(float side:{-1.f,1.f}){
        V bottom=f.at(1.683f,1.029f,side*.691f),top=f.at(1.573f,1.691f,side*.69f);
        V a=f.at(.509f,1.042f,side*.682f),b=f.at(.509f,1.686f,side*.682f);
        if(side>0)m.quad(a,bottom,top,b,glass);
        else m.quad(b,top,bottom,a,glass);
        m.line(top,bottom,.044f,body,5);
        m.line(f.at(1.303f,1.039f,side*.684f),f.at(1.302f,1.683f,side*.684f),.024f,iron,5);
        m.line(f.at(1.593f,1.079f,side*.677f),f.at(1.623f,1.221f,side*.88f),.022f,iron,4);
        f.box(1.611f,1.238f,side*.881f,.089f,.183f,.17f,iron);
        f.box(.733f,.954f,side*.732f,.174f,.044f,.033f,iron);
        f.box(.58f,.651f,side*.732f,.013f,.637f,.021f,pewter);
        for(float wheel:{-1.046f,1.142f}){
            V c=f.at(wheel,.276f,side*.661f);
            m.tube(c-f.n*(side*.088f),c+f.n*(side*.086f),.273f,.273f,rubber,12,true);
            Face hub(m,c+f.n*(side*.092f),f.n*side);
            hub.disc(0,0,0,.161f,zinc,12);
            hub.disc(0,0,.003f,.078f,iron,8);
            for(int j=0;j<5;j++){
                V pos=compass(j*tau*.2f);
                hub.disc(pos.x*.102f,pos.y*.102f,.005f,.018f,ink,5);
            }
        }
    }
    Face cab(m,f.at(1.707f,0),f.u),tail(m,f.at(-1.706f,0),-f.u);
    auto a=cab.at(-.67f,1.029f,-.023f),b=cab.at(.67f,1.029f,-.023f);
    auto c=cab.at(.67f,1.682f,-.134f),d=cab.at(-.67f,1.682f,-.134f);
    m.quad(a,b,c,d,glass);
    cab.box(0,.441f,.034f,1.471f,.154f,.128f,pewter);
    cab.patch(0,.784f,.003f,.733f,.203f,iron);
    for(int j=0;j<3;j++)cab.patch(0,.713f+j*.063f,.004f,.712f,.026f,zinc);
    for(float s:{-1.f,1.f}){
        cab.box(.514f*s,.837f,.015f,.272f,.158f,.067f,tint(milk,.693f));
        cab.patch(.519f*s,.728f,.052f,.274f,.046f,orange);
        m.line(cab.at(.254f*s-.24f,1.074f,-.018f),cab.at(.254f*s+.22f,1.161f,-.032f),.011f,iron,4);
        tail.box(.518f*s,.496f,.027f,.258f,.121f,.092f,red);
    }
    tail.box(0,.397f,0,1.474f,.126f,.136f,pewter);
    for(auto side:{cab,tail}){
        side.box(0,.589f,.051f,.416f,.177f,.036f,gold);
        lettering(side.offset(0,.583f,.073f),"36 12",.29f,.091f,ink,.936f);
    }
    if(van){
        f.box(rear,1.164f,0,2.014f,1.395f,1.451f,body);
        for(float sign:{-1.f,1.f}){
            Face flank(m,f.at(rear,0,sign*.729f),f.n*sign);
            flank.patch(0,1.356f,.004f,1.817f,.623f,tint(body,.881f));
            flank.patch(0,1.064f,.009f,1.871f,.114f,teal);
            lettering(flank.offset(.011f,1.429f,.011f),"HARBOR",1.426f,.244f,teal,1.152f,.061f);
            tail.patch(.342f*sign,1.232f,.072f,.574f,.66f,darkGlass);
        }
        tail.patch(0,1.164f,.076f,.024f,1.268f,iron);
    }else{
        f.box(rear,.577f,0,2.011f,.156f,1.446f,body);
        for(float s:{-1.f,1.f}){
            f.box(rear,.811f,.69f*s,2.037f,.348f,.078f,body);
            f.box(rear,.881f,.737f*s,1.931f,.076f,.039f,zinc);
            for(int j=-1;j<=1;j++)f.box(rear+.734f*j,.674f,.734f*s,.14f,.094f,.038f,pewter);
            f.box(rear+s*.978f,.811f,0,.071f,.352f,1.381f,body);
        }
        crates(f.offset(-.336f,.672f,.291f),2,false);
        crates(f.offset(-1.199f,.672f,-.317f),3,false);
    }
    solid(f,0,.93f,0,3.638f,1.86f,1.568f);
    shadow(f.at(0,.0037f),f.u*2.284f,f.n*1.013f,road,.79f);
}

void Builder::machine(Face f,Paint p){
    f.box(0,.946f,0,1.289f,1.87f,.703f,p);
    f.box(0,.054f,0,1.334f,.091f,.788f,iron);
    f.box(0,1.31f,.365f,1.138f,.977f,.058f,iron);
    f.patch(0,1.327f,.397f,1.059f,.883f,light(pearl,.246f));
    Paint flavors[]={teal,red,indigo,orange,white,plum};
    for(int j=0;j<3;j++)for(int k=0;k<8;k++){
        float x=(k-3.5f)*.129f,z=1.073f+j*.286f;
        Paint can=flavors[(j*5+k*3+k/2)%6];
        f.box(x,z,.413f,.089f,.173f,.041f,can);
        f.patch(x,z+.04f,.437f,.076f,.023f,butter);
        f.patch(x,z+.095f,.442f,.051f,.017f,zinc);
        f.patch(x,z-.107f,.443f,.113f,.029f,teal);
        f.disc(x,z-.113f,.446f,.012f,milk,6);
    }
    f.patch(.339f,.689f,.357f,.401f,.276f,iron);
    f.patch(.328f,.748f,.361f,.237f,.063f,lit(0x8ae599,.441f));
    f.disc(.347f,.631f,.363f,.052f,zinc,9);
    f.patch(0,.278f,.361f,.913f,.237f,ink);
    f.box(0,.394f,.386f,.936f,.039f,.077f,pewter);
    lettering(f.offset(-.259f,.688f,.367f),"COLD",.42f,.152f,white,1.183f,.104f);
    solid(f,0,.941f,.027f,1.332f,1.881f,.821f);
    shadow(f.at(0,.0041f),f.u*1.038f,f.n*.742f,stone,.574f);
}

void Builder::pot(V p,float scale,int variety){
    V q=p+up*(.453f*scale);
    float r=.27f*scale;
    Paint glaze=variety==0?teal:variety==1?rust:stone;
    m.tube(p,q,r*.72f,r,glaze,8,true);
    m.tube(q-up*.064f,q+up*.012f,r*1.103f,r*1.103f,tint(glaze,.816f),8,true);
    m.tube(q+up*.012f,q+up*.019f,r*.94f,r*.959f,teak,8,true);
    for(int j=0;j<18;j++){
        V dir=compass(j*2.4f);
        float size=rng.real(.68f,1.27f);
        V pivot=q+dir*(r*size*.81f)+up*(r*rng.real(.71f,1.491f));
        V end=pivot+dir*(r*.596f)+up*(r*rng.real(-.68f,.659f));
        V side=cross(up,dir)*(r*rng.real(.151f,.39f));
        Paint leaf=tint(moss,rng.real(.791f,1.486f));
        m.tri(q,pivot+side,end,leaf);
        m.tri(q,end,pivot-side,tint(leaf,.81f));
        if(j%4==0 && variety==2){
            m.ball(end,{.041f,.051f,.046f},j%8?orange:plum,5,3);
        }
    }
    solid(p+up*(.427f*scale),{r*2.136f,r*2.136f,.96f*scale});
    shadow(p+up*.0035f,east*(r*1.679f),north*(r*1.679f),stone,.65f);
}

#include "Maples.inl"
void Builder::tree(V p,float scale,int variety){
    // Forking trunks and layered, torn silhouettes. Broad underside masses
    // carry cool colour; the small upper planes catch the afternoon sun.
    Paint bark={0x5c4534,0,.16f,S::Wood};
    Paint canopyColor=variety==0?Paint(0xc56f2d,0,.15f,S::Leaf):
                      variety==1?Paint(0x8b9549,0,.18f,S::Leaf):Paint(0xb04724,0,.17f,S::Leaf);
    const bool close=p.x<0&&p.x>-36&&std::abs(p.y)<7;
    const bool cutLeaves=foliage&&close;
    Rand crownDice{0x91ae71u+uint32_t((p.x+100.f)*1037.f)};
    if(cutLeaves)maples::underTree(m,p,variety,crownDice);
    float lift=std::max(.24f,2.652f-2.08f*scale);
    V elbow=p+V{.092f,-.186f,2.08f}*scale+up*lift;
    V crown=p+V{-.184f,.269f,4.269f}*scale+up*lift;
    m.tube(p,elbow,.191f*scale,.142f*scale,bark,8,false);
    m.tube(elbow,crown,.146f*scale,.066f*scale,bark,7,false);
    if(cutLeaves&&variety==2)maples::stallCanopy(m,elbow,crownDice);
    for(int j=0;j<10;j++){
        V dir=compass(j*2.395f+.281f*variety);
        V start=mix(elbow,crown,j*.081f);
        V bend=start+(dir*.771f+up*rng.real(.471f,1.079f))*scale;
        V end=bend+(dir*rng.real(.318f,.925f)+up*rng.real(.367f,1.238f))*scale;
        m.tube(start,bend,.078f*scale,.053f*scale,bark,5,false);
        m.tube(bend,end,.055f*scale,.019f*scale,bark,5,false);
        V side=cross(up,dir);
        for(float sign:{-1.f,1.f}){
            V branch=mix(bend,end,.612f)+side*(.601f*sign*scale)+up*(.426f*scale);
            m.tube(bend,branch,.041f*scale,.012f*scale,bark,4,false);
            V root=branch+up*.219f*scale;
            float radius=scale*rng.real(.561f,1.043f);
            if(cutLeaves)maples::spray(m,branch,dir+side*sign,root,radius,variety,crownDice);
            Paint low=tint(canopyColor,rng.real(.409f,.837f));
            V top=root+up*(radius*.641f);
            V underside=root-up*(radius*.414f);
            V a=root+east*radius;
            for(int k=1;k<=8;k++){
                V d=compass(k*tau/8);
                float extension=rng.real(.71f,1.061f);
                V b=k==8?root+east*radius:root+(d*extension+up*rng.real(-.167f,.27f))*radius;
                Paint color=tint(canopyColor,rng.real(.786f,1.225f));
                if(!cutLeaves) {
                    if(close)catchMarket::leafMass(m,root,underside,top,a,b,low,color);
                    else {m.tri(underside,b,a,low);m.tri(top,a,b,color);}
                }
                for(int l=0;l<3;l++){
                    V leaf=mix(a,b,rng.real(.023f,.943f))+up*(radius*rng.real(-.122f,.243f));
                    V u=unit(a-b)*(radius*rng.real(.097f,.287f));
                    V v=(d*rng.real(.116f,.401f)+up*rng.real(-.378f,.141f))*radius;
                    auto dye=tint(color,rng.real(.676f,1.199f));
                    if(cutLeaves)continue;
                    if(close)catchMarket::sprig(m,root,a,b,leaf,u,v,l,dye);
                    else m.tri(leaf-u,leaf+u,leaf+v,dye);
                }
                a=b;
            }
        }
    }
    m.box(p+up*.006f,{1.058f,1.063f,.019f},basalt);
    for(int j=-3;j<=3;j++)m.box(p+V{j*.146f,0,.019f},{.067f,.993f,.008f},iron);
    solid(p+up*1.426f,{.658f,.689f,2.852f});
    shadow(p+up*.0031f,east*.975f,north*.752f,stone,.769f);
    for(int j=0;j<56;j++){
        V tip=p+compass(rng.real(0,tau))*rng.real(.556f,2.581f)+up*rng.real(.0049f,.009f);
        V u=compass(rng.real(0,tau))*.05f;
        V v=cross(up,u)*.537f;
        m.tri(tip-u,tip+u,tip+v,tint(canopyColor,rng.real(.617f,1.041f)));
    }
}

void Builder::props(){
    machine({m,{-7.103f,-7.049f},north},red);
    machine({m,{-43.629f,-10.943f},east},teal);
    machine({m,{3.882f,-42.963f},north},tint(white,.82f));
    machine({m,{32.789f,-42.86f},north},red);
    machine({m,{45.392f,21.588f},north},teal);
    bench({m,{-24.496f,49.779f},north},2.381f);
    bench({m,{14.493f,47.969f},north},2.513f);
    bench({m,{19.492f,47.969f},north},2.513f);
    bench({m,{14.411f,31.592f},south},2.187f);
    bench({m,{26.322f,-36.966f},west},2.185f);
    bench({m,{-39.262f,48.65f},north},2.14f);
    bicycle({m,{28.941f,-40.722f},west},red);
    bicycle({m,{29.824f,-40.667f},west},teal);
    bicycle({m,{-61.898f,-23.481f},south},iron);
    bicycle({m,{10.491f,29.848f},south},pewter);
    truck({m,{-63.574f,-3.689f},north},white,false);
    truck({m,{64.772f,-4.481f},south},teal,false);
    truck({m,{-48.116f,21.653f},north},tint(silver,.761f),true);
    truck({m,{33.119f,-22.978f},south},tint(white,.91f),true);
    truck({m,{-28.719f,30.084f},south},iron,true);
    truck({m,{54.571f,-30.018f},south},white,true);
    cart({m,{47.903f,-5.515f},north},red);
    cart({m,{19.897f,12.773f},north},teal);
    for(int i=0;i<5;i++){
        crates({m,{66.797f,8.036f+i*.953f},east},1+i%3,false);
    }
    tree({-5.369f,-6.462f},.996f,0);
    tree({-21.639f,5.592f},.887f,2);
    tree({-34.881f,4.883f},.97f,1);
    tree({4.327f,7.119f},1.157f,1);
    tree({4.514f,-16.202f},.891f,0);
    tree({-43.703f,15.129f},1.037f,1);
    tree({-45.031f,-25.014f},.741f,2);
    tree({-50.183f,-30.428f},.943f,0);
    tree({10.306f,-32.661f},1.028f,1);
    tree({25.587f,-33.297f},1.143f,0);
    tree({6.433f,31.7f},1.217f,1);
    tree({17.981f,32.388f},.963f,2);
    tree({20.011f,39.464f},1.213f,0);
    tree({-34.103f,43.771f},1.043f,0);
    tree({-56.01f,46.093f},1.148f,1);
    tree({32.16f,-30.573f},.831f,2);
    for(int j=0;j<6;j++){
        pot({19.559f+j*.583f,5.514f},.71f+.061f*(j%3),j%3);
        pot({-2.97f,-17.429f+j*.562f},.613f+.077f*(j%2),j%3);
    }
    pot({-30.579f,-5.399f},.694f,2);
    pot({-31.212f,-5.43f},.763f,0);
    pot({-43.905f,6.483f},.883f,1);
}

void Builder::utilityPole(V p,V side,bool heavy){
    float h=heavy?8.387f:7.16f;
    m.tube(p,p+up*h,.133f,.078f,stone,7,true);
    solid(p+up*(h*.5f),{.287f,.287f,h});
    for(float z:{.311f,.563f,1.267f,4.606f,h-.398f}){
        m.tube(p+up*z,p+up*(z+.091f),z<2?.143f:.121f,z<2?.141f:.119f,z<1?gold:iron,6,false);
    }
    V along=cross(up,side);
    for(int j=0;j<(heavy?2:1);j++){
        V tip=p+up*(h-.511f-j*1.082f);
        beam(m,tip-side*.892f,tip+side*.892f,.086f,.109f,iron);
        for(float sign:{-1.f,1.f}){
            V insulator=tip+side*(sign*.782f);
            m.tube(insulator,insulator+up*.198f,.064f,.045f,silver,6,true);
            m.line(insulator,tip-up*.542f,.029f,pewter,4);
        }
    }
    if(!heavy)return;
    V transformer=p+side*.357f+up*(h-2.631f);
    m.tube(transformer,transformer+up*.73f,.241f,.21f,pewter,9,true);
    m.tube(transformer+up*.727f,transformer+up*.779f,.248f,.25f,zinc,9,true);
    m.box(p-side*.244f+up*4.62f,{.321f,.323f,.677f},tint(white,.73f));
    for(int i=0;i<3;i++){
        V a=p+up*(h-.219f)+along*(.051f*i);
        V b=transformer+up*.782f+along*(.084f*i);
        cable(m,a,b,.34f,.024f,ink,4);
    }
    m.line(p-side*.154f+up*.183f,p-side*.115f+up*6.274f,.027f,iron,4);
}

void Builder::lampPost(V p,V direction,bool active){
    m.tube(p,p+up*5.593f,.091f,.051f,iron,7,true);
    m.tube(p,p+up*.509f,.138f,.102f,pewter,7,true);
    V elbow=p+up*5.473f+direction*.197f;
    V headPoint=p+up*5.847f+direction*1.016f;
    m.line(p+up*5.197f,elbow,.062f,iron,6);
    m.line(elbow,headPoint,.061f,iron,6);
    m.obox(headPoint,direction*.376f,cross(up,direction)*.169f,up*.056f,pewter);
    m.obox(headPoint-up*.076f,direction*.329f,cross(up,direction)*.13f,up*.027f,light(milk));
    if(active&&dusk)lamp(headPoint-up*.229f,rgb(0xffc583),10.677f,6.528f);
    solid(p+up*2.793f,{.215f,.216f,5.61f});
}

void Builder::traffic(V p,V n){
    Face f(m,p,n);
    m.tube(p,p+up*5.414f,.104f,.069f,zinc,8,true);
    solid(p+up*2.702f,{.224f,.224f,5.412f});
    m.line(f.at(0,4.904f),f.at(2.47f,4.904f),.067f,zinc,6);
    m.line(f.at(0,4.401f),f.at(1.293f,4.904f),.034f,pewter,4);
    f.box(1.821f,4.628f,.087f,1.239f,.552f,.314f,iron);
    for(int j=0;j<3;j++){
        float x=1.434f+j*.387f;
        f.disc(x,4.623f,.247f,.149f,ink,10);
        f.box(x,4.782f,.351f,.312f,.056f,.208f,iron);
    }
    f.box(0,2.522f,.192f,.412f,.704f,.348f,iron);
    f.patch(0,2.522f,.374f,.361f,.631f,ink);
    f.box(0,2.871f,.407f,.453f,.044f,.29f,iron);
    solid(f,0,2.524f,.241f,.464f,.761f,.632f);
    f.box(0,1.118f,.149f,.193f,.257f,.122f,gold);
    f.disc(0,1.132f,.215f,.047f,ink,8);
}

struct Signal {V p,n;};
constexpr std::array<Signal,4> signals={{
    {{-3.651f,-4.317f},south},{{3.651f,4.317f},north},
    {{-4.714f,4.323f},west},{{4.714f,-4.323f},east}
}};

void Builder::cityLights(){
    // Distribution and lower telephone lines have independent spans and sag.
    auto span=[&](V a,V b,V side,float h){
        for(float s:{-1.f,1.f}){
            V mount=up*(h-.317f)+side*(s*.782f);
            cable(m,a+mount,b+mount,.687f+.121f*s,.019f,iron);
        }
        cable(m,a+up*(h-1.531f),b+up*(h-1.531f),.489f,.038f,ink);
        cable(m,a+up*(h-1.381f),b+up*(h-1.322f),.413f,.017f,iron);
    };
    V left{-21.13f,5.318f},rightBank{-14.917f,5.117f};
    for(V p:{left,rightBank}){
        for(int j=0;j<3;j++){
            V a=p+north*(j*12.812f);
            utilityPole(a,east,true);
            if(j<2)span(a,a+north*12.812f,east,8.387f);
            cable(m,a+up*6.913f,a+up*5.397f+east*(a.x<-18?-1.416f:1.416f),.489f,.021f,ink,5);
        }
    }
    for(int j=0;j<3;j++){
        V a=left+north*(j*12.812f)+up*7.339f;
        V b=rightBank+north*(j*12.812f)+up*7.963f;
        cable(m,a,b,.827f,.023f,iron,6);
        cable(m,a-up*.828f,b-up*.404f+north*1.88f,.977f,.026f,ink,6);
    }
    constexpr float positions[]={-67.9f,-52.9f,-36.212f,-25.739f,-10.091f};
    for(int i=0;i<5;i++){
        V p{positions[i],-4.231f};
        utilityPole(p,north,true);
        if(i<4)span(p,{positions[i+1],p.y},north,8.387f);
    }
    cable(m,{-25.739f,-4.231f,7.318f},left+up*7.41f,.963f,.042f,ink);
    cable(m,{-10.091f,-4.231f,7.017f},rightBank+up*7.493f,.712f,.026f,iron);
    for(float y:{-23.317f,22.939f}){
        for(int i=0;i<5;i++){
            V p{7.581f+i*15.319f,y};
            utilityPole(p,north,false);
            if(i<4)span(p,p+east*15.319f,north,7.16f);
        }
    }
    for(const auto& s:signals)traffic(s.p,s.n);
    for(float x:{-40.f,40.f}){
        for(float s:{-1.f,1.f}){
            V p{x+s*3.329f,-s*4.204f};
            m.line(p,p+up*3.148f,.049f,pewter,6);
            solid(p+up*1.56f,{.136f,.136f,3.18f});
            Face sign(m,p+up*2.812f,north*s);
            sign.disc(0,0,.068f,.33f,white,18);
            sign.disc(0,0,.074f,.307f,{0x275889,0,.35f,S::Metal},18);
            sign.patch(0,0,.081f,.072f,.38f,white);
            sign.slash(-.109f,.051f,0,.18f,.084f,.063f,white);
            sign.slash(.109f,.051f,0,.18f,.084f,.063f,white);
        }
    }
    for(auto s:std::array<Signal,8>{{
        {{-36.821f,14.77f},west},{{-36.493f,-23.457f},west},
        {{3.609f,17.037f},west},{{-3.573f,-20.166f},east},
        {{21.18f,-4.321f},north},{{43.972f,-3.967f},north},
        {{-21.379f,41.903f},east},{{8.986f,42.209f},north}
    }})lampPost(s.p,s.n,true);
    for(float x:{-65.1f,-49.3f,-31.8f,20.9f,33.1f})lampPost({x,50.61f},south,false);
    for(float y:{-37.313f,-19.218f,11.321f}){
        lampPost({-69.781f,y},east,false);
        lampPost({70.637f,y},west,false);
    }
}

void Builder::truss(){
    // Riveted waterfront promenade, with an open approach on the city side.
    float left=-12.7f,step=5.183f,span=step*4;
    float y0=43.102f,y1=51.57f;
    m.box({left+span*.5f,(y0+y1)*.5f,-.117f},{span,y1-y0+.178f,.241f},tint(basalt,.98f));
    for(int i=0;i<=9;i++){
        float x=left+span*i/9;
        panel(m,{x,(y0+y1)*.5f,.006f},east*.013f,north*((y1-y0)*.5f),iron);
    }
    for(float y:{y0,y1}){
        bool water=y==y1;
        V n=water?south:north;
        for(int j=0;j<=4;j++){
            float x=left+j*step;
            V p{x,y};
            float height=5.517f+.694f*(2-std::abs(j-2));
            m.box(p+up*(height*.5f),{.349f,.329f,height},pewter);
            m.box(p+up*.276f,{.553f,.538f,.525f},stone);
            m.box(p+up*1.009f,{.41f,.381f,.191f},rust);
            solid(p+up*(height*.5f),{.435f,.413f,height});
            Face contactPlate(m,p+n*.174f,n);
            for(int k=0;k<8;k++){
                for(float sign:{-1.f,1.f})contactPlate.disc(.106f*sign,.761f+k*.533f,.029f,.032f,iron,6);
            }
            if(water){
                V crossMember={x,y0,height-.121f};
                beam(m,crossMember,{x,y1,height-.121f},.273f,.28f,pewter);
                m.box({x,(y0+y1)*.5f,height-.29f},{.177f,1.362f,.063f},light(milk,.11f));
            }
            if(j==4)continue;
            float next=5.517f+.694f*(2-std::abs(j-1));
            V upper=p+up*height,adjacent=p+east*step+up*next;
            beam(m,upper,adjacent,.341f,.327f,zinc);
            if(!water&&(j==1||j==2))continue;
            V a=j%2?p+east*step+up*.197f:p+up*.197f;
            V b=j%2?upper:adjacent;
            beam(m,a,b,.328f,.487f,pewter);
            // Step the obstruction up with the diagonal. The open triangles
            // between members remain usable sight lines over the water.
            for(int k=0;k<10;k++){
                V lo=mix(a,b,k*.1f),hi=mix(a,b,(k+1)*.1f);
                if(lo.z>3.71f)break;
                solid((lo+hi)*.5f,{std::abs(hi.x-lo.x)+.439f,.409f,hi.z-lo.z+.434f});
            }
            V normal=unit(cross(b-a,n));
            for(float s:{-1.f,1.f}){
                V shift=normal*(s*.205f)+n*.171f;
                beam(m,a+shift,b+shift,.046f,.061f,zinc);
            }
            for(int k=1;k<18;k++){
                V rivet=mix(a,b,k/18.f)+n*.179f;
                for(float s:{-1.f,1.f}){
                    Face bolt(m,rivet+normal*(s*.114f),n);
                    bolt.disc(0,0,0,.031f,k%4?iron:rust,6);
                }
            }
            if(!water){
                m.box(p+V{step*.5f,0,.103f},{step,.186f,.183f},pewter);
                solid(p+V{step*.5f,0,.513f},{step,.192f,1.057f});
                for(int k=0;k<3;k++)m.line(p+up*(.354f+.367f*k),p+east*step+up*(.354f+.367f*k),.035f,zinc,6);
            }
        }
    }
    Face sign(m,{left+.661f,y0-.235f,1.778f},south);
    plaque(sign,1.573f,.452f,"BAY WALK",teal,butter);
}

void Builder::waterfront(){
    truss();
    // Railings are also physical limits. The camera may see over them, but
    // routes stay on the raised quay rather than traversing open water.
    solid({0,topY+.057f,.58f},{145,.166f,1.184f});
    solid({0,bottomY,1.314f},{145,.453f,2.628f});
    for(float s:{-1.f,1.f})solid({s*(edgeX+.097f),0,.762f},{.253f,106,1.524f});
    m.box({0,.34f,-1.192f},{144.1f,102.738f,2.317f},basalt);
    m.box({0,-51.164f,1.255f},{144.45f,.449f,2.511f},tint(stone,.77f));
    for(int i=-11;i<=11;i++){
        m.box({i*6.24f,-50.94f,1.246f},{.374f,.292f,2.492f},stone);
    }
    auto rail=[&](V a,V b,float height){
        V dir=unit(b-a);
        int bays=std::max(1,int(len(b-a)/2.116f));
        for(int j=0;j<=bays;j++){
            V p=mix(a,b,float(j)/bays);
            m.box(p+up*(height*.5f),{.081f,.087f,height},pewter);
            m.box(p+up*.096f,{.174f,.178f,.193f},iron);
        }
        for(int j=0;j<4;j++){
            V p=up*(height*(.273f+.241f*j));
            m.line(a+p,b+p,j==3?.049f:.026f,j==3?zinc:pewter,6);
        }
        m.obox((a+b)*.5f+up*.073f,(b-a)*.5f,cross(up,dir)*.081f,up*.079f,pewter);
    };
    rail({-72,topY},{35.66f,topY},1.147f);
    rail({68.317f,topY},{72,topY},1.147f);
    for(float s:{-1.f,1.f}){
        float x=s*72;
        m.box({x,0,.335f},{.278f,103.284f,.67f},stone);
        rail({x,-51},{x,topY},1.497f);
        for(int j=-2;j<=2;j++){
            V p{x,j*19.547f,1.141f};
            Face sign(m,p,east*(-s));
            sign.patch(0,0,.161f,1.762f,.538f,teal);
            lettering(sign.offset(0,0,.165f),"QUAY",1.18f,.263f,white);
        }
    }
    for(float x:{-64.173f,-51.687f,-29.23f,-15.418f,12.847f,27.854f}){
        Face quay(m,{x,51.617f,.776f},south);
        quay.box(0,0,.097f,.127f,1.56f,.159f,iron);
        m.ring(quay.at(0,.119f,.22f),.369f,.123f,orange,22,south);
        for(int j=0;j<4;j++){
            float a=j*pi*.5f;
            V axis=east*std::cos(a)+up*std::sin(a);
            panel(m,quay.at(0,.119f,.229f)+axis*.371f,axis*.067f,cross(south,axis)*.048f,white);
        }
        solid(quay,0,0,.147f,.727f,1.558f,.262f);
    }
    Face lookout(m,{-18,51.671f,.73f},south);
    plaque(lookout.offset(0,0,.069f),1.628f,.481f,"BAY LOOKOUT",teal,butter);
    for(int i=0;i<4;i++){
        V p{-63.f+i*17.248f,52.262f,-1.72f};
        m.tube(p,p+up*1.353f,.321f,.31f,tint(iron,.83f),9,true);
        m.ring(p+up*1.017f,.328f,.071f,white,10);
    }
}

constexpr V wheelHub{-5.75f,112.43f,24.513f};
constexpr float wheelRadius=20.939f;

void Builder::crane(V root,float heading){
    V along=fwd(heading),across=right(heading);
    V pivot=root+up*14.163f;
    Paint oxide{0xa54a35,0,.31f,S::Metal};
    for(float s:{-1.f,1.f}){
        for(float t:{-1.f,1.f}){
            V start=root+along*(s*4.736f)+across*(t*4.839f),stop=pivot+along*(s*3.884f)+across*(t*3.464f);
            beam(m,start,stop,.615f,.917f,oxide);
            beam(m,start+up*2.834f,start+up*2.834f-along*(s*9.472f),.32f,.225f,oxide);
            m.line(start+up*4.042f,stop-across*(t*6.928f),.079f,iron,4);
        }
        V a=pivot+across*(s*2.943f)-along*10.964f;
        V b=a+along*33.117f+up*3.649f;
        V c=pivot+across*(s*2.943f)+up*15.488f;
        beam(m,a,b,.261f,.442f,oxide);
        beam(m,a+up*1.112f,b+up*1.112f,.22f,.216f,oxide);
        beam(m,a+along*8.968f,c,.431f,.565f,oxide);
        for(int j=0;j<13;j++){
            V x=mix(a,b,j/13.f),y=mix(a,b,(j+1)/13.f);
            m.line(x+up*(j%2?1.106f:0),y+up*(j%2?0:1.106f),.079f,oxide,4);
        }
        m.line(a,c,.051f,iron,4);
        m.line(b,c,.064f,iron,4);
        m.line(mix(a,b,.76f),c,.051f,iron,4);
        m.line(mix(a,b,.86f),mix(a,b,.86f)-up*8.116f,.029f,ink,4);
        m.box(c,{.243f,.213f,.323f},light(signal,.121f));
    }
    m.obox(pivot,across*3.921f,along*4.783f,up*.77f,pewter);
    m.obox(pivot+up*2.22f,across*2.591f,along*2.075f,up*1.334f,white);
    m.obox(pivot+up*2.647f+along*2.091f,across*2.414f,along*.063f,up*.616f,darkGlass);
    m.obox(pivot+up*3.281f+along*17.551f,across*3.034f,along*.49f,up*.433f,oxide);
}

void Builder::skyline(){
    // The office buildings on the far bank are silhouettes with horizontal
    // bands of office light, broken roof profiles and grouped window mullions.
    auto office=[&](V base,float w,float depth,float height,int id){
        // Low warehouses behind the west crane leave a strip of visible sky.
        if(base.x< -80&&std::abs(base.y)<14){
            base.x-=12.f;
            height=base.y<0?4.422f:6.581f;
        }
        Paint faceColor=tint(id%3==0?stone:pewter,rng.real(.73f,1.06f));
        m.box(base+up*(height*.5f),{w,depth,height},faceColor);
        int floors=std::max(2,int(height/3.217f));
        float pitch=height/floors;
        for(V n:{east,west,north,south}){
            if(dot(base,n)>-17.f)continue;
            Face wall(m,base+n*((n.x? w:depth)*.5f+.025f),n);
            float span=n.x?depth:w;
            for(int j=0;j<floors;j++){
                float z=(j+.532f)*pitch;
                Paint tint0=pane(id*37+j);
                if(dusk&&tint0.glow>.13f)tint0.glow=.208f;
                wall.patch(0,z,0,span*.923f,pitch*.562f,tint(tint0,.84f));
                if((j+id)%3==1)wall.patch(.162f*span,z,.025f,.217f*span,pitch*.551f,light(amber,.051f));
            }
            for(int j=-2;j<=2;j++){
                wall.patch(.161f*span*j,height*.5f,.048f,span*.021f,height,faceColor);
            }
        }
        m.box(base+up*(height+.775f),{.613f*w,.54f*depth,1.585f},tint(faceColor,.764f));
        if(height>36.f){
            m.line(base+up*height,base+up*(height+4.862f),.121f,zinc,4);
            m.box(base+up*(height+4.996f),{.224f,.224f,.298f},light(signal,.17f));
        }
    };

    // A stepped split crown on the landmark tower makes it easy to orient
    // against the bay, both from the crossing and from the gym side street.
    V tower{-27.381f,139.57f};
    m.box({0,158.68f,-1.663f},{414.8f,63.6f,3.328f},basalt);
    m.box({0,127.211f,.384f},{412.66f,.637f,.877f},stone);
    for(int j=0;j<3;j++){
        float w=22.51f-3.618f*j;
        float h=23.791f;
        V base=tower+up*(j*h);
        office(base,w,w*.814f,h,91+j);
        for(float s:{-1.f,1.f})for(float t:{-1.f,1.f}){
            V p=base+V{s*(w*.5f-.84f),t*(w*.407f-.84f)};
            V tip=p+up*(h+.717f)-V{s*1.468f,t*1.162f};
            beam(m,p,tip,2.963f,2.812f,tint(white,.775f));
        }
    }
    for(float s:{-1.f,1.f}){
        V corner=tower+east*(s*5.211f)+up*74.57f;
        m.box(corner,{4.064f,12.291f,7.388f},tint(white,.726f));
        m.box(corner+south*6.21f,{1.91f,.138f,5.49f},glass);
    }
    m.box(tower+up*77.601f,{12.2f,10.34f,.914f},zinc);
    for(int i=-10;i<=10;i++){
        float x=i*17.617f+rng.real(-1.62f,1.62f);
        if(std::abs(x-tower.x)<19.5f)continue;
        float h=rng.real(14.97f,46.51f);
        if(x>-17&&x<36)h*=.481f;
        office({x,147.604f+rng.real(0,26.27f)},rng.real(10.873f,16.48f),rng.real(11.62f,16.47f),h,i+141);
    }
    for(int i=-9;i<=9;i++){
        float x=19.211f*i;
        float height=rng.real(9.441f,32.711f);
        office({x,-92.73f+rng.real(-12.f,5.f)},rng.real(9.716f,16.418f),rng.real(10.31f,15.f),height,i+88);
    }
    for(float s:{-1.f,1.f}){
        m.box({104.23f*s,-26.556f,-1.281f},{53.718f,162.336f,2.579f},basalt);
        m.box({0,-73.898f,-1.286f},{181.531f,39.199f,2.58f},stone);
        for(int j=0;j<9;j++){
            float height=rng.real(13.31f,44.216f);
            office({s*rng.real(87.23f,109.47f),-74.3f+16.97f*j},rng.real(11.61f,15.217f),rng.real(9.721f,15.82f),height,j+17+int(s)*3);
        }
        for(int j=0;j<7;j++){
            V base{82.741f*s,-43.19f+j*14.662f};
            Paint container=j%3?teal:tint(red,.87f);
            m.box(base+up*1.293f,{3.093f,11.729f,2.586f},container);
            if(j%2)m.box(base+up*3.874f,{3.093f,11.729f,2.58f},tint(zinc,.9f));
            Face side(m,base-east*(s*1.566f),east*(-s));
            for(int k=-12;k<=12;k++){
                side.patch(k*.452f,1.302f,0,.073f,2.371f,tint(container,.681f));
            }
        }
    }
    for(float s:{-1.f,1.f}){
        m.box({s*83.831f,119.532f,-1.52f},{57.288f,21.517f,3.068f},basalt);
        for(int j=0;j<6;j++){
            V c{s*(64.651f+j*7.937f),116.47f,1.511f};
            m.box(c,{6.872f,4.157f,2.839f},j%3==0?teal:rust);
            if(j%2)m.box(c+up*2.852f,{6.872f,4.157f,2.823f},zinc);
        }
        crane({s*63.928f,111.281f},pi+.671f*s);
        crane({s*89.426f,112.384f},pi+.937f*s);
    }

    // Breakwater and splayed steel feet of the slowly turning wheel.
    m.box({wheelHub.x,wheelHub.y+1.735f,-1.617f},{50.416f,17.207f,3.256f},basalt);
    for(float sx:{-1.f,1.f})for(float sy:{-1.f,1.f}){
        V foot0=wheelHub+V{sx*9.837f,sy*5.219f,-24.412f};
        V axle=wheelHub+north*(sy*1.818f);
        m.tube(foot0,axle,.509f,.286f,white,7,false);
    }
    m.tube(wheelHub-south*2.351f,wheelHub+south*2.351f,1.286f,1.286f,zinc,12,true);
    m.tube(wheelHub+south*2.369f,wheelHub+south*2.428f,.812f,.812f,light(amber),12,true);
    for(float i:{-1.f,1.f}){
        V side=wheelHub+north*(i*.689f);
        m.ring(side,wheelRadius,.224f,white,80,south);
        m.ring(side,wheelRadius-.752f,.192f,pewter,80,south);
    }
    m.ring(wheelHub+south*.711f,wheelRadius-.174f,.123f,light(amber,.112f),80,south);

    // High bridge lies behind the tug route, beyond the wheel. The smaller
    // low foreground truss remains walkable and has its own collision.
    V deck{84.31f,99.718f,7.023f};
    m.box(deck,{141.083f,6.514f,1.033f},stone);
    m.box(deck+south*3.268f+up*.617f,{140.751f,.194f,.214f},light(milk,.094f));
    for(int j=-7;j<=7;j++){
        V p=deck+east*(j*9.732f)+south*3.051f;
        m.line(p,p+up*2.812f,.077f,pewter,5);
        m.line(p+up*2.812f,p+up*2.812f+north*.742f,.098f,light(amber,.022f),5);
    }
    for(float x:{45.627f,103.884f}){
        V pier{x,deck.y};
        m.box(pier+up*2.643f,{2.634f,8.769f,9.178f},stone);
        for(float sign:{-1.f,1.f}){
            V a=pier+up*7.462f+north*(3.676f*sign);
            V b=pier+up*38.899f+north*(2.143f*sign);
            m.tube(a,b,1.062f,.56f,tint(white,.916f),6,true);
            m.box(b+up*.141f,{.724f,.781f,.247f},light(signal,.104f));
            for(float s:{-1.f,1.f})for(int j=0;j<8;j++){
                m.line(b-up*(1.239f+j*.713f),a+east*(s*(28.4f-j*2.922f)),.071f,zinc,4);
            }
        }
        for(float z:{17.193f,36.863f})m.box(pier+up*z,{1.41f,6.044f,.921f},white);
    }
}

void Builder::horizon(){
    // Inward normals leave the directional key unobstructed. Vertex colour
    // and emission put the horizon in the same material stream as the city.
    constexpr int sectors=136,bands=21;
    V sun=unit(dusk?V{-.73f,.57f,.132f}:V{-.73f,.57f,.39f});
    auto sky=[&](V d){
        float h=clamp(d.z);
        float facing=clamp(dot(unit(d.xy()),unit(sun.xy())));
        float peak=clamp(dot(d,sun));
        float k=smooth(std::sqrt(h)*1.137f);
        Color top=dusk?rgb(0x344460):rgb(0x6387a7);
        Color low=dusk?mix(rgb(0xd99981),rgb(0xffb574),facing):mix(rgb(0xdadada),rgb(0xffddaa),facing);
        Color skyTone=mix(low,top,k);
        float v=18.6f*d.x+15.3f*d.y;
        float grain=.36f*std::sin(v+48.7f*h)+.22f*std::cos(1.59f*v-69.2f*h)+
                    .19f*std::sin(d.x*44.f+d.y*71.f+h*106.f);
        float bank=clamp(.36f+grain)*smooth(1.f-h*1.421f)*smooth(d.z*21.f);
        Color skyCloud=dusk?mix(rgb(0x7c6172),rgb(0xffbea3),facing):rgb(0xfff0db);
        skyTone=mix(skyTone,skyCloud,bank*.806f);
        float halo=std::pow(peak,34.f);
        skyTone=mix(skyTone,rgb(0xffdeae),halo*.811f);
        return Paint{skyTone,(dusk?.843f:1.748f)+halo*(dusk?1.87f:2.416f),0,S::Light};
    };
    auto direction=[](int i,int j){
        float a=tau*(i%sectors)/sectors;
        float b=-.101f+1.6717963f*std::pow(float(j)/bands,1.413f);
        return compass(a)*std::cos(b)+up*std::sin(b);
    };
    for(int i=0;i<sectors;i++)for(int j=0;j<bands;j++){
        V a=direction(i,j),b=direction(i,j+1),c=direction(i+1,j+1),d=direction(i+1,j);
        auto start=m.v.size();
        if(j+1==bands){
            m.tri(a*300,up*300,d*300,sky(a));
            m.v[start+1].ink=sky(up);
            m.v[start+2].ink=sky(d);
        }else{
            m.quad(a*300,b*300,c*300,d*300,sky(a));
            m.v[start+1].ink=sky(b);
            m.v[start+2].ink=sky(c);
            m.v[start+3].ink=sky(d);
        }
    }
    V center=sun*291.f;
    V x=unit(cross(sun,up)),y=cross(x,sun);
    V previous=center+x*2.277f;
    for(int i=1;i<=26;i++){
        V d=compass(i*tau/26);
        V q=center+(x*d.x+y*d.y)*2.277f;
        m.tri(center,previous,q,lit(0xffe6b7,dusk?5.3f:7.239f));
        previous=q;
    }
    for(int band=0;band<2;band++){
        auto peak=[&](int i){
            float a=tau*(i%96)/96;
            float z=23.441f+band*12.16f+7.841f*std::sin(5.716f*a)+4.215f*std::cos(13.937f*a)+6.149f*std::cos(23.913f*a);
            z*=1-.762f*smooth((-std::cos(a)-.928f)*17.f);
            return compass(a)*(201.f+band*32.f)+up*z;
        };
        for(int j=0;j<96;j++){
            V a=peak(j),b=peak(j+1);
            Paint hue{band?0x758698U:0x5a6979U,dusk?.116f:.164f,.09f,S::Stone};
            m.quad(a.xy()-up*6,a,b,b.xy()-up*6,hue);
        }
    }
    // An undulating bed under the close reflections. The high glints and
    // propeller wash are animated separately using a small dynamic budget.
    Paint sea{dusk?0x293a49U:0x466473U,dusk?.064f:.111f,.824f,S::Water};
    panel(m,{0,0,-2.247f},east*211,north*216,sea);
    auto swell=[](int i,int j){
        float x=i*2.575f,y=51.f+j*1.461f;
        return V{x,y,-1.927f+.068f*std::sin(.819f*x+.467f*y)+.077f*std::sin(2.073f*y-.108f*x)};
    };
    for(int i=-34;i<34;i++)for(int j=0;j<43;j++){
        m.quad(swell(i,j),swell(i+1,j),swell(i+1,j+1),swell(i,j+1),tint(sea,rng.real(.902f,1.091f)));
    }
    for(int j=0;j<571;j++){
        V c{rng.real(-81,81),rng.real(52,110),rng.real(-1.843f,-1.787f)};
        float stripe=std::cos(c.x*.349f)+std::sin(c.y*.211f);
        auto tint0=stripe>.899f?Paint{dusk?0xdf8856U:0xabc9d2U,dusk?.46f:.312f,.82f,S::Water}:tint(sea,1.37f);
        panel(m,c,east*rng.real(.16f,1.157f),north*rng.real(.013f,.079f),tint0);
    }
}

void Builder::build(){
    street();
    neighborhood();
    props();
    cityLights();
    waterfront();
    skyline();
    horizon();
    catchMarket::gantry(*this);
    catchMarket::serviceWires(m);
    catchMarket::runoff(*this);
}

float cycle(float t){
    return t-std::floor(t);
}

void wheel(Mesh& m,float time,bool dusk){
    for(int j=0;j<36;j++){
        float a=tau*(j/36.f+cycle(time/124.f));
        V direction=east*std::cos(a)+up*std::sin(a);
        V end=wheelHub+direction*(wheelRadius-.273f);
        V next=wheelHub+(east*std::cos(a+.162f)+up*std::sin(a+.162f))*(wheelRadius-.766f);
        m.line(wheelHub+south*.928f,end+south*.649f,.052f,white,3);
        m.line(end+south*.683f,next+south*.683f,.074f,zinc,4);
        m.line(end+south*1.023f,end+north*1.024f,.068f,iron,4);
        // Gravity keeps the gondola upright while the rim turns.
        V cabin=end-up*.536f;
        Paint trim=j%4==0?teal:red;
        m.box(cabin,{1.247f,1.584f,1.067f},dusk&&j%3==0?lit(0xffd799,.582f):glass);
        m.box(cabin+up*.544f,{1.299f,1.636f,.158f},trim);
        m.box(cabin-up*.432f,{1.31f,1.621f,.337f},dusk?(j%4?amber:pearl):trim);
    }
}

void commuter(Mesh& m,float time,V eye,bool dusk){
    float phase=cycle(time/38.92f+.288f);
    float nose=-133.f+349.f*phase;
    for(int j=0;j<5;j++){
        V c{nose-j*16.347f,-48.71f,5.046f};
        if(std::abs(c.x)>119||std::abs(c.x-eye.x)>108)continue;
        Face f(m,c,north);
        f.box(0,1.667f,0,16.081f,2.524f,2.842f,tint(silver,.941f));
        f.box(0,2.945f,0,15.973f,.153f,2.675f,zinc);
        f.box(0,1.92f,1.424f,15.991f,1.207f,.017f,iron);
        f.patch(0,.981f,1.429f,16.039f,.305f,teal);
        f.patch(0,.752f,1.431f,16.023f,.094f,orange);
        f.box(0,.352f,0,14.423f,.536f,2.197f,iron);
        for(int k=-5;k<=5;k++){
            float x=k*1.362f;
            Paint window=dusk?Paint(0xe7c595,.607f,.52f,S::Glass):glass;
            if(k%4==0){
                f.patch(x,1.594f,1.456f,1.39f,2.154f,silver);
                for(float s:{-1.f,1.f})f.patch(x+s*.316f,1.964f,1.462f,.502f,.831f,window);
                f.patch(x,1.568f,1.469f,.039f,2.047f,iron);
            }else{
                f.patch(x,1.947f,1.451f,1.243f,.933f,window);
                f.patch(x,1.937f,1.454f,.037f,.951f,zinc);
                f.patch(x,1.683f,1.46f,.331f,.312f,tint(iron,.714f));
            }
        }
        f.box(-3.774f,3.197f,0,3.392f,.38f,1.893f,pewter);
        f.box(3.574f,3.197f,0,3.416f,.376f,1.883f,pewter);
        if(j==0 || j==4){
            Face front(m,c+east*(j==0?8.077f:-8.077f),j==0?east:west);
            front.patch(0,2.067f,0,2.59f,1.349f,darkGlass);
            front.patch(0,2.073f,.047f,.123f,1.411f,zinc);
            for(float s:{-1.f,1.f})front.patch(.842f*s,1.107f,.089f,.411f,.177f,j==0?milk:signal);
        }
    }
}

void tugboat(Mesh& m,float time,bool dusk){
    float phase=cycle(.727f+time/91.4f);
    float x=122.f-244.f*phase;
    float bob=.063f*std::sin(time*1.034f);
    V c{x,78.446f,-1.906f+bob};
    Face f(m,c,south);
    // Midships and a tapered, high prow. The fenders sit on the hull,
    // clear of the white cap rail, with the wake trailing astern.
    f.box(1.31f,.404f,0,12.988f,1.134f,4.588f,iron);
    f.box(1.31f,1.003f,0,12.998f,.167f,4.656f,white);
    for(float s:{-1.f,1.f}){
        V low=f.at(-5.184f,-.158f,s*2.291f),high=f.at(-5.184f,1.091f,s*2.291f);
        V a=f.at(-7.643f,-.157f,s*.163f),b=f.at(-8.367f,1.669f,s*.193f);
        if(s>0)m.quad(a,low,high,b,iron);
        else m.quad(b,high,low,a,iron);
        beam(m,b,high,.151f,.168f,white);
        m.tri(b,high,high-f.n*(4.58f*s),pewter);
        for(int j=-2;j<=3;j++){
            V point=f.at(-.528f+j*1.954f,.789f,s*2.324f);
            m.ring(point,.408f,.223f,rubber,10,f.n*s);
        }
        m.line(f.at(-4.781f,1.77f,s*2.11f),f.at(7.318f,1.77f,s*2.11f),.043f,zinc,4);
        for(int j=0;j<6;j++){
            V p=f.at(-4.708f+j*2.385f,1.065f,s*2.11f);
            m.line(p,p+up*.738f,.034f,zinc,4);
        }
    }
    f.box(-.851f,1.963f,0,5.898f,1.81f,3.229f,white);
    f.box(-1.417f,3.509f,0,4.129f,1.42f,3.504f,tint(white,.918f));
    for(int j=-2;j<=2;j++){
        f.patch(-1.381f+j*.747f,3.597f,1.771f,.621f,.694f,dusk?lit(0xffdf8c,.89f):darkGlass);
        f.patch(-.907f+j*.936f,2.026f,1.636f,.483f,.498f,darkGlass);
    }
    f.box(-1.384f,4.291f,0,4.482f,.165f,3.818f,teal);
    f.box(2.842f,2.354f,0,1.403f,2.617f,1.067f,red);
    f.box(2.884f,3.604f,0,1.454f,.479f,1.112f,iron);
    m.line(f.at(-.766f,4.378f),f.at(-.766f,7.227f),.072f,zinc,5);
    m.line(f.at(-1.728f,5.927f),f.at(.251f,5.927f),.048f,zinc,4);
    m.ball(f.at(-.766f,7.257f),{.097f,.097f,.12f},dusk?signal:red,6,4);
    for(float s:{-1.f,1.f})for(int j=0;j<23;j++){
        float t=cycle(j/23.f+time*.191f);
        V pos=f.at(4.77f+t*15.818f,.169f,s*(2.111f+1.427f*t+.306f*std::sin(j*8.004f)));
        panel(m,pos,east*(.969f-.661f*t),north*.126f,tint(white,.8f-.48f*t));
    }
}

void signalsAt(Mesh& m,float time,V eye){
    for(const auto& s:signals){
        if(len2((eye-s.p).xy())>sq(44.f))continue;
        Face f(m,s.p,s.n);
        float phase=cycle(time/19.3f+(s.n.x?.5f:0.f));
        int color=phase<.402f?2:phase<.482f?1:0;
        Paint lamp=color==0?signal:color==1?amber:lit(0x52efbd,1.323f);
        f.disc(1.434f+.387f*color,4.623f,.262f,.127f,lamp,12);
        bool walk=phase>.548f&&phase<.951f;
        Paint pedestrian=walk?lit(0x54efba,1.521f):signal;
        float z=walk?2.376f:2.664f;
        f.disc(0,z+.084f,.383f,.032f,pedestrian,8);
        f.slash(0,z+.039f,0,z-.038f,.383f,.049f,pedestrian);
        for(float sign:{-1.f,1.f}){
            f.slash(0,z+.026f,sign*.068f,z+(walk?.033f*sign:-.052f),.383f,.024f,pedestrian);
            f.slash(0,z-.036f,sign*(walk?.071f:.032f),z-.118f,.383f,.027f,pedestrian);
        }
    }
}

void breeze(Mesh& m,float time,V eye,bool dusk){
    // Stable seeds keep particles attached to trees instead of the camera.
    constexpr V trees[]={{-5.369f,-6.462f},{-21.639f,5.592f},{-34.881f,4.883f},{4.327f,7.119f},
                         {4.514f,-16.202f},{10.306f,-32.661f},{25.587f,-33.297f},
                         {6.433f,31.7f},{17.981f,32.388f},{-34.103f,43.771f}};
    for(auto p:trees){
        if(len2(p-eye)>sq(23.f))continue;
        for(int j=0;j<12;j++){
            float t=cycle(time*(.125f+.011f*(j%4))+j*.436f);
            float a=time*(1.6f+.121f*j)+j*9.003f;
            V q=p+V{1.321f*std::sin(a*.409f)+t,.936f*std::cos(a*.579f),.036f+(1-t)*4.779f};
            V x=compass(a)*.058f;
            V y=(cross(up,x)*std::cos(a)+up*(.043f*std::sin(a)))*.56f;
            m.tri(q-x,q+x,q+y,j%2?orange:gold);
            m.tri(q+x,q-x,q-y,j%2?orange:gold);
        }
    }
    for(int j=0;j<9;j++){
        float t=cycle(time*.019f+j*.151f);
        float wing=std::sin(time*4.613f+j*1.746f);
        V c{t*184-92,64.337f+3.721f*j,9.413f+3.647f*std::sin(t*11.f+j)};
        for(float s:{-1.f,1.f}){
            V a=c+north*(s*.312f)+up*(.149f+.15f*wing);
            V b=a+north*(s*.323f)+up*(-.147f+.158f*wing)-east*.143f;
            m.tri(c-east*.166f,c+east*.127f,a,white);
            m.tri(a+east*.067f,a-east*.116f,b,iron);
            m.tri(a,c+east*.127f,c-east*.166f,white);
            m.tri(b,a-east*.116f,a+east*.067f,iron);
        }
    }
    if(eye.y<4.f)return;
    Rand glints{9127081};
    for(int i=0;i<312;i++){
        float x=glints.real(-78,78),y=glints.real(52.391f,101.47f);
        float a=time*(.873f+glints.real(0,1.711f))+i*.859f;
        float strength=sq(.5f+.5f*std::sin(a));
        V c{x+.493f*std::cos(a),y,-1.756f};
        Paint color=dusk?lit(0xffbd83,.49f*strength):lit(0xd5edef,.734f*strength);
        color=tint(color,.456f+.544f*strength);
        panel(m,c,east*(.122f+.782f*strength),north*(.023f+.021f*strength),color);
    }
}

} // namespace quay

// The road and paving sit below navigation zero. Blend over a shoe
// length as a planted foot crosses each shallow lip.
float streetHeight(V p,float blend){
    using namespace quay;
    const float radius=std::max(blend,.001f);
    auto edge=[&](float d){return smooth(.5f+.5f*d/radius);};
    float floor=asphaltZ;
    auto sample=[&](float left,float rightEdge,float bottom,float top,bool plaza=false){
        float inside=std::min({p.x-left,rightEdge-p.x,p.y-bottom,top-p.y});
        if(inside<-radius)return;
        float height=plaza?slabZ:mix(slabZ,bedZ,edge(inside-2));
        if(radius<paintWidth) {
            height+=curbRise*edge(curbHalf-std::abs(inside-curbInset));
            height-=tileInset*edge(curbInset-curbHalf-inside);
        }
        floor=std::max(floor,mix(asphaltZ,height,edge(inside)));
    };
    pavements(sample);
    sample(promenade.x-promenadeHalf.x,promenade.x+promenadeHalf.x,
           promenade.y-promenadeHalf.y,promenade.y+promenadeHalf.y,true);
    // The narrow raised stripes affect the tread, not the whole torso.
    if(radius<paintWidth)edgeLines([&](V c,float w,float){
        float inside=std::min(w-std::abs(p.x-c.x),paintWidth*.5f-std::abs(p.y-c.y));
        if(inside>-radius)floor=std::max(floor,mix(asphaltZ,c.z,edge(inside)));
    });
    return floor;
}

void Harbor::build(bool dusk,bool fullTrees){
    evening=dusk;
    fixed.clear();solids.clear();lights.clear();
    fixed.reserve(fullTrees?340000:280000);
    solids.reserve(681);lights.reserve(24);
    quay::Builder(*this,fullTrees).build();
    parkFleet(*this);
}

void Harbor::animate(Mesh& out,float time,V eye)const{
    quay::wheel(out,time,evening);
    quay::commuter(out,time,eye,evening);
    quay::tugboat(out,time,evening);
    quay::signalsAt(out,time,eye);
    quay::breeze(out,time,eye,evening);
}

V Harbor::pedestrian(int index,float time,float& heading)const{
    // Closed paths along the shopping street, stalls, forecourt and quay.
    // Each corner has a circular arc so walkers never snap ninety degrees.
    struct Circuit {float x0,y0,x1,y1;};
    static constexpr std::array<Circuit,pedestrianCount> circuits={{
        {-18.863f,2.172f,-17.176f,24.14f},
        {-28.427f,-2.716f,-5.931f,2.773f},
        {-2.191f,-33.579f,2.193f,32.429f},
        {7.227f,-2.341f,58.037f,2.268f},
        {-67.231f,-2.037f,-42.671f,2.227f},
        {-64.411f,-28.147f,29.318f,-25.961f},
        {6.478f,-38.794f,23.338f,-35.028f},
        {-65.817f,47.245f,-27.688f,49.899f},
        {-23.431f,45.372f,13.469f,46.937f},
        {7.317f,25.671f,65.872f,28.293f},
        {-41.961f,-37.325f,-38.24f,35.808f},
        {39.121f,-36.642f,41.796f,24.831f}
    }};
    int i=(index%pedestrianCount+pedestrianCount)%pedestrianCount;
    auto c=circuits[i];
    float radius=std::min(.89f,.443f*std::min(c.x1-c.x0,c.y1-c.y0));
    float width=c.x1-c.x0-2*radius,length=c.y1-c.y0-2*radius;
    float perimeter=2*(width+length)+tau*radius;
    float dir=index%2?-1.f:1.f;
    float speed=1.037f+.071f*(i%5);
    float s=quay::cycle(.132f+index*.381966f+dir*time*speed/perimeter)*perimeter;
    V at{c.x0+radius,c.y0},along=quay::east;
    for(int side=0;side<4;side++){
        float straight=side%2?length:width;
        if(s<=straight){
            heading=yaw(along*dir);
            return at+along*s;
        }
        s-=straight;
        at+=along*straight;
        V turnTo=cross(up,along);
        float arc=radius*pi*.5f;
        if(s<=arc || side==3){
            float a=clamp(s/radius,0,pi*.5f);
            heading=yaw((along*std::cos(a)+turnTo*std::sin(a))*dir);
            return at+(along*std::sin(a)+turnTo*(1-std::cos(a)))*radius;
        }
        at+=(along+turnTo)*radius;
        along=turnTo;
        s-=arc;
    }
    heading=yaw(along*dir);
    return at;
}

} // namespace siraj
