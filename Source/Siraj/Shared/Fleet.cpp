#include "Fleet.h"
#include "Harbor.h"
#include <initializer_list>

namespace siraj {
namespace fleet {

// Metres, +Y at the nose, +X on the driver's right. All wheels touch Z = 0
// here. The street surface sits 19 mm below the walking plane.
constexpr V X{1,0}, Y{0,1};
using S=Surface;
constexpr Paint
    tire{0x242326,0,.12f,S::Rubber}, tread{0x302e2d,0,.13f,S::Rubber},
    seal{0x171b1d,0,.17f,S::Rubber}, soot{0x101516,0,.08f,S::Rubber},
    frame{0x293436,0,.31f,S::Metal}, steel{0x626968,0,.43f,S::Metal},
    nickel{0x9faaa9,0,.64f,S::Metal}, chrome{0xd4d6cd,0,.85f,S::Metal},
    enamel{0xd8d6c8,0,.43f,S::Metal}, salt{0xbdbbaa,0,.29f,S::Metal},
    rust{0x8b5337,0,.17f,S::Metal}, sea{0x1d605f,0,.49f,S::Metal},
    red{0xa23d27,0,.48f,S::Metal}, honey{0xc19655,0,.18f,S::Canvas},
    amber{0xd77924,.06f,.55f,S::Glass}, stop{0xa8291e,.04f,.67f,S::Glass},
    prism{0xd7dfda,.07f,.68f,S::Glass}, sky{0x718993,.025f,.79f,S::Glass},
    clear{0x293e47,.012f,.83f,S::Glass}, saddle{0x402f28,0,.21f,S::Leather},
    ice{0xdad8ca,0,.16f,S::Canvas}, road{0x535456,0,.49f,S::Asphalt};

Paint shade(Paint p,float factor){
    p.color={clamp(p.color.r*factor),clamp(p.color.g*factor),clamp(p.color.b*factor)};
    return p;
}

void face(Mesh& m,V c,V halfRight,V halfUp,Paint p){
    m.quad(c-halfRight-halfUp,c+halfRight-halfUp,c+halfRight+halfUp,c-halfRight+halfUp,p);
}

void rod(Mesh& m,std::initializer_list<V> path,float radius,Paint p,int sides=5){
    for(auto a=path.begin();a+1!=path.end();++a)m.line(*a,*(a+1),radius,p,sides);
}

void cable(Mesh& m,V a,V control,V b,float radius,Paint p=seal,int count=6){
    V previous=a;
    for(int i=1;i<=count;++i){
        float u=float(i)/count;
        V point=mix(mix(a,control,u),mix(control,b,u),u);
        m.line(previous,point,radius,p,4);
        previous=point;
    }
}

// A ruled, round-cornered stamping. The spacing of the sections controls
// the roll of a lip, the rake of a windshield or the tuck of a seat cover.
struct Section {float z,halfWidth,back,front,corner,light=1;};
using Outline=std::array<V,12>;
Outline outline(const Section& s){
    Outline points;
    for(int i=0;i<4;++i){
        float x=i==0||i==3?1.f:-1.f;
        float y=i<2?1.f:-1.f;
        V center{x*(s.halfWidth-s.corner),(y>0?s.front:s.back)-s.corner*y,s.z};
        for(int j=0;j<3;++j){
            float a=(i*2+j)*pi*.25f;
            points[3*i+j]=center+V{std::cos(a),std::sin(a)}*s.corner;
        }
    }
    return points;
}
void press(Mesh& m,Paint p,std::initializer_list<Section> rows){
    auto row=rows.begin();
    Outline a=outline(*row);
    for(int i=1;i<11;++i)m.tri(a[0],a[i+1],a[i],shade(p,row->light*.64f));
    for(++row;row!=rows.end();++row){
        Outline b=outline(*row);
        for(int i=0;i<12;++i){
            int next=(i+1)%12;
            auto base=m.v.size();
            m.quad(a[i],a[next],b[next],b[i],shade(p,(row-1)->light));
            if(m.v.size()==base+4)m.v[base+2].ink=m.v[base+3].ink=shade(p,row->light);
        }
        a=b;
    }
    for(int i=1;i<11;++i)m.tri(a[0],a[i],a[i+1],shade(p,(row-1)->light));
}

void contact(Mesh& m,V at,float width,float length,float strength,float height=.004f){
    V c=at.xy()+up*height;
    V last=c+X*width;
    for(int j=1;j<=16;++j){
        float a=tau*j/16;
        V next=c+X*(width*std::cos(a))+Y*(length*std::sin(a));
        m.tri(c,last,next,road);
        m.v[m.v.size()-3].ink=shade(road,1-strength);
        last=next;
    }
}

// Indexed lathe around X. Share the shoulder normals and darken the bead
// without a texture seam or a pile of discs at a wheel's outside edge.
struct Bead {float x,r,light;};
void rubber(Mesh& m,V c,float half,float radius,float rim,int facets,bool narrow=false){
    const float wall=radius-rim;
    const Bead profile[]={
        {-.68f,rim,.65f},{-.91f,rim+wall*.17f,.85f},{-1,rim+wall*.54f,1},
        {-.84f,rim+wall*.84f,1.08f},{-.59f,radius-wall*.035f,1.23f},
        {0,radius,1.28f},{.59f,radius-wall*.035f,1.23f},{.84f,rim+wall*.84f,1.08f},
        {1,rim+wall*.54f,1},{.91f,rim+wall*.17f,.85f},{.68f,rim,.65f}};
    auto first=uint32_t(m.v.size());
    constexpr int n=11;
    for(int i=0;i<n;++i){
        auto q=profile[i],prev=profile[std::max(i-1,0)],next=profile[std::min(i+1,n-1)];
        for(int j=0;j<facets;++j){
            float a=tau*j/facets;
            V r{0,std::cos(a),std::sin(a)};
            V normal=unit(r*((next.x-prev.x)*half)-X*(next.r-prev.r));
            m.v.push_back({c+X*(half*q.x)+r*q.r,normal,shade(tire,q.light)});
            if(i==0)continue;
            uint32_t u=first+(i-1)*facets+j,v=first+(i-1)*facets+(j+1)%facets;
            uint32_t step=uint32_t(facets);
            m.idx.insert(m.idx.end(),{u,v,v+step,u,v+step,u+step});
        }
    }
    // Fine cuts sit on the two shoulders. Leave the flattened contact patch bare.
    if(!narrow){
        for(int j=0;j<facets;++j){
            float a=tau*(j+.5f)/facets;
            V r{0,std::cos(a),std::sin(a)},t=cross(X,r);
            if(r.z<-.92f)continue;
            for(float sign:{-1.f,1.f}){
                V u=c+r*radius+X*(sign*.14f*half);
                V v=c+r*(radius-wall*.019f)+X*(sign*.6f*half)+t*(radius*.064f);
                face(m,(u+v)*.5f,t*(sign*.011f*radius),(v-u)*.5f,seal);
            }
        }
    }
    contact(m,c,half*1.83f,radius*.72f,.93f,.006f);
}

// Curved guard with a rolled edge and dark return on both sides.
void guard(Mesh& m,V c,float width,float inner,float angle0,float angle1,Paint p,int steps){
    V last;
    for(int j=0;j<=steps;++j){
        float a=mix(angle0,angle1,float(j)/steps);
        V r{0,std::cos(a),std::sin(a)};
        if(j){
            V u=c+last*(inner+.010f),v=c+r*(inner+.010f);
            V dx=X*(width*.76f);
            m.quad(u-dx,v-dx,v+dx,u+dx,p);
            V a0=u-last*.004f,a1=v-r*.004f;
            m.quad(a0+dx,a1+dx,a1-dx,a0-dx,shade(p,.53f));
            for(float s:{-1.f,1.f}){
                V lo=c+last*(inner-.009f)+X*(s*width);
                V hi=c+r*(inner-.009f)+X*(s*width);
                if(s>0)m.quad(u+dx,v+dx,hi,lo,shade(p,.88f));
                else m.quad(v-dx,u-dx,lo,hi,shade(p,.88f));
                m.line(lo,hi,.003f,nickel,3);
            }
        }
        last=r;
    }
}

// A small yellow plate with a fictional fleet number pressed into both ends.
void plate(Mesh& m,V center,float side){
    V u=-X*side,n=Y*side;
    m.box(center,{.344f,.018f,.176f},frame);
    center+=n*.011f;
    face(m,center,u*.163f,up*.079f,{0xe3b352,0,.39f,S::Metal});
    for(float s:{-1.f,1.f}){
        V a=center+u*(s*.101f)+up*.052f;
        m.tube(a,a+n*.005f,.008f,.007f,nickel,6,true);
    }
    // 27 46
    int i=0;
    for(int mask:{0x5b,0x07,0x66,0x7d}){
        V pos=center+n*.002f+u*((i-1.5f)*.057f+(i<2?-.009f:.009f))-up*.016f;
        for(int j=0;j<7;++j){
            if(!(mask&(1<<j)))continue;
            if(j==0||j==3||j==6)face(m,pos+up*(j==0?.037f:j==3?-.037f:0),u*.019f,up*.004f,frame);
            else face(m,pos+u*(j<3?.016f:-.016f)+up*(j==1||j==5?.019f:-.019f),u*.004f,up*.018f,frame);
        }
        ++i;
    }
    face(m,center+n*.002f-up*.016f,u*.011f,up*.004f,frame);
}

void wheel(Mesh& m,V c,float side){
    V n=X*side;
    rubber(m,c,.079f,.269f,.154f,28);
    m.tube(c-n*.065f,c+n*.056f,.159f,.161f,steel,20,true);
    V dish=c+n*.066f;
    m.ring(dish,.155f,.023f,salt,24,n);
    m.ring(dish+n*.002f,.161f,.007f,chrome,24,n);
    m.tube(dish-n*.012f,dish+n*.006f,.112f,.095f,salt,16,true);
    m.tube(dish,dish+n*.018f,.05f,.041f,steel,10,true);
    for(int j=0;j<8;++j){
        float a=tau*(j+.5f)/8;
        V ray{0,std::cos(a),std::sin(a)};
        V p=dish-n*.009f+ray*.126f;
        m.tube(p,p+n*.003f,.022f,.020f,frame,7,true);
        if(j%2)continue;
        V bolt=dish+ray*.067f+n*.006f;
        m.tube(bolt,bolt+n*.013f,.014f,.012f,chrome,6,true);
    }
    m.ring(c+n*.078f,.201f,.004f,tread,28,n);
}

void chassis(Mesh& m){
    contact(m,{0,-.03f},.898f,2.04f,.84f);
    m.box({0,1.001f,.426f},{1.034f,1.264f,.422f},frame);
    m.box({0,-.256f,.426f},{.942f,.994f,.29f},steel);
    m.box({0,-.981f,.451f},{1.019f,.913f,.173f},soot);
    for(float s:{-1.f,1.f}){
        m.box({s*.393f,-.041f,.354f},{.064f,3.102f,.154f},frame);
        m.box({s*.524f,-.32f,.357f},{.147f,.488f,.226f},steel);
        for(float y:{-.51f,-.14f})m.box({s*.524f,y,.357f},{.158f,.023f,.237f},frame);
        m.box({s*.622f,-1.386f,.233f},{.195f,.027f,.286f},seal);
        for(float y:{1.065f,-1.053f}){
            V axle{0,y,.269f};
            V c=axle+X*(s*.619f);
            m.line(axle,c,.05f,frame,8);
            wheel(m,c,s);
            guard(m,c,.098f,.3f,-.11f,pi+.11f,steel,12);
        }
        // Front wheel opening cut into the cab skirt, with a rolled lip.
        V c{s*.718f,1.065f,.269f};
        V last=Y;
        for(int j=1;j<=14;++j){
            float a=pi*j/14;
            V r{0,std::cos(a),std::sin(a)};
            V p=c+last*.344f,q=c+r*.344f;
            V a0{p.x,p.y,.651f},a1{q.x,q.y,.651f};
            V lip=X*(s*.015f),b=c+last*.315f+lip,d=c+r*.315f+lip;
            if(s>0){
                m.quad(p,a0,a1,q,enamel);
                m.quad(b,p,q,d,salt);
            }else{
                m.quad(p,q,a1,a0,enamel);
                m.quad(b,d,q,p,salt);
            }
            last=r;
        }
        m.box({s*.609f,.537f,.472f},{.218f,.368f,.358f},salt);
        m.box({s*.609f,1.514f,.493f},{.218f,.21f,.316f},enamel);
        m.box({s*.702f,.554f,.301f},{.067f,.393f,.048f},steel);
        m.box({s*.712f,.547f,.329f},{.049f,.355f,.014f},nickel);
    }
    m.tube({-.42f,-.747f,.217f},{-.42f,-1.482f,.217f},.063f,.063f,steel,8,true);
    m.tube({-.42f,-1.453f,.217f},{-.42f,-1.658f,.191f},.03f,.03f,frame,9,false);
    m.tube({-.42f,-1.654f,.192f},{-.42f,-1.662f,.19f},.024f,.024f,soot,8,true);
}

// The shared material is opaque. Give the laminated glass a dark lower
// interior and a narrow cool horizon reflection on the actual raked plane.
void window(Mesh& m,V a,V b,V c,V d,bool dusk){
    V n=unit(cross(b-a,d-a));
    auto point=[&](float s,float t,float h){
        return mix(mix(a,b,s),mix(d,c,s),t)+n*h;
    };
    m.quad(a,b,c,d,seal);
    Paint low=dusk?shade(clear,.52f):clear;
    Paint high=dusk?Paint(0x574954,.037f,.81f,S::Glass):sky;
    float y=.042f;
    Paint previous=shade(low,.65f);
    for(auto row:{std::pair{.146f,low},std::pair{.52f,shade(low,1.19f)},
                  std::pair{.71f,high},std::pair{.95f,shade(high,.68f)}}){
        auto first=m.v.size();
        m.quad(point(.024f,y,.003f),point(.976f,y,.003f),point(.976f,row.first,.003f),
               point(.024f,row.first,.003f),previous);
        m.v[first+2].ink=m.v[first+3].ink=row.second;
        previous=row.second;y=row.first;
    }
    for(float s:{.116f,.226f}){
        float w=s<.2f?.096f:.018f;
        auto first=m.v.size();
        m.quad(point(s,.19f,.005f),point(s+w,.21f,.005f),point(s+w+.241f,.944f,.005f),
               point(s+.241f,.944f,.005f),shade(low,1.21f));
        m.v[first+2].ink=m.v[first+3].ink=shade(high,s<.2f?.84f:.94f);
    }
    m.line(point(.02f,.026f,.007f),point(.98f,.026f,.007f),.006f,steel,4);
}

void cab(Mesh& m,bool dusk){
    press(m,enamel,{{.651f,.718f,.354f,1.624f,.074f,.82f},
                    {.717f,.718f,.354f,1.646f,.085f,.94f},
                    {.985f,.718f,.354f,1.646f,.085f},
                    {1.034f,.714f,.355f,1.631f,.076f,.97f},
                    {1.677f,.687f,.371f,1.447f,.068f,.93f}});
    press(m,enamel,{{1.678f,.69f,.361f,1.463f,.069f,.69f},
                    {1.701f,.707f,.347f,1.484f,.083f,1.02f},
                    {1.749f,.686f,.362f,1.463f,.091f},
                    {1.784f,.608f,.414f,1.399f,.113f,1.035f}});
    // Roof seam and shallow pressings.
    for(float x:{-.42f,-.21f,0.f,.21f,.42f})
        m.box({x,.899f,1.785f},{.033f,.74f,.011f},shade(enamel,.95f));

    window(m,{.63f,1.637f,1.038f},{-.63f,1.637f,1.038f},
             {-.604f,1.459f,1.656f},{.604f,1.459f,1.656f},dusk);
    window(m,{-.496f,.348f,1.11f},{.496f,.348f,1.11f},
             {.476f,.36f,1.612f},{-.476f,.36f,1.612f},dusk);
    // Dim dash and upper arc of the wheel, just behind the wipers on
    // the right-hand side. Match the gradient and rake of the glass.
    Paint interior=shade(clear,dusk?.33f:.69f);
    V edge{0,-.178f,.618f};
    auto behind=[&](float x,float t){return V{x,1.647f,1.038f}+edge*t;};
    m.quad(behind(.594f,.048f),behind(-.594f,.048f),
           behind(-.563f,.123f),behind(.548f,.135f),interior);
    for(int j=0;j<12;++j){
        float a=pi*j/12,b=pi*(j+1)/12;
        auto arc=[&](float angle,float r){return behind(.283f+r*std::cos(angle),.125f+.61f*r*std::sin(angle));};
        m.quad(arc(b,.164f),arc(a,.164f),arc(a,.141f),arc(b,.141f),interior);
    }
    V latch{0,1.493f,1.569f};
    // A rear-view mirror in silhouette at the upper edge of the glass.
    m.box(latch,{.211f,.025f,.066f},frame);
    m.line(latch,latch+V{0,-.031f,.09f},.009f,seal,5);
    for(float s:{-1.f,1.f}){
        V n=X*s;
        V a{s*.721f,.509f,1.044f},b{s*.721f,1.537f,1.044f};
        V c{s*.695f,1.361f,1.625f},d{s*.695f,.515f,1.625f};
        if(s>0)window(m,a,b,c,d,dusk);
        else window(m,b,a,d,c,dusk);
        m.line({s*.727f,1.281f,1.06f},{s*.701f,1.269f,1.613f},.013f,frame,5);
        m.line({s*.708f,.484f,1.658f},{s*.708f,1.362f,1.658f},.016f,nickel,5);
        // Inset door returns, weather channel, pull, lock and shoulder line.
        rod(m,{{s*.72f,.437f,.312f},{s*.72f,.437f,1.032f},{s*.693f,.457f,1.66f}},.004f,frame);
        m.line({s*.721f,1.522f,.361f},{s*.721f,1.522f,.99f},.004f,steel,4);
        face(m,{s*.719f,.977f,.711f},Y*(s*.516f),up*.032f,shade(sea,.95f));
        face(m,{s*.72f,.977f,.756f},Y*(s*.516f),up*.007f,shade(sea,1.3f));
        m.box({s*.721f,.623f,.916f},{.015f,.187f,.052f},seal);
        m.box({s*.734f,.623f,.924f},{.027f,.154f,.02f},nickel);
        m.tube({s*.715f,.615f,.858f},{s*.726f,.615f,.858f},.015f,.012f,steel,8,true);
        m.box({s*.725f,1.479f,.842f},{.021f,.081f,.035f},amber);
        // Folded mirror stalk and glass on the actual rear-facing side.
        V mount{s*.721f,1.47f,1.089f},mirror{s*.866f,1.48f,1.278f};
        rod(m,{mount,mount+n*.116f+up*.034f,mirror},.016f,seal,6);
        m.box(mirror,{.132f,.063f,.195f},seal);
        m.box(mirror+Y*.021f,{.108f,.052f,.171f},frame);
        face(m,mirror-Y*.033f,X*.056f,up*.086f,sky);
        face(m,mirror-Y*.034f-up*.054f,X*.056f,up*.03f,clear);
        // Arms lie on the raked pane and the blades sit slightly proud.
        float x=s*.282f;
        V pivot{x+.033f,1.652f,1.039f},tip{x-.089f,1.626f,1.127f};
        m.tube(pivot-Y*.02f,pivot,.021f,.017f,frame,8,true);
        m.line(pivot,tip,.009f,steel,5);
        m.line({x-.276f,1.635f,1.11f},{x+.224f,1.621f,1.158f},.011f,seal,6);
    }
}

void nose(Mesh& m){
    press(m,salt,{{.303f,.673f,1.412f,1.639f,.058f,.71f},
                  {.353f,.728f,1.42f,1.691f,.067f},
                  {.498f,.729f,1.42f,1.691f,.067f},
                  {.536f,.713f,1.428f,1.665f,.082f,.92f}});
    m.box({0,1.58f,.566f},{1.372f,.128f,.181f},salt);
    m.box({0,1.648f,.59f},{1.32f,.023f,.106f},seal);
    face(m,{0,1.649f,.81f},-X*.362f,up*.096f,soot);
    for(int i=0;i<4;++i){
        m.box({0,1.657f,.742f+i*.049f},{.709f,.028f,.019f},i==3?nickel:steel);
        m.box({0,1.659f,.553f+i*.021f},{.937f,.014f,.008f},steel);
    }
    for(float s:{-1.f,1.f}){
        V c{s*.499f,1.653f,.807f};
        m.box(c,{.273f,.038f,.179f},frame);
        m.box(c+Y*.021f,{.262f,.039f,.158f},nickel);
        face(m,c+Y*.042f,-X*.122f,up*.067f,prism);
        face(m,c+Y*.043f+up*.034f,-X*.122f,up*.017f,chrome);
        for(int j=-3;j<=3;++j)
            face(m,c+Y*.045f+X*(j*.028f),-X*.004f,up*.061f,j%2?nickel:salt);
        m.box({s*.551f,1.674f,.607f},{.184f,.044f,.074f},amber);
        face(m,{s*.551f,1.698f,.621f},-X*.081f,up*.01f,{0xf0ae4c,0,.45f,S::Glass});
        m.box({s*.53f,1.692f,.422f},{.245f,.018f,.043f},frame);
        m.box({s*.576f,1.531f,.264f},{.071f,.071f,.092f},frame);
    }
    plate(m,{0,1.702f,.457f},1);
}

void crate(Mesh& m,V base,Paint p,bool open){
    constexpr float w=.298f,l=.279f,h=.267f;
    m.box(base+up*.017f,{2*w,2*l,.034f},shade(p,.71f));
    for(float s:{-1.f,1.f}){
        for(bool side:{true,false}){
            V n=(side?X:Y)*s,u=cross(up,n);
            float reach=side?w:l,half=side?l:w;
            V o=base+n*reach;
            m.obox(o+up*.124f,u*half,n*.01f,up*.112f,shade(p,.86f));
            for(float z:{.038f,.213f,h-.009f})
                m.obox(o+up*z,u*(half+.019f),n*.023f,up*.012f,p);
            for(int j=-2;j<=2;++j)
                m.obox(o+up*.129f+u*(j*half*.465f),u*.009f,n*.022f,up*.107f,p);
            face(m,o+up*.178f+n*.012f,u*.084f,up*.019f,shade(p,.37f));
            for(int j=-4;j<4;++j)
                face(m,o+up*.105f+n*.012f+u*((j+.5f)*.069f),u*.013f,up*.036f,shade(p,.57f));
        }
    }
    if(!open)return;
    // Slivered ice and three small silver fish in the top sorting tray.
    m.box(base+up*.187f,{.573f,.535f,.041f},shade(ice,.9f));
    Rand r{314648};
    for(int i=0;i<28;++i){
        V p0=base+V{r.real(-.255f,.255f),r.real(-.248f,.25f),.217f};
        m.box(p0,{.054f,.056f,r.real(.024f,.066f)},shade(prism,r.real(.81f,1.f)),r.real(0,pi));
    }
    for(int j=-1;j<=1;++j){
        V belly=base+V{j*.159f,.019f,.247f};
        float a=j*.148f;
        V dir=fwd(a),across=right(a);
        m.ball(belly,{.046f,.184f,.043f},nickel,9,5,a);
        m.ball(belly+up*.024f,{.026f,.16f,.025f},clear,8,4,a);
        m.tri(belly-dir*.122f,belly-dir*.266f-across*.06f,belly-dir*.252f+across*.071f,steel);
        m.ball(belly+dir*.146f+up*.029f,{.012f,.011f,.009f},seal,5,3);
    }
}

void cooler(Mesh& m,V base,bool courier){
    Paint finish=courier?salt:ice;
    float w=courier?.237f:.303f,d=courier?.214f:.293f,h=courier?.369f:.228f;
    m.box(base+up*(h*.461f),{w*2,d*2,h*.922f},finish);
    m.box(base+up*(h*.918f),{w*2+.006f,d*2+.006f,.018f},courier?seal:steel);
    m.box(base+up*h,{w*2+.016f,d*2+.016f,h*.12f},courier?enamel:ice);
    for(float s:{-1.f,1.f}){
        V center=base+X*(s*(w+.004f))+up*(h*.65f);
        face(m,center,Y*(s*.088f),up*.024f,courier?frame:shade(ice,.65f));
        m.box(center+up*.016f,{.023f,.197f,.021f},courier?nickel:ice);
        m.box(base+Y*(s*d*.58f)+up*(h*.52f),{w*2+.01f,.021f,h*.981f},courier?red:honey);
        m.box(base+Y*(s*d*.58f)+up*(h*1.07f),{w*2+.01f,.025f,.009f},courier?red:honey);
    }
    if(courier){
        m.box(base+V{0,-d-.008f,h*.894f},{.082f,.025f,.072f},steel);
        m.box(base+V{0,-d-.027f,h*.903f},{.071f,.018f,.051f},nickel);
        face(m,base+V{0,-d-.004f,.099f},X*(w*.92f),up*.029f,red);
        for(float s:{-1.f,1.f})
            face(m,base+V{s*.127f,-d-.006f,.099f},X*.04f,up*.022f,prism);
    }
}

void bed(Mesh& m){
    m.box({0,-.686f,.555f},{1.41f,1.999f,.117f},steel);
    m.box({0,-.682f,.627f},{1.39f,1.96f,.034f},shade(salt,.81f));
    for(int i=-7;i<=7;++i)m.box({i*.082f,-.687f,.644f},{.041f,1.943f,.012f},salt);
    for(float s:{-1.f,1.f}){
        V rib{s*.69f,-.689f,.794f};
        m.box(rib,{.046f,1.981f,.361f},enamel);
        for(float h:{.645f,.798f,.969f})
            m.box({s*.713f,-.689f,h},{.04f,1.976f,.028f},h>.96f?nickel:salt);
        for(int j=0;j<4;++j){
            V hinge{s*.713f,.207f-.594f*j,.616f};
            m.box(hinge,{.034f,.086f,.132f},steel);
            m.tube(hinge-Y*.073f,hinge+Y*.073f,.025f,.025f,nickel,7,true);
            m.tube(hinge+up*.049f,hinge+up*.049f+X*(s*.027f),.009f,.009f,chrome,6,true);
            V hook=hinge+V{s*.018f,-.085f,-.066f};
            rod(m,{hook-X*(s*.034f),hook,hook+V{s*.032f,0,-.042f},hook+V{s*.057f,0,-.024f}},.01f,rust);
        }
        // Cab protection frame, joints and a return for the load rope.
        m.box({s*.631f,.284f,1.195f},{.054f,.046f,1.09f},salt);
        m.box({s*.298f,.284f,1.363f},{.026f,.028f,.694f},steel);
        m.line({s*.629f,.284f,1.16f},{s*.627f,.047f,.981f},.016f,nickel,6);
        m.box({s*.67f,-1.596f,.847f},{.108f,.094f,.227f},nickel);
        m.box({s*.717f,-1.564f,.925f},{.04f,.153f,.038f},frame);
        m.box({s*.502f,-1.644f,.443f},{.317f,.074f,.134f},seal);
        for(int i=0;i<3;++i){
            Paint lens=i==2?amber:i==1?stop:prism;
            V light{s*(.412f+i*.094f),-1.686f,.442f};
            m.box(light,{.089f,.027f,.104f},lens);
            for(int j=-1;j<=1;++j)face(m,light-Y*.015f+up*(j*.026f),X*.042f,up*.006f,shade(lens,1.22f));
        }
        m.box({s*.506f,-1.677f,.743f},{.164f,.032f,.044f},stop);
    }
    m.box({0,.284f,1.72f},{1.32f,.052f,.046f},enamel);
    m.box({0,.284f,1.021f},{1.322f,.045f,.071f},salt);
    m.box({0,-1.646f,.793f},{1.369f,.061f,.362f},enamel);
    for(float z:{.638f,.832f,.967f})m.box({0,-1.669f,z},{1.406f,.053f,.027f},salt);
    for(float s:{-1.f,1.f}){
        V p{s*.469f,-1.677f,.639f};
        m.box(p,{.079f,.035f,.131f},steel);
        m.tube(p-X*.072f,p+X*.072f,.023f,.023f,nickel,7,true);
        for(float z:{-.046f,.046f})m.tube(p+up*z,p+up*z-Y*.024f,.009f,.009f,chrome,6,true);
    }
    m.box({0,-1.611f,.318f},{1.401f,.116f,.081f},steel);
    m.box({0,-1.619f,.433f},{.453f,.093f,.184f},frame);
    plate(m,{0,-1.675f,.441f},-1);
    constexpr Paint blue{0x2d6e8f,0,.27f,S::Rubber},ochre{0xb78545,0,.25f,S::Rubber};
    for(int i=0;i<3;++i){
        for(float s:{-1.f,1.f}){
            V base{s*.326f,-.064f-i*.621f,.652f};
            if(i==1&&s<0){
                cooler(m,base,false);
                cooler(m,base+up*.25f,false);
                continue;
            }
            crate(m,base,i==0?blue:ochre,false);
            if(i==0){
                crate(m,base+up*.267f,blue,false);
                crate(m,base+up*.534f,s<0?blue:ochre,false);
            }
            if(i==1&&s>0)crate(m,base+up*.267f,blue,true);
            if(i==2)cooler(m,base+up*.267f,false);
        }
    }
    for(float s:{-1.f,1.f}){
        V knot{s*.76f,.109f,.52f};
        rod(m,{knot,{s*.747f,.071f,.968f},{s*.649f,.006f,1.47f},
               {s*.641f,-.278f,1.47f},{s*.741f,-.487f,.975f},{s*.773f,-.478f,.519f}},.013f,honey);
        cable(m,knot,knot+V{s*.039f,-.082f,-.18f},knot-Y*.17f-up*.071f,.009f,honey);
        m.ball(knot,{.033f,.038f,.024f},honey,6,4);
    }
    m.line({-.646f,.006f,1.463f},{.646f,.006f,1.463f},.012f,honey,6);
    m.line({-.646f,-.278f,1.463f},{.646f,-.278f,1.463f},.012f,honey,6);
}

void truck(Mesh& m,bool dusk){
    chassis(m);
    cab(m,dusk);
    nose(m);
    bed(m);
    // Salt bloom gathers below gate hardware and along the folded seams.
    Rand wear{8033};
    for(float s:{-1.f,1.f}){
        for(int i=0;i<64;++i){
            float y=wear.real(-1.578f,.188f),z=i%2?.949f:.678f;
            V p{s*.715f,y,z+wear.real(-.014f,.015f)};
            V dx=Y*(s*wear.real(.003f,.021f));
            m.tri(p-dx,p-up*wear.real(.009f,.051f),p+dx,i%3?shade(salt,.79f):rust);
        }
        for(int i=0;i<37;++i){
            V p{s*.721f,wear.real(.466f,1.504f),wear.real(.668f,.841f)};
            V dx=Y*(s*wear.real(.004f,.022f));
            m.tri(p-dx,p-up*wear.real(.002f,.009f),p+dx,i%4?shade(salt,.91f):rust);
        }
    }
}

// Both deliveries and shopping trips use a step-through frame, a narrow
// steering head and a two-legged centre stand. The controls share cable runs.
void controls(Mesh& m,V center,float reach,float sweep,bool powered){
    for(float s:{-1.f,1.f}){
        V n=X*s;
        V bent=center+n*(reach*.58f)+up*.012f;
        V grip=center+n*(reach-.116f)-Y*(sweep*.72f)+up*.019f;
        V end=center+n*reach-Y*sweep+up*.014f;
        rod(m,{center,bent,grip,end},powered?.016f:.012f,chrome,7);
        m.tube(grip,end,.019f,.021f,powered?seal:saddle,7,true);
        m.tube(end,end+n*.008f,.023f,.021f,nickel,7,true);
        m.tube(grip-n*.029f,grip,.025f,.026f,frame,6,true);
        V lever=grip-n*.009f+Y*.023f;
        rod(m,{lever,grip+Y*.055f,end+Y*.061f-n*.022f},.005f,nickel,5);
        cable(m,lever,bent+V{s*.04f,.19f,-.09f},center+V{s*.041f,.039f,-.223f},.0045f);
        if(powered){
            V mirror=grip+n*.067f+V{0,.066f,.184f};
            rod(m,{grip,grip+V{0,.053f,.113f},mirror},.008f,chrome);
            m.ball(mirror,{.063f,.026f,.046f},seal,9,5);
            m.tube(mirror-Y*.017f,mirror-Y*.028f,.04f,.039f,sky,10,true);
        }
    }
}

void stand(Mesh& m,V hinge,float spread,float offset,float gauge){
    for(float s:{-1.f,1.f}){
        V foot{spread*s,hinge.y+offset,gauge};
        m.line(hinge+X*(s*spread*.51f),foot,gauge,frame,5);
        m.box(foot,{gauge*3,gauge*6,gauge*2},steel);
        contact(m,foot,gauge*4,gauge*6,.84f,.005f);
    }
    m.line(hinge-X*spread*.65f,hinge+X*spread*.65f,gauge*1.4f,steel,6);
}

void courierWheel(Mesh& m,V c,bool front){
    rubber(m,c,.053f,.225f,.132f,24);
    m.tube(c-X*.039f,c+X*.039f,.134f,.134f,frame,18,true);
    for(float s:{-1.f,1.f}){
        V n=X*s;
        V center=c+n*.042f;
        m.ring(center,.127f,.019f,nickel,20,n);
        m.ring(center+n*.001f,.114f,.011f,steel,20,n);
        for(int j=0;j<5;++j){
            float a=j*tau/5;
            V r{0,std::cos(a),std::sin(a)},t=cross(n,r);
            m.quad(center+r*.041f-t*.019f,center+r*.118f-t*.008f,
                   center+r*.118f+t*.018f,center+r*.041f+t*.015f,nickel);
        }
        V cover=c+n*.059f;
        m.tube(c+n*.035f,cover,.069f,.057f,steel,10,true);
        m.tube(cover,cover+n*.034f,.019f,.014f,nickel,7,true);
        for(int j=0;j<4;++j){
            float a=(j+.5f)*pi*.5f;
            V bolt=cover+V{0,std::cos(a),std::sin(a)}*.041f;
            m.tube(bolt,bolt+n*.007f,.009f,.008f,chrome,5,true);
        }
    }
    guard(m,c,.078f,.254f,front?.49f:.093f,front?2.93f:3.28f,front?red:frame,15);
}

void scooter(Mesh& m){
    V rear{0,-.581f,.225f},front{0,.592f,.225f};
    contact(m,{0,-.081f},.281f,.954f,.83f);
    courierWheel(m,rear,false);
    courierWheel(m,front,true);
    // Belt housing, shock bushings and muffler heat shield.
    m.box({0,-.27f,.243f},{.29f,.361f,.211f},frame);
    for(float s:{-1.f,1.f}){
        V axle=rear+X*(s*.103f),mount{s*.141f,-.384f,.589f};
        m.line(axle,{s*.108f,-.24f,.21f},.039f,steel,7);
        m.tube(axle,mount,.019f,.018f,nickel,7,false);
        m.tube(mix(axle,mount,.28f),mix(axle,mount,.83f),.029f,.027f,frame,7,true);
        for(int i=0;i<6;++i){
            V q=mix(axle,mount,.36f+.077f*i);
            m.tube(q,q+(mount-axle)*.028f,.035f,.035f,steel,7,false);
        }
        V hub=front+X*(s*.077f),head{s*.057f,.44f,.853f};
        m.tube(hub,mix(hub,head,.43f),.026f,.024f,steel,7,true);
        m.line(mix(hub,head,.41f),head,.016f,chrome,7);
        m.tube(hub-X*(s*.013f),hub+X*(s*.028f),.025f,.018f,nickel,7,true);
    }
    m.tube({.152f,-.372f,.195f},{.152f,-.771f,.29f},.052f,.061f,frame,9,true);
    m.tube({.152f,-.768f,.291f},{.152f,-.823f,.306f},.025f,.022f,seal,8,false);
    m.line({.197f,-.42f,.214f},{.2f,-.736f,.29f},.027f,nickel,6);
    m.box({-.122f,-.412f,.219f},{.106f,.382f,.116f},steel);
    for(float y:{-.579f,-.237f})
        m.tube({-.142f,y,.221f},{-.182f,y,.221f},.078f,.061f,steel,10,true);
    stand(m,{0,-.151f,.21f},.152f,-.088f,.013f);
    // The deck runs through to a continuous, flared leg shield.
    press(m,red,{{.161f,.12f,-.261f,.316f,.043f,.57f},{.215f,.183f,-.279f,.362f,.056f},
                 {.266f,.185f,-.253f,.341f,.049f,.91f}});
    m.box({0,.116f,.276f},{.321f,.406f,.026f},tire);
    for(int i=-3;i<=3;++i)m.box({i*.037f,.113f,.291f},{.016f,.348f,.007f},tread);
    press(m,red,{{.254f,.151f,-.399f,-.035f,.047f,.62f},
                 {.378f,.18f,-.449f,-.054f,.06f,.88f},
                 {.502f,.208f,-.702f,-.086f,.069f},
                 {.621f,.187f,-.659f,-.119f,.081f},
                 {.663f,.147f,-.602f,-.14f,.094f,.84f}});
    press(m,red,{{.253f,.156f,.264f,.34f,.029f,.79f},
                 {.412f,.205f,.341f,.434f,.034f},
                 {.554f,.223f,.376f,.522f,.044f},
                 {.776f,.179f,.352f,.503f,.056f},
                 {.876f,.091f,.341f,.481f,.061f,.86f}});
    press(m,saddle,{{.642f,.139f,-.571f,-.112f,.069f,.59f},
                    {.671f,.164f,-.553f,-.091f,.079f,.88f},
                    {.749f,.158f,-.552f,-.094f,.075f},
                    {.781f,.133f,-.516f,-.128f,.083f,1.23f}});
    for(float s:{-1.f,1.f}){
        face(m,{s*.2085f,-.38f,.507f},Y*(s*.223f),up*.009f,chrome);
        for(int j=0;j<4;++j){
            float y=-.535f+j*.035f;
            m.line({s*.204f,y,.542f},{s*.192f,y+.02f,.598f},.007f,frame,5);
        }
        m.line({s*.162f,-.461f,.724f},{s*.162f,-.178f,.724f},.003f,honey,4);
        m.line({s*.172f,-.214f,.377f},{s*.178f,-.445f,.399f},.006f,nickel,4);
        rod(m,{{s*.163f,.266f,.251f},{s*.206f,.34f,.412f},{s*.224f,.376f,.555f},
               {s*.18f,.352f,.779f},{s*.091f,.341f,.876f}},.006f,chrome,5);
    }
    // Steerer, headlamp, flanking indicators and a gauge in the cowl.
    V handle{0,.363f,.972f};
    m.line({0,.456f,.628f},handle,.046f,frame,8);
    m.tube({0,.407f,.852f},{0,.392f,.922f},.072f,.062f,steel,8,true);
    controls(m,handle,.322f,.078f,true);
    press(m,red,{{.901f,.083f,.321f,.513f,.055f,.71f},
                 {.963f,.129f,.292f,.529f,.048f},
                 {1.042f,.107f,.316f,.516f,.056f}});
    m.tube({0,.384f,1.038f},{0,.378f,1.061f},.056f,.051f,seal,12,true);
    m.tube({0,.378f,1.06f},{0,.376f,1.065f},.042f,.042f,clear,12,true);
    m.tube({0,.494f,.977f},{0,.537f,.977f},.092f,.093f,chrome,16,true);
    m.tube({0,.532f,.977f},{0,.554f,.977f},.081f,.074f,prism,16,true);
    for(int i=-3;i<=3;++i){
        float z=std::sqrt(.071f*.071f-sq(i*.018f));
        face(m,{i*.018f,.555f,.977f},-X*.002f,up*z,shade(prism,.86f));
    }
    for(float s:{-1.f,1.f}){
        V bulb{s*.167f,.482f,.939f};
        m.line({0,.468f,.951f},bulb,.014f,steel);
        m.ball(bulb,{.039f,.039f,.024f},amber,8,4);
        m.ball({s*.116f,-.804f,.586f},{.034f,.042f,.027f},amber,8,4);
        rod(m,{{s*.134f,-.48f,.556f},{s*.157f,-.745f,.667f},{s*.157f,-.942f,.667f}},.013f,steel);
        m.line({s*.119f,-.542f,.479f},{s*.157f,-.892f,.666f},.012f,nickel);
    }
    m.box({0,-.782f,.682f},{.386f,.419f,.029f},frame);
    m.box({0,-.763f,.577f},{.236f,.117f,.114f},frame);
    m.box({0,-.829f,.595f},{.143f,.051f,.076f},stop);
    m.box({0,-.837f,.49f},{.176f,.015f,.091f},salt);
    face(m,{0,-.846f,.491f},X*.056f,up*.012f,frame);
    cooler(m,{0,-.795f,.699f},true);
    Rand wear{611};
    for(float s:{-1.f,1.f}){
        for(int i=0;i<16;++i){
            V p{s*.238f,wear.real(-.989f,-.606f),wear.real(.714f,.767f)};
            V dx=Y*(s*wear.real(.004f,.014f));
            m.tri(p-dx,p-up*wear.real(.002f,.014f),p+dx,i%3?shade(salt,.78f):rust);
        }
        m.box({s*.124f,-1.012f,.974f},{.083f,.006f,.037f},ice);
    }
}

void spokeWheel(Mesh& m,V c){
    rubber(m,c,.019f,.332f,.298f,32,true);
    m.tube(c-X*.061f,c+X*.061f,.024f,.024f,nickel,9,true);
    for(float s:{-1.f,1.f}){
        V n=X*s;
        m.ring(c+n*.014f,.294f,.017f,nickel,32,n);
        m.ring(c+n*.019f,.307f,.004f,shade(salt,.84f),32,n);
        m.tube(c+n*.028f,c+n*.038f,.036f,.036f,steel,9,true);
        m.tube(c+n*.058f,c+n*.071f,.014f,.012f,chrome,6,true);
        for(int j=0;j<14;++j){
            float a=(j+(s>0?.5f:0))*tau/14;
            float b=a+(j%2?.48f:-.48f);
            V hub=c+n*.033f+V{0,std::cos(b),std::sin(b)}*.028f;
            V rim=c+n*.004f+V{0,std::cos(a),std::sin(a)}*.295f;
            m.line(hub,rim,.0018f,nickel,3);
        }
    }
    for(int j=0;j<32;++j){
        float a=j*tau/32,b=(j+1)*tau/32;
        V r0=c+V{0,std::cos(a),std::sin(a)}*.286f;
        V r1=c+V{0,std::cos(b),std::sin(b)}*.286f;
        m.quad(r1-X*.014f,r0-X*.014f,r0+X*.014f,r1+X*.014f,steel);
    }
    V cat=c+Y*.19f+up*.096f;
    m.box(cat,{.018f,.034f,.073f},amber);
}

void basket(Mesh& m){
    // True open wirework. A tapered basket sits on a fork-mounted rack,
    // with both lower stays landing on the axle nuts.
    Section low{.731f,.141f,.489f,.737f,.029f};
    Section high{.984f,.187f,.442f,.79f,.046f};
    auto base=outline(low),lip=outline(high);
    for(int i=0;i<12;++i){
        int k=(i+1)%12;
        int spacing=i%3==2?9:1;
        for(int j=0;j<spacing;++j){
            float t=float(j)/spacing;
            m.line(mix(base[i],base[k],t),mix(lip[i],lip[k],t),.002f,steel,3);
        }
        for(int j=0;j<=6;++j){
            float t=float(j)/6;
            m.line(mix(base[i],lip[i],t),mix(base[k],lip[k],t),
                   j==6?.005f:j==0?.004f:.002f,j==6?nickel:steel,4);
        }
    }
    for(int j=-4;j<=4;++j){
        m.line({j*.028f,.493f,.731f},{j*.028f,.733f,.731f},.002f,frame,3);
        m.line({-.136f,.613f+j*.024f,.731f},{.136f,.613f+j*.024f,.731f},.002f,frame,3);
    }
    for(float s:{-1.f,1.f}){
        V mount{s*.053f,.539f,.332f};
        rod(m,{mount,{s*.059f,.629f,.716f},{s*.061f,.724f,.724f},
               {s*.061f,.414f,.722f},{s*.036f,.387f,.771f}},.005f,nickel,5);
        m.box({s*.052f,.621f,.723f},{.021f,.121f,.011f},steel);
    }
    // Small dynamo lamp below the lip.
    m.line({0,.654f,.722f},{0,.737f,.659f},.009f,frame,5);
    m.tube({0,.715f,.66f},{0,.792f,.66f},.022f,.041f,chrome,10,true);
    m.tube({0,.79f,.66f},{0,.799f,.66f},.036f,.033f,prism,10,true);
}

void crankset(Mesh& m,V pivot,V rear){
    V center=pivot+X*.076f;
    V cog=rear+X*.076f;
    m.line(pivot-X*.113f,pivot+X*.113f,.021f,steel,8);
    m.tube(center-X*.009f,center+X*.009f,.097f,.097f,sea,16,true);
    m.tube(cog-X*.007f,cog+X*.007f,.053f,.053f,steel,12,true);
    m.ring(center+X*.01f,.087f,.009f,nickel,16,X);
    for(float s:{-1.f,1.f}){
        V angle{0,.106f,.123f};
        V root=pivot+X*(s*.109f),pin=root+angle*s;
        m.line(root,pin,.013f,nickel,6);
        m.tube(pin,pin+X*(s*.112f),.009f,.008f,steel,5,true);
        V pedal=pin+X*(s*.064f);
        m.box(pedal,{.089f,.069f,.024f},seal);
        m.box(pedal,{.075f,.074f,.012f},amber);
        m.line(center+up*(s*.091f),cog+up*(s*.049f),.006f,frame,4);
    }
    // Folded skirt guard, hung clear of both the crank and the lower chain.
    m.quad(cog+V{.013f,0,-.022f},center+V{.013f,0,.008f},
           center+V{.013f,0,.101f},cog+V{.013f,0,.061f},sea);
    m.line(center+V{.014f,0,.099f},cog+V{.014f,0,.06f},.006f,nickel);
    m.line(center+V{.015f,0,.067f},cog+V{.015f,0,.038f},.004f,salt);
}

void bicycle(Mesh& m){
    V rear{0,-.566f,.332f},front{0,.539f,.332f};
    V pivot{0,-.082f,.288f},post{0,-.208f,.784f};
    V lower{0,.406f,.643f},upper{0,.365f,.828f};
    contact(m,{0,-.054f},.202f,.919f,.53f);
    spokeWheel(m,rear);
    guard(m,rear,.031f,.35f,-.078f,pi+.19f,sea,20);
    m.tube(pivot,post,.021f,.017f,sea,8,true);
    m.tube(post,post+V{0,-.015f,.076f},.014f,.014f,chrome,7,true);
    m.tube(post-up*.031f,post,.021f,.021f,nickel,7,true);
    m.tube(lower,upper,.027f,.024f,sea,8,true);
    cable(m,pivot,{0,.291f,.335f},lower,.022f,sea,9);
    cable(m,{0,-.145f,.544f},{0,.199f,.412f},upper-up*.081f,.016f,sea,10);
    cable(m,{.014f,-.139f,.548f},{.014f,.199f,.416f},upper+V{.014f,0,-.077f},.0035f,salt,9);
    for(float s:{-1.f,1.f}){
        V hub=rear+X*(s*.052f);
        m.line(pivot+X*(s*.021f),hub,.012f,sea,6);
        m.line(hub,post-V{0,.008f,.048f},.011f,sea,6);
        m.line(hub,rear+V{s*.033f,-.35f,-.018f},.004f,nickel,4);
        // Luggage carrier and spring clamp.
        rod(m,{hub,{s*.066f,-.703f,.727f},{s*.065f,-.403f,.727f},
               {s*.016f,-.183f,.707f}},.007f,nickel,5);
        m.line({s*.031f,-.73f,.728f},{s*.031f,-.413f,.728f},.005f,steel,4);
        m.line({s*.034f,-.679f,.734f},{s*.034f,-.485f,.738f},.004f,chrome,4);
        V spring{s*.052f,-.26f,.789f};
        m.line(post+V{0,-.006f,.008f},spring,.009f,steel);
        m.tube(spring,spring+up*.049f,.016f,.019f,steel,6,true);
    }
    for(int j=0;j<5;++j)
        m.line({-.067f,-.718f+.076f*j,.726f},{.067f,-.718f+.076f*j,.726f},.005f,nickel,4);
    m.box({0,-.743f,.705f},{.104f,.022f,.058f},frame);
    m.box({0,-.761f,.705f},{.079f,.023f,.041f},stop);
    press(m,saddle,{{.823f,.073f,-.321f,-.156f,.044f,.69f},
                    {.866f,.096f,-.336f,-.138f,.063f,1.12f},
                    {.891f,.067f,-.319f,-.159f,.059f,1.24f}});
    m.ball({0,-.143f,.856f},{.047f,.091f,.031f},saddle,8,5);
    crankset(m,pivot,rear);
    stand(m,rear,.135f,-.074f,.009f);
    cable(m,upper+V{-.016f,0,-.07f},{-.027f,.119f,.438f},{-.016f,-.139f,.526f},.003f);
    V clampPoint{-.048f,-.344f,.591f};
    rod(m,{{-.016f,-.139f,.526f},{-.021f,-.179f,.676f},clampPoint},.003f,seal,4);
    for(float s:{-1.f,1.f}){
        V pad{s*.024f,-.37f,.55f};
        m.box(pad,{.017f,.037f,.018f},seal);
        m.line(pad,{s*.048f,clampPoint.y,clampPoint.z},.006f,nickel);
    }
    m.line(clampPoint,clampPoint+X*.096f,.005f,steel);

    auto steering=m.v.size();
    spokeWheel(m,front);
    guard(m,front,.03f,.349f,.671f,pi+.158f,sea,16);
    for(float s:{-1.f,1.f}){
        V nut=front+X*(s*.051f);
        rod(m,{nut,{s*.051f,.467f,.414f},{s*.042f,.412f,.639f},lower},.012f,sea,6);
        m.line(nut,front+V{s*.029f,-.349f,-.029f},.004f,nickel,4);
        m.line({s*.039f,.441f,.561f},{s*.04f,.5f,.644f},.006f,steel,4);
    }
    basket(m);
    V bar{0,.304f,1.031f};
    m.line(upper,bar,.016f,chrome,8);
    m.tube(upper-up*.024f,upper+up*.013f,.028f,.026f,nickel,8,true);
    controls(m,bar,.291f,.147f,false);
    for(float s:{-1.f,1.f})
        m.line(bar+V{s*.041f,.039f,-.223f},upper+V{s*.013f,0,-.019f},.004f,seal);
    m.ball({-.159f,.28f,1.077f},{.029f,.03f,.021f},chrome,9,4);
    m.line({-.163f,.275f,1.039f},{-.163f,.279f,1.068f},.006f,frame);
    cable(m,{.031f,.326f,.829f},{.077f,.328f,.669f},{.036f,.486f,.626f},.003f);
    // Small steering lock around the inclined stem. Rotate the fork, rack,
    // wire basket, cables, lamp and front contact patch together in plan.
    for(auto it=m.v.begin()+steering;it!=m.v.end();++it){
        it->p=upper+local(it->p-upper,.108f);
        it->n=local(it->n,.108f);
    }
}

} // namespace fleet

void parkFleet(Harbor& block){
    Mesh model;
    model.reserve(17000);
    // Each parked vehicle has one fitted collision volume. Derive its final
    // bounds from the posed mesh so steering and mirror tips stay covered.
    auto park=[&](V spot,float heading){
        auto& fixed=block.fixed;
        auto first=fixed.v.size();
        fixed.append(model,spot-up*.019f,heading);
        V lo=spot,hi=spot;
        for(auto it=fixed.v.begin()+first;it!=fixed.v.end();++it){
            const auto p=it->p;
            if(p.z<.005f)continue; // exclude painted contact shading
            lo.x=std::min(lo.x,p.x);lo.y=std::min(lo.y,p.y);
            hi.x=std::max(hi.x,p.x);hi.y=std::max(hi.y,p.y);
            hi.z=std::max(hi.z,p.z);
        }
        block.solids.push_back({(lo+hi)*.5f,(hi-lo)*.5f+V{.009f,.009f,.01f}});
        model.clear();
    };
    // Traffic keeps left. Keep the pedestrian loop and the zebra crossing
    // between Night Noodles and Highline clear of the delivery stop.
    fleet::truck(model,block.evening);
    park({-30.858f,2.765f},pi*.5f);
    fleet::scooter(model);
    park({-22.45f,-3.687f},-pi*.5f);
    fleet::bicycle(model);
    park({-23.19f,3.689f},pi*.5f);
}

} // namespace siraj
