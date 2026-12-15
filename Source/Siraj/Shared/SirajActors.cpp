#include "SirajActors.h"
#include "Captured.h"

#include <initializer_list>

namespace siraj {
namespace cast {

// All point construction and IK are in metres, in a right-handed +Y forward space.
// A single rigid transform at the end places the posed character in the scene.
struct Frame {
    V o{}, x{1,0,0}, y{0,1,0}, z{0,0,1};
    V dir(V p) const { return x*p.x + y*p.y + z*p.z; }
    V point(V p) const { return o+dir(p); }
    V at(float a=0, float b=0, float c=0) const { return o + x*a + y*b + z*c; }
    Frame shifted(float a, float b, float c) const { return {at(a,b,c),x,y,z}; }
    Frame rotated(float heading, float pitch=0, float bank=0) const {
        V r=dir(right(heading)), f=dir(fwd(heading));
        V v=f*std::cos(pitch)+z*std::sin(pitch), u=cross(r,v);
        V w=r*std::cos(bank)-u*std::sin(bank);
        return {o,w,v,cross(w,v)};
    }
};

Frame axial(V base, V axis, V facing) {
    V z=unit(axis,up);
    V perpendicular=cross(facing,z);
    if (len2(perpendicular)<.00001f)
        perpendicular=cross(std::abs(z.z)>.8f ? V{0,1,0} : up,z);
    V x=unit(perpendicular);
    return {base,x,cross(z,x),z};
}

Paint tone(Paint p, float brightness) {
    p.color=p.color*brightness;
    return p;
}

float ramp(float t, float start, float end) {
    return smooth((t-start)/(end-start));
}

float accent(float t, float start, float peak, float end) {
    return ramp(t,start,peak)*ramp(t,end,peak);
}

// A short sequence of elliptical cross sections, optionally raked forward.
// The shell shares lighting normals along the skin, with hard normals at the cut edges.
struct Section {
    float h, w, d, offset=0, rake=0;
};

void loft(Mesh& m, const Frame& basis, Paint paint, int sides,
          std::initializer_list<Section> sections, bool caps=true, float circumference=0) {
    const auto start=uint32_t(m.v.size());
    const auto levelCount=int(sections.size());
    const auto stride=uint32_t(sides);
    const Section* rings=sections.begin();
    const bool unwrap=circumference>0;
    for (int side=0;side<sides+int(unwrap);++side) {
        float angle=tau*float(side%sides)/float(sides)-(unwrap ? pi*.5f : 0);
        float c=std::cos(angle),s=std::sin(angle);
        for (int j=0;j<levelCount;++j) {
            const Section& b=rings[j];
            const Section& lo=rings[j==0 ? j : j-1];
            const Section& hi=rings[j+1==levelCount ? j : j+1];
            V localPoint={c*b.w,s*b.d+b.offset,b.h+s*b.rake};
            V p=basis.o+basis.dir(localPoint);
            V around={-s*b.w,c*b.d,c*b.rake};
            V along={c*(hi.w-lo.w),s*(hi.d-lo.d)+hi.offset-lo.offset,
                     hi.h-lo.h+s*(hi.rake-lo.rake)};
            V normal=unit(cross(around,along)*1000,{c,s,0});
            V coordinates=unwrap ? V{circumference*float(side)/float(sides),b.h,0} : localPoint;
            m.v.push_back({p,basis.dir(normal),paint,coordinates,true,unwrap});
        }
    }
    const auto levels=uint32_t(levelCount);
    for (uint32_t i=0;i<stride;++i) {
        uint32_t a=start+i*levels,b=start+(i+1u)%(stride+uint32_t(unwrap))*levels;
        for (uint32_t j=1;j<levels;++j,++a,++b)
            m.idx.insert(m.idx.end(),{a,b,b+1,a,b+1,a+1});
    }
    if (!caps) return;
    for (int end=0;end<2;++end) {
        auto j=end ? levels-1u : 0u;
        V normal=unit(basis.z*rings[j].d-basis.y*rings[j].rake)*float(2*end-1);
        const auto edge=uint32_t(m.v.size());
        for (uint32_t i=0;i<stride;++i) {
            Vertex rim=m.v[start+i*levels+j];
            V plane=rim.p-basis.o;
            V uv=unwrap ? V{dot(plane,basis.x),dot(plane,basis.y),0} : rim.uvw;
            m.v.push_back({rim.p,normal,paint,uv,true,unwrap});
        }
        for (uint32_t i=1;i+1<stride;++i) {
            if (end) m.idx.insert(m.idx.end(),{edge,edge+i,edge+i+1});
            else m.idx.insert(m.idx.end(),{edge,edge+i+1,edge+i});
        }
    }
}

void seam(Mesh& m, Paint p, float width, std::initializer_list<V> points) {
    auto v=points.begin();
    for (auto next=v+1;next!=points.end();++next,++v)
        m.line(*v,*next,width,p,4);
}

struct Chain {
    V a,b,c;
};

// Law of cosines with a pole vector for knee/elbow direction. Clamping the
// reach just short of extension avoids elbow flips as a strike straightens.
Chain reach(V root, V target, V pole, float upper, float lower) {
    V aim=unit(target-root,-up);
    float distance=clamp(len(target-root),std::abs(upper-lower)+.002f,upper+lower-.001f);
    float along=(sq(upper)-sq(lower)+sq(distance))/(2*distance);
    V bend=pole-aim*dot(pole,aim);
    if (len2(bend)<.00001f) bend=cross(aim,std::abs(aim.z)<.7f ? up : V{0,1,0});
    V joint=root+aim*along+unit(bend)*std::sqrt(std::max(0.f,sq(upper)-sq(along)));
    return {root,joint,root+aim*distance};
}

Frame bone(V distal, V proximal, V lateral) {
    return axial(distal,proximal-distal,cross(proximal-distal,lateral));
}

void anchor(Mesh& m, size_t first, const Frame& frame,bool planar=false) {
    for (size_t j=first;j<m.v.size();++j) {
        Vertex& v=m.v[j];
        if (v.mapped) continue;
        V relative=v.p-frame.o;
        v.uvw={dot(relative,frame.x),dot(relative,frame.y),dot(relative,frame.z)};
        v.mapped=true;
        if (planar) {
            float x=std::abs(dot(v.n,frame.x)),y=std::abs(dot(v.n,frame.y)),z=std::abs(dot(v.n,frame.z));
            v.uvw={x>y && x>z ? v.uvw.y : v.uvw.x,z>std::max(x,y) ? v.uvw.y : v.uvw.z,0};
            v.explicitUV=true;
        }
    }
}

// One shared grid for a sculpt, a cloth panel and a skin strip. The first
// coordinate runs around the frame from the face toward the right ear. The
// second is height. Surface derivatives on the posed shape drive lighting.
struct Point {
    V xyz;
    Paint paint;
    V anchor;
    Point(V p,Paint material) : xyz(p),paint(material),anchor(p) {}
    Point(V p,Paint material,V uvw) : xyz(p),paint(material),anchor(uvw) {}
};

template<class SurfaceFn>
void patch(Mesh& m, const Frame& frame, int segments, int rows, bool wrapAround, SurfaceFn fn) {
    const uint32_t offset=uint32_t(m.v.size());
    const int width=segments+(wrapAround ? 0 : 1);
    for (int j=0;j<=rows;++j) {
        float v=float(j)/float(rows);
        for (int i=0;i<width;++i) {
            float u=float(i)/float(segments);
            Point result=fn(u,v);
            m.v.push_back({frame.point(result.xyz),{},result.paint,result.anchor,true});
        }
    }
    auto index=[=](int i,int j) { return offset+uint32_t(j*width+i); };
    for (int j=0;j<=rows;++j) {
        int lo=std::max(0,j-1),hi=std::min(rows,j+1);
        for (int i=0;i<width;++i) {
            int before=i>0 ? i-1 : wrapAround ? width-1 : 0;
            int after=i+1<width ? i+1 : wrapAround ? 0 : width-1;
            V du=m.v[index(after,j)].p-m.v[index(before,j)].p;
            V dv=m.v[index(i,hi)].p-m.v[index(i,lo)].p;
            auto a=index(i,j);
            m.v[a].n=unit(cross(dv,du)*1000000,frame.y);
            if (j<rows && i<segments) {
                uint32_t b=index(after,j),c=index(after,j+1),d=index(i,j+1);
                m.idx.insert(m.idx.end(),{a,d,c,a,c,b});
            }
        }
    }
}

// Unroll a limb or garment in rest-space metres. A duplicate meridian
// opposite the front carries the other U coordinate at the cut. Both copies
// have exactly the same position and share a smoothed lighting normal.
// This keeps the fabric weave stationary through any joint or camera turn.
template<class SurfaceFn>
void panel(Mesh& m,const Frame& basis,int segments,int rows,bool closed,V metres,SurfaceFn fn) {
    if (metres.x<=0) {
        patch(m,basis,segments,rows,closed,fn);
        return;
    }
    size_t first=m.v.size();
    patch(m,basis,segments,rows,false,[&](float u,float v) {
        float s=closed ? (u>=.5f ? u-.5f : u+.5f) : u;
        Point point=fn(s,v);
        point.anchor={metres.x*u,metres.y*v,0};
        return point;
    });
    for(size_t j=first;j<m.v.size();++j) m.v[j].explicitUV=true;
    if (closed) for(int row=0;row<=rows;++row) {
        size_t start=first+size_t(row*(segments+1));
        auto& a=m.v[start];auto& b=m.v[start+size_t(segments)];
        a.n=b.n=unit(a.n+b.n,a.n);
    }
}

void ellipsoid(Mesh& m, const Frame& frame, V axes, Paint paint, int radial, int rows) {
    V uv=paint.surface==Surface::Skin ? V{pi*(axes.x+axes.y),pi*axes.z,0} : V{};
    panel(m,frame,radial,rows,true,uv,[=](float u,float v) {
        float a=tau*u,b=(v-.5f)*(pi-.025f);
        return Point{{axes.x*std::sin(a)*std::cos(b),axes.y*std::cos(a)*std::cos(b),
                      axes.z*std::sin(b)},paint};
    });
}

float bump(float a,float radius) {
    float q=a/radius;
    return std::exp(-q*q);
}

float bump2(float x,float z,float w,float h) {
    return std::exp(-sq(x/w)-sq(z/h));
}

Paint blend(Paint a, Paint b, float weight) {
    return {mix(a.color,b.color,weight),mix(a.glow,b.glow,weight),
            mix(a.gloss,b.gloss,weight),a.surface};
}

// A tapering lock of hair, shoelace or garment fold, with a moving frame
// normal so the cross section follows the curve rather than facing camera.
void sweep(Mesh& m, V start, V control, V end, V outward,
           float w, float d, Paint paint, int steps, int sides, float tip=.15f) {
    V uv=paint.surface==Surface::Skin ? V{pi*(w+d),.087f,0} : V{};
    panel(m,Frame{},sides,steps,true,uv,[=](float u,float t) {
        V low=mix(start,control,t),high=mix(control,end,t);
        V tangent=unit(high-low,up);
        V lateral=unit(cross(outward,tangent),{1,0,0});
        V normal=unit(cross(tangent,lateral),outward);
        float scale=(.87f+.22f*std::sin(pi*t))*mix(1.f,tip,t*t);
        V half=lateral*(w*std::sin(u*tau))+normal*(d*std::cos(u*tau));
        return Point{mix(low,high,t)+half*scale,paint,V{u*w*tau,t*len(end-start),0}};
    });
}

constexpr Paint ivory{0xf4e9cf,0,.075f,Surface::Fabric};
constexpr Paint rubber{0x14151b,0,.13f,Surface::Rubber};

enum class Cut { Crop, Quiff, Bun, Tousled, Shaved, Part, Crew, Curls, Sweep };
struct Look {
    uint32_t complexion, hair, shirt, pants, sash, binding;
    Cut cut;
    float height,bulk,shoulder,jaw,cheek,nose,stubble;
    int trim;
};

// Anatomical variation is independent of kit. Height is relative to a 1.81 m
// reference skeleton. Face widths and taper stay independent of body mass.
constexpr Look roster[]={
    // Daigo, Ren, Aya, Sota
    {0x7e6357,0x14151a,0x26292d,0x202328,0xd26529,0xd75716,Cut::Crop,1.f,1.035f,1.03f,1.026f,1.019f,1.095f,.681f,0},
    {0xbc8869,0x16151b,0x087d77,0xe3d8bf,0x194143,0xf3eacf,Cut::Quiff,1.021f,.939f,1.01f,.936f,.989f,.884f,.035f,1},
    {0xc48f71,0x261b20,0x7f2a39,0x302932,0xd7ae67,0xc25649,Cut::Bun,.926f,.813f,.861f,.838f,.935f,.81f,0,2},
    {0xbc8768,0x38271f,0xcdd2cc,0x27446a,0x365985,0xf3f0dc,Cut::Tousled,.98f,.89f,.949f,.875f,.953f,.928f,.02f,1},
    // Imai, Shun, Okabe, Luis, Kuroda
    {0x995f46,0x201919,0x672527,0x392328,0xe4aa50,0x2c2423,Cut::Shaved,.976f,1.27f,1.132f,1.15f,1.128f,1.17f,.54f,3},
    {0xcc9972,0x503629,0x213850,0x182438,0xd7e1e3,0x4b98c9,Cut::Part,1.047f,.894f,1.049f,.894f,.94f,.996f,.06f,4},
    {0xb07759,0x1c1819,0xe0ddd1,0x29352e,0x667e55,0x282b2b,Cut::Crew,1.061f,1.162f,1.118f,1.08f,1.103f,1.074f,.207f,3},
    {0x84482f,0x201719,0x235346,0x2c211d,0xdaa344,0xede1bb,Cut::Curls,1.009f,1.05f,1.015f,1.071f,1.102f,1.113f,.76f,4},
    {0xa86f52,0x353138,0x202022,0x692335,0xe0b874,0x9b3341,Cut::Sweep,1.084f,1.187f,1.11f,1.067f,1.07f,1.131f,.677f,2}
};
constexpr int castCount=int(sizeof(roster)/sizeof(*roster));

struct Person {
    const Look& shape;
    int id,detail;
    bool woman;
    Paint skin,hair,top,pants,sash,tape;
    explicit Person(const Pose& p) :
        shape(roster[uint32_t(p.variant)%uint32_t(castCount)]),
        id(int(uint32_t(p.variant)%uint32_t(castCount))),detail(p.detail),woman(id==2),
        skin(shape.complexion,0,id==0?.127f:.147f,Surface::Skin),hair(shape.hair,0,.186f,Surface::Fabric),
        top(shape.shirt,0,id==1 ? .43f : .093f,Surface::Fabric),
        pants(shape.pants,0,id==1 ? .218f : .103f,Surface::Fabric),
        sash(shape.sash,.002f,.162f,Surface::Fabric),
        tape(shape.binding,0,.097f,Surface::Fabric) {}
    int density(int farCount,int normalCount,int closeCount) const {
        return detail>1 ? closeCount : detail==1 ? normalCount : farCount;
    }
};

void attachHead(const Pose& p, const Frame& head, float eyeDepth, float scale, float rise=0) {
    if (!p.headFrame) return;
    V midpoint=local(head.at(0,eyeDepth,0),p.angle)+up*rise;
    *p.headFrame={p.pos+midpoint*scale,local(head.x,p.angle),
                  local(head.y,p.angle),local(head.z,p.angle),scale};
}

// A small set of shared rings gives the distant audience a smooth contour.
// Every pose of a fan has the same topology, including the figure at rest.
// Cross sections share a ring on each bend so there are no open ends
// when the audience claps or sits.
struct CrowdRing {
    V p,axis;
    float w,d;
};

void crowdLimb(Mesh& m,Paint paint,V lateral,std::initializer_list<CrowdRing> rings) {
    const int steps=int(rings.size())-1;
    Frame basis;
    patch(m,Frame{},5,steps,true,[&](float u,float v){
        const CrowdRing& row=rings.begin()[int(v*steps+.5f)];
        if(u==0) basis=bone(row.p,row.p+row.axis,lateral);
        return Point{basis.at(row.w*std::sin(tau*u),row.d*std::cos(tau*u)),paint};
    });
}

void spectator(Mesh& m, const Pose& p) {
    const Person person(p);
    const bool seated=p.move==Move::Sit;
    const uint32_t id=uint32_t(p.variant),style=(id*5u+id/4u)%9u;
    const float phase=tau*p.t+.791f*float(id%13u);
    const float response=p.move==Move::Cheer ? 1-clamp(p.fatigue) : 0;
    const float bounce=.5f+.5f*std::sin(phase),lift=response*bounce;
    const float attitude=std::sin(float(id)*137.6f);
    const bool jacket=style==0 || style==4 || style==6;
    const bool longSleeve=jacket || style==2 || style==7;
    const bool cap=style==4 || style==8;
    const bool longHair=style==5 || style==2;
    constexpr uint32_t colors[]={0x697382,0x434847,0x803b32,0xb7a993,0x384851,0x92633b,
                                 0x635562,0x266259,0xa8a8a0,0x845460,0x455065,0x323238};
    Paint coat=tone(Paint{colors[(id*7u+id/8u)%12u],0,.047f,Surface::Fabric},.628f);
    Paint jeans=tone(Paint{colors[(id*5u+3u)%12u],0,.042f,Surface::Fabric},.366f);
    Paint skin=tone(person.skin,.572f+.027f*attitude);
    skin.gloss=.045f;
    Paint hair=tone(person.hair,id%11u==7 ? 2.27f : .723f);
    hair.gloss=.058f;
    float stature=person.shape.height+.026f*attitude;
    float build=.169f*(.58f+.42f*person.shape.bulk)+.008f*attitude+(jacket?.011f:0);
    V hip={0,0,seated ? .552f : .914f*stature+.027f*lift};
    const bool striding=p.move==Move::Walk;
    if(striding){
        hip.z+=.016f*std::cos(2*tau*(p.t-.25f))-.032f;
        hip.x+=.026f*std::sin(tau*p.t);
    }
    Frame trunk=Frame{hip}.rotated(striding?.092f*std::cos(tau*p.t):.12f*attitude,-(seated?.235f:.056f)+lift*.153f,
                                    .036f*std::sin(phase)+.024f*attitude);
    float level=.478f*stature;
    loft(m,trunk,jeans,6,{{-.108f,.117f,.072f,-.017f},{-.042f,build*.92f,.103f,-.017f}},false);
    loft(m,trunk,coat,8,{{-.075f,build+.027f,.146f,-.008f},
                          {.124f,build*.949f,.112f,.003f},{level-.129f,build+.017f,.134f,.005f},
                          {level-.046f,build+.043f,.112f},{level+.022f,build+.012f,.084f},
                          {level+.054f,.073f,.068f,-.011f}},false);
    if (jacket) {
        loft(m,trunk,tone(coat,.726f),6,{{level-.042f,.134f,.11f,-.031f,.037f},
            {level+.028f,.126f,.11f,-.037f,-.023f},{level+.098f,.082f,.081f,-.028f,-.021f}},false);
    }
    const float nod=.051f*std::sin(phase+.31f)+.16f*lift-.048f*attitude;
    Frame head=trunk.shifted(.009f*attitude,.034f+.013f*attitude,level+.188f).
        rotated(.151f*std::cos(phase),nod+(seated?.17f:0),.044f*attitude);
    loft(m,axial(trunk.at(0,0,level),head.o-trunk.at(0,0,level),trunk.y),
        tone(skin,.825f),6,{{0,.073f,.066f},{.156f,.052f,.057f}},false);
    attachHead(p,head,.101f,p.size);
    if (!p.hideHead) {
        // Eye sockets and chin stay in shade. The hairline wraps below
        // the occiput, with a side part, ponytail, cap or close crop.
        float wide=.935f+.075f*person.shape.bulk;
        const float shout=response*(.38f+.62f*bounce);
        patch(m,head,12,7,true,[&](float u,float t) {
            constexpr Section skull[]={{-.112f,.037f,.049f,.035f},{-.091f,.064f,.086f,.011f},
                 {-.065f,.073f,.098f,.005f},{-.039f,.08f,.098f,-.001f},
                 {-.004f,.082f,.091f,-.005f},{.017f,.083f,.102f,-.004f},
                 {.074f,.077f,.091f,-.008f},{.11f,.043f,.057f,-.01f}};
            int j=int(t*7+.5f);
            const Section& a=skull[j];
            // Concentrate a pair of columns at the inner eye sockets.
            float angle=tau*u-.287f*std::sin(tau*u);
            float x=std::sin(angle),y=std::cos(angle),front=clamp(y);
            float nose=y>.999f ? j==3?.019f:j==4?.008f:0 : 0;
            float tint=j==0?.58f:j==4?.49f:j==6?.68f:1;
            if (j<=2 && (style==3 || style==6)) tint*=.719f;
            float jaw=(j<2?1.f:j==2?.333f:0)*front;
            float z=a.h-jaw*(.011f*shout+.0027f*attitude);
            return Point{{a.w*x*wide,a.d*y+a.offset+nose,z},tone(skin,tint)};
        });
        for(float side : {-1.f,1.f}){
            V brow=head.at(side*.032f,.091f,.012f);
            V line=head.x*.02f-head.y*(.008f*side);
            m.tri(brow-line,brow+line,brow+head.y*.003f-head.z*.007f,hair);
            V eye=head.at(side*.031f,.084f,-.003f);
            m.tri(eye-line*.664f,eye+line*.664f,eye-head.z*.005f+head.y*.002f,hair);
            V ear=head.at(side*.079f*wide,-.005f,-.025f);
            m.tri(ear-head.x*.005f,ear+head.z*.026f+head.x*.017f*side,ear-head.z*.029f,tone(skin,.84f));
        }
        V lip=head.at(0,.106f,-.066f-.0034f*shout);
        V corners=lip-head.y*.004f;
        float mouth=.019f+.005f*shout;
        m.quad(corners-head.x*mouth,lip+head.z*(.002f+.004f*shout),
            corners+head.x*mouth,lip-head.z*(.003f+.015f*shout),tone(skin,.241f));
        if (longHair) loft(m,head,hair,7,{{-.208f,.082f,.052f,-.075f},
            {-.077f,.105f,.077f,-.045f},{.038f,.085f,.095f,-.022f}},false);
        float crown=cap?.143f:.132f+.014f*attitude;
        float fringe=cap?.071f:.065f+.021f*std::sin(float(id+1)*1.76f);
        loft(m,head,cap?tone(coat,.89f):hair,9,{{-.024f,.092f*wide,.117f,-.01f,fringe},
                      {.068f,.093f*wide,.106f,-.011f,.017f},
                      {crown-.014f,.061f,.081f,-.004f},{crown,.022f,.023f,.009f}},true);
        if (!cap && id%3u!=2u) {
            V curl=head.at(.044f*attitude,.077f,crown-.048f);
            V d=head.x*(attitude<0 ? -.056f:.056f);
            m.tri(curl-d,curl+d*.91f,head.at(-.038f*attitude,.102f,fringe-.059f),hair);
        }
        if (cap) {
            V center=head.at(0,.091f,.054f),a=head.x*.075f,b=head.y*.066f-head.z*.016f;
            m.quad(center-a,center+a,center+a*.78f+b,center-a*.78f+b,tone(coat,.72f));
        }
    }
    for (float s : {-1.f,1.f}) {
        V thigh=hip+V{s*.085f,0,0};
        V knee=seated ? V{s*.166f,.385f,.483f} : V{s*(.134f+.018f*attitude),.04f,.49f*stature};
        V ankle=seated ? V{s*.164f,.407f,.078f} : V{s*(.172f+.022f*attitude),.081f*s*attitude,.078f};
        if(striding){
            // One cycle carries the pedestrian 1.30 m. The stance foot
            // travels backwards at that exact rate until the heel lifts.
            float u=std::fmod(p.t+(s>0?.5f:0.f),1.f);
            float swing=clamp((u-.535f)/.465f);
            float liftToe=std::sin(pi*swing);
            float travel=u<.535f?.34775f-1.30f*u:-.34775f+.6955f*smooth(swing);
            ankle={s*.096f,travel,.078f+.102f*liftToe};
            auto leg=reach(thigh,ankle,{s*.043f,1,0},.461f*stature,.46f*stature);
            knee=leg.b;
        }
        V shin=unit(knee-ankle),quad=unit(thigh-knee);
        crowdLimb(m,jeans,trunk.x,{{ankle-shin*.021f,shin,.059f,.059f},
                  {ankle+shin*.199f,shin,.078f,.079f},{knee,unit(quad+shin),.079f,.086f},
                  {mix(knee,thigh,.721f),quad,.095f,.102f},{thigh+quad*.014f,quad,.069f,.075f}});
        loft(m,Frame{ankle}.rotated(.153f*s),rubber,5,{{-.078f,.064f,.161f,.044f},{.023f,.056f,.082f}},false);
        // Elbows follow a pole through a natural arc, retaining arm length
        // as each spectator moves from resting, folded or clapping hands.
        V shoulder=trunk.at(s*(build+.016f),0,level-.047f);
        V hand=trunk.at(s*(build+.068f),.109f,-.12f);
        V pole=trunk.dir({s*.61f,-.63f,-1});
        if(striding){
            float swing=s*.212f*std::cos(tau*p.t);
            hand=trunk.at(s*(build+.065f),.054f+swing,-.088f+.092f*std::abs(swing));
        }else if (seated) hand=trunk.at(s*.152f,.327f,.038f);
        else if (id%4u==0) hand=trunk.at(-s*.067f,.176f,.206f+.061f*s);
        else if (id%4u==1) hand=trunk.at(s*.066f,.176f,.084f);
        else if (id%4u==3 && s<0) hand=trunk.at(-.07f,.221f,.469f);
        if (response>0) {
            float t=style%3u==2 && s<0 ? 1-bounce : bounce;
            float reachUp=style==1 && s>0 ? response*.43f : response;
            bool clap=style==2 || style==6;
            V destination=clap ? trunk.at(s*(.067f+.148f*t),.347f,.439f+.098f*t) :
                trunk.at(s*(.16f+.137f*t),.157f+.035f*attitude,level+.291f+.194f*t);
            hand=mix(hand,destination,reachUp)+trunk.dir({s*.146f,.211f,0})*std::sin(reachUp*pi);
            pole+=trunk.x*(s*reachUp*.816f);
        }
        Chain arm=reach(shoulder,hand,pole,.298f,.258f);
        V fore=unit(arm.b-arm.c),upper=unit(arm.a-arm.b);
        V lateral=unit(cross(fore,upper),trunk.x);
        const CrowdRing wrist{arm.c-fore*.008f,fore,.037f,.031f};
        const CrowdRing mid{mix(arm.c,arm.b,.656f),fore,.054f,.055f};
        const CrowdRing foreEnd{arm.b-fore*.054f,fore,.052f,.052f};
        const CrowdRing elbow{arm.b+(upper-fore)*.012f,unit(fore+upper),.05f,.061f};
        const CrowdRing sleeveStart{arm.b+upper*.056f,upper,.054f,.053f};
        const CrowdRing shoulderCap{arm.a-upper*.019f,upper,.078f,.074f};
        const CrowdRing top{arm.a+upper*.058f-trunk.x*(s*.025f),upper,.038f,.036f};
        if (longSleeve) {
            crowdLimb(m,coat,lateral,{wrist,mid,foreEnd,elbow,sleeveStart,{arm.b+upper*.133f,upper,.063f,.069f},shoulderCap,top});
        } else {
            crowdLimb(m,skin,lateral,{wrist,mid,foreEnd,elbow,sleeveStart,{arm.b+upper*.142f,upper,.054f,.056f}});
            crowdLimb(m,coat,lateral,{{arm.b+upper*.096f,upper,.075f,.076f},shoulderCap,top});
        }
        Frame glove=bone(arm.c,arm.b,trunk.x);
        loft(m,glove,skin,5,{{-.108f,.021f,.014f},{-.061f,.047f,.037f},{.013f,.033f,.029f}},true);
    }
}

void place(Mesh& m, size_t first, const Pose& p, float scale, float rise=0) {
    const V x=right(p.angle),y=fwd(p.angle);
    auto rotate=[&](V v) {return x*v.x+y*v.y+up*v.z;};
    for (size_t j=first;j<m.v.size();++j) {
        Vertex& v=m.v[j];
        if (!v.mapped) {
            v.uvw=v.p;
            v.mapped=true;
        }
        if (v.ink.surface!=Surface::Face && v.ink.surface!=Surface::Hair &&
            v.ink.surface!=Surface::Eye) v.uvw*=scale;
        v.p=p.pos+(rotate(v.p)+up*rise)*scale;
        v.n=rotate(v.n);
        if (p.flash>0) {
            v.ink.color=mix(v.ink.color,rgb(0xffdbc0),.32f*clamp(p.flash));
            v.ink.glow+=.071f*clamp(p.flash);
        }
    }
}

// A head is sculpted in eye space. The detail sheets for eyelids, lips and
// facial hair use the exact same surface query as the cheeks and nose.
struct SkullSlice { float z,radius,front,back; };
constexpr SkullSlice skullRings[]={
    {-.117f,.009f,.074f,.056f},{-.113f,.028f,.087f,.028f},
    {-.104f,.046f,.091f,-.008f},{-.088f,.061f,.0875f,-.046f},
    {-.067f,.069f,.091f,-.073f},{-.044f,.073f,.093f,-.089f},
    {-.025f,.077f,.092f,-.098f},{-.007f,.076f,.091f,-.102f},
    {.012f,.075f,.093f,-.104f},{.04f,.076f,.091f,-.104f},
    {.064f,.073f,.084f,-.098f},{.084f,.064f,.07f,-.085f},
    {.101f,.048f,.049f,-.066f},{.113f,.029f,.024f,-.04f},
    {.118f,.013f,.007f,-.022f},{.1195f,.002f,-.006f,-.01f}
};

// Daigo's narrower jaw, deeper chin and broad brow break the generic
// proportions in the lower half of the head. The reference angles share the
// same eye-level height even when the profile is seen at a lower pitch.
constexpr SkullSlice daigoRings[]={
    {-.117f,.008f,.093f,.076f},{-.113f,.021f,.098f,.059f},
    {-.104f,.034f,.099f,.034f},{-.088f,.051f,.094f,-.003f},
    {-.067f,.061f,.0985f,-.047f},{-.044f,.068f,.096f,-.078f},
    {-.025f,.073f,.092f,-.095f},{-.007f,.075f,.0935f,-.102f},
    {.012f,.075f,.095f,-.103f},{.04f,.076f,.094f,-.104f},
    {.064f,.074f,.087f,-.099f},{.084f,.065f,.073f,-.085f},
    {.101f,.048f,.049f,-.065f},{.113f,.03f,.024f,-.042f},
    {.118f,.013f,.007f,-.022f},{.1195f,.002f,-.006f,-.01f}
};
static_assert(sizeof(daigoRings)==sizeof(skullRings),"matching facial topology");

struct Portrait {
    const Person& person;
    float blink,focus,exhale,smile,age,eyeGap,mouth;
    Portrait(const Person& who, const Pose& p) : person(who) {
        const bool hit=p.move==Move::Hit || p.move==Move::Stagger;
        float cycle=std::fmod(p.time+.346f*float(who.id)+.421f,3.93f);
        float strain=hit ? accent(p.t,-.07f,.21f,.82f) : 0;
        blink=std::max(accent(cycle,.016f,.077f,.166f),strain);
        if (p.move==Move::Down) blink=std::max(blink,ramp(p.t,.23f,.73f));
        focus=clamp((p.fighting ? .7f : .26f)+.4f*strain+.15f*p.fatigue);
        float breath=.5f+.5f*std::sin(p.time*(2.5f+2.2f*p.fatigue));
        exhale=clamp(strain+.5f*p.fatigue*breath+(p.move==Move::Breathe ? .51f*breath : 0));
        smile=p.move==Move::Win ? ramp(p.t,.08f,.69f) : p.move==Move::Taunt ? .67f : 0;
        age=who.id==0 ? .86f : who.id==8 ? .91f : who.id==4 ? .45f : .09f;
        eyeGap=who.id==0 ? .03054f : .031f*who.shape.cheek;
        mouth=who.id==0 ? .0256f : (who.woman ? .023f : .026f)*who.shape.cheek;
    }

    SkullSlice profile(float z) const {
        constexpr int last=int(sizeof(skullRings)/sizeof(*skullRings))-1;
        const auto* rings=person.id==0 ? daigoRings : skullRings;
        int j=0;
        while (j<last-1 && rings[j+1].z<z) ++j;
        const auto &a=rings[j],&b=rings[j+1];
        const auto &prev=rings[std::max(j-1,0)],&next=rings[std::min(j+2,last)];
        float span=b.z-a.z,t=clamp((z-a.z)/span);
        auto hermite=[&](float SkullSlice::*member) {
            float s0=(b.*member-prev.*member)*span/(b.z-prev.z);
            float s1=(next.*member-a.*member)*span/(next.z-a.z);
            return mix(a.*member,b.*member,smooth(t))+t*(1-t)*(s0*(1-t)-s1*t);
        };
        float broad=mix(person.shape.jaw,person.shape.cheek,ramp(z,-.091f,-.035f));
        broad=person.id==0 ? 1 : mix(broad,1,ramp(z,.026f,.096f));
        return {z,hermite(&SkullSlice::radius)*broad,hermite(&SkullSlice::front),
                hermite(&SkullSlice::back)};
    }

    float relief(float x,float z) const {
        const float u=std::abs(x),eye=u-eyeGap,nose=person.shape.nose;
        bool hero=person.id==0;
        float upper=(hero ? .0087f : .0061f)*bump2(eye,z-.0118f,.025f,.009f);
        upper-=(hero ? .0051f : .0065f)*bump2(eye,z,.019f,.012f);
        upper+=.0069f*bump2(u-.047f,z+.023f,.023f,.017f);
        upper-=.0039f*bump2(u-.048f,z+.053f,.017f,.019f);
        float noseZ=hero ? z+.0042f : z;
        float bridge=.0136f*bump2(x,noseZ+.008f,.0096f*nose,.031f);
        bridge+=.0172f*bump2(x,noseZ+.0302f,.0105f*nose,.0109f);
        bridge+=.0083f*bump2(u-.0119f*nose,noseZ+.037f,.0059f,.0067f);
        bridge-=.0032f*bump2(x,noseZ+.045f,.018f,.0056f);
        if(hero) bridge+=.0024f*bump2(u-.011f,z-.017f,.004f,.012f);
        float lipZ=hero ? z+.0065f : z;
        float lower=.0049f*bump2(x,lipZ+.062f,.025f,.014f);
        lower+=.0041f*bump2(x,z+.098f,.027f,.013f);
        lower-=.0027f*bump2(x,lipZ+.081f,.02f,.0057f);
        lower-=.0017f*bump2(x,z+.051f,.0047f,.0074f);
        lower-=.0018f*age*bump2(u-(.017f-.39f*(z+.037f)),z+.054f,.003f,.019f);
        if (hero) {
            upper+=.0042f*bump2(x,z-.016f,.017f,.011f);
            bridge+=.0049f*bump2(x,z+.049f,.016f,.0079f);
            bridge+=.00241f*bump2(x,z+.0401f,.012f,.0051f);
            bridge-=.00245f*bump2(x,z+.0314f,.016f,.007f);
            lower+=.00689f*bump2(x,z+.086f,.031f,.0117f);
            lower+=.00171f*bump2(x,z+.101f,.028f,.0084f);
        }
        return upper+bridge*nose+lower;
    }

    V onRing(const SkullSlice& q,float s,float c) const {
        float x=q.radius*s;
        float y=mix(q.back,q.front,.5f+.5f*c);
        if(c>0) {
            float flat=ramp(q.z,-.112f,-.069f)*ramp(q.z,.096f,.05f);
            y+=(person.id==0 ? .035f : .026f)*sq(s)*c*flat;
            y+=ramp(c,0,.47f)*relief(x,q.z);
        }
        return {x,y,q.z};
    }

    V at(float x,float z,float offset=0) const {
        auto q=profile(z);
        float s=clamp(x/q.radius,-.999f,.999f);
        V v=onRing(q,s,std::sqrt(1-s*s));
        v.y+=offset;
        return v;
    }

    // The neutral face owns the texture. Expression offsets deform those
    // same vertices, so the pigment follows the eyelids and jaw.
    V expression(V p) const {
        if (p.y<.035f || p.z>.038f) return p;
        float x=std::abs(p.x),dx=x-eyeGap;
        float front=ramp(p.y,.035f,.071f);
        if (p.z>-.027f) {
            float orbit=bump(dx,.021f);
            float lid=ramp(p.z,-.004f,.0037f)*ramp(p.z,.016f,.004f);
            float brow=bump2(x-.025f,p.z-.014f,.025f,.0091f);
            float eyelid=.0078f*blink*orbit*lid;
            p.z-=front*(eyelid+.0027f*(focus-.26f)*brow);
            p.y+=.0011f*front*blink*orbit*lid;
        } else if (p.z<-.041f && (exhale>0 || smile>0)) {
            float mid=person.id==0 ? -.0713f : -.0645f;
            float width=clamp(x/mouth);
            float corner=smile*bump2(x-mouth,p.z-mid,.018f,.018f);
            float lower=ramp(p.z,mid+.006f,mid-.007f);
            float open=(.0039f+.0046f*bump(p.z-mid+.009f,.015f))*exhale*lower;
            p.z+=front*(.0061f*corner-.873f*open*(1-.42f*width));
            p.x+=p.x*.082f*corner;
            p.y-=front*(.0037f*corner+.29f*open);
        }
        return p;
    }

    Paint pigment(V point) const {
        float u=std::abs(point.x),z=point.z;
        Paint skin=person.skin;
        if(point.y>.018f) {
            float hollows=.124f*bump2(u-eyeGap,z+.003f,.023f,.014f);
            hollows+=.069f*bump2(u-.047f,z+.057f,.022f,.029f);
            hollows+=.123f*bump2(u-.009f,z+.043f,.012f,.004f);
            float flush=bump2(u-.045f,z+.033f,.023f,.023f);
            skin.color=skin.color*Color{1+.034f*flush,1-.048f*flush,1-.02f*flush};
            skin=tone(skin,1-hollows);
        }
        float beard=ramp(z+.357f*u,-.044f,-.068f);
        float moustache=bump2(u-.012f,z+.052f,.016f,.0059f);
        float sideburn=ramp(u,.052f,.074f)*ramp(z,.008f,-.033f);
        float cover=clamp(std::max({beard,sideburn,moustache}))*
                    person.shape.stubble*ramp(point.y,-.019f,.047f);
        return blend(skin,person.hair,cover*.66f);
    }
};

float headU(const Portrait& face, V p, Surface layer) {
    if (layer==Surface::Hair) return clamp(.5f+std::atan2(p.x,p.y)/tau);
    const auto q=face.profile(p.z);
    if (std::abs(p.x)>q.radius*.967f && std::abs(p.z)<.052f) {
        // Ears sit outside the skull ellipse. Project their actual front-to-
        // back distance onto the profile instead of clamping every vertex to
        // the same ear meridian, which would smear an entire row of texels.
        float lo=-.712f,hi=.716f;
        for (int k=0;k<11;++k) {
            float c=(lo+hi)*.5f;
            float f=face.onRing(q,std::sqrt(1-c*c),c).y;
            if (f<p.y) lo=c;
            else hi=c;
        }
        return .5f+(p.x<0 ? -1.f : 1.f)*std::acos(.5f*(lo+hi))/tau;
    }
    float s=clamp(p.x/q.radius,-1,1);
    float a=std::asin(s);
    if (p.y<.5f*(q.front+q.back)) a=(p.x<0 ? -pi : pi)-a;
    return clamp(.5f+a/tau);
}

// The neutral cylindrical layout follows each horizontal section of the
// cranium. Glassy eyes and dark hair use separate material responses. Moving
// eyelids retain the albedo coordinates of the lids in their open position.
void headPatch(Mesh& m, size_t first, const Frame& head, const Portrait& face,
               Surface surface, bool restSpace=false) {
    for (size_t j=first;j<m.v.size();++j) {
        Vertex& v=m.v[j];
        if (v.ink.surface==Surface::Eye || v.ink.surface==Surface::Glass ||
            v.ink.surface==Surface::Face || v.ink.surface==Surface::Hair) continue;
        V d=v.p-head.o;
        V p=restSpace ? v.uvw : V{dot(d,head.x),dot(d,head.y),dot(d,head.z)};
        v.uvw={headU(face,p,surface),clamp((.145f-p.z)/.271f),float(face.person.id)};
        v.ink.surface=surface;
        v.mapped=true;
    }
}

// At the nape the cylindrical map closes. A copy of each seam vertex at the
// other edge prevents a triangle interpolating across the entire face atlas.
void closeHeadSeam(Mesh& m, size_t firstIndex) {
    for (size_t j=firstIndex;j<m.idx.size();j+=3) {
        float a=m.v[m.idx[j]].uvw.x,b=m.v[m.idx[j+1]].uvw.x,c=m.v[m.idx[j+2]].uvw.x;
        if (std::max({a,b,c})-std::min({a,b,c})<=.5f) continue;
        float seam=a+b+c>1.5f ? 1.f : 0.f;
        for(size_t k=0;k<3;++k) {
            auto& index=m.idx[j+k];
            Vertex v=m.v[index];
            if (std::abs(v.uvw.x-seam)>.5f) {
                v.uvw.x=seam;
                index=uint32_t(m.v.size());
                m.v.push_back(v);
            }
        }
    }
}

void sculpt(Mesh& m, const Frame& head, const Portrait& face) {
    const Person& who=face.person;
    // Closely spaced levels at the eyelids, nostrils and lips preserve
    // the profile in close-up without oversampling the hidden scalp.
    constexpr float levels[]={
        -.117f,-.1145f,-.111f,-.107f,-.103f,-.099f,-.095f,-.091f,-.087f,
        -.083f,-.079f,-.075f,-.071f,-.067f,-.063f,-.059f,-.055f,-.051f,
        -.048f,-.045f,-.043f,-.041f,-.039f,-.037f,-.035f,-.033f,-.031f,
        -.0285f,-.025f,-.021f,-.017f,-.013f,-.009f,-.005f,-.001f,
        .003f,.007f,.011f,.015f,.019f,.024f,.03f,.037f,.044f,.051f,.058f,
        .065f,.074f,.082f,.09f,.098f,.105f,.111f,.115f,.118f,.1195f};
    constexpr int last=int(sizeof(levels)/sizeof(*levels))-1;
    int segments=who.density(16,36,62),rows=who.density(12,28,last);
    const auto first=m.v.size();
    patch(m,head,segments,rows,true,[&](float u,float v) {
        float angle=(u-.5f)*tau;
        // More columns around the nose and eyelids than at the nape.
        angle-=.564f*std::sin(angle);
        float q=v*float(last);
        int left=std::min(last-1,int(q));
        float z=mix(levels[left],levels[left+1],q-float(left));
        V pos=face.onRing(face.profile(z),std::sin(angle),std::cos(angle));
        Paint ink=face.pigment(pos).as(Surface::Face);
        V uv={clamp(.5f+angle/tau),clamp((.145f-z)/.271f),float(who.id)};
        return Point{face.expression(pos),ink,uv};
    });
    auto start=m.v.size();
    const auto finalRing=first+size_t(rows*segments);
    for (int i=0;i<segments;++i) {
        size_t a=size_t(i),b=size_t((i+1)%segments);
        const auto& ring=face.person.id==0 ? daigoRings : skullRings;
        V center=head.point(face.expression({0,.5f*(ring[0].front+ring[0].back),ring[0].z}));
        V lowerA=m.v[first+a].p,lowerB=m.v[first+b].p;
        V upperA=m.v[finalRing+a].p,upperB=m.v[finalRing+b].p;
        m.tri(center,lowerA,lowerB,who.skin);
        m.tri(head.at(0,-.008f,.1195f),upperB,upperA,who.skin);
    }
    anchor(m,start,head);
}

// Arc-parametric eyes, with a stable iris, an upper fold that moves when
// blinking, and a tapered brow whose inner corner lowers in the guard.
void eyes(Mesh& m, const Frame& head, const Portrait& face, float side) {
    const Person& who=face.person;
    int nx=who.density(5,11,22);
    float width=who.woman ? .0156f : who.id==0 ? .0152f : .0148f;
    float open=1-.974f*face.blink;
    auto eye=[&](float u,float v,float openness) {
        float a=(2*u-1)*side;
        float wave=std::sqrt(std::max(.001f,1-sq(a*.995f)));
        float x=side*(face.eyeGap+a*width);
        float center=.00161f*a-.0014f+.00039f*float(who.id%3);
        if(who.id==0) center=.0012f*a-.00046f-.00084f*sq(a);
        float top=(who.woman ? .0058f : who.id==0 ? .0052f : .0047f)-.001f*face.focus;
        float low=center-.00325f*wave;
        float z=low+(top+.00325f)*openness*wave*v;
        return face.at(x,z,.00112f+.00187f*wave*(.68f+.32f*std::sin(pi*v)));
    };
    auto eyeStart=m.v.size();
    patch(m,head,nx,who.density(2,4,8),false,[&](float u,float v) {
        V xyz=eye(u,v,open);
        float r=std::sqrt(sq(xyz.x-side*(face.eyeGap-.0009f))+sq(xyz.z+.0003f));
        Color iris=mix(rgb(0x20191a),rgb(0x66432a),ramp(r,.0027f,.0042f));
        iris=mix(iris,rgb(0x241a15),ramp(r,.0045f,.0057f));
        Color base=mix(iris,rgb(0xe3d9ca),ramp(r,.0054f,.0067f));
        base=base*(.73f+.27f*std::sin(pi*v));
        return Point{xyz,Paint{base,0,.57f,Surface::Skin},eye(u,v,1)};
    });
    headPatch(m,eyeStart,head,face,Surface::Eye,true);
    auto foldStart=m.v.size();
    for (int j=0;j<2;++j) {
        bool upper=j==1;
        patch(m,head,nx,who.density(1,2,4),false,[&](float u,float v) {
            float shape=std::sqrt(1-sq((2*u-1)*.985f));
            V edge=eye(u,upper ? 1 : 0,open);
            float dy=upper ? .0048f+.0079f*face.blink : -.00351f;
            float a=upper ? v : 1-v;
            V xyz=face.at(edge.x,edge.z+dy*shape*a);
            xyz.y=mix(edge.y+.00029f,xyz.y+.00039f,a)+.00117f*shape*std::sin(pi*a);
            Paint lash=upper ? tone(who.hair,1.36f) : tone(who.skin,.685f);
            Paint skin=blend(who.skin,lash,(upper ? .94f : .62f)*ramp(a,.27f,0));
            V rest=eye(u,upper ? 1 : 0,1);
            rest.z+=(upper ? .0054f : -.00351f)*shape*a;
            if (upper) rest.z+=.00044f*face.blink;
            return Point{xyz,skin,rest};
        });
    }
    headPatch(m,foldStart,head,face,Surface::Face,true);
    if (who.detail>1 && open>.72f) {
        V dotPos=eye(.5f-side*.07f,.685f,open);
        dotPos.y+=.00059f;
        ellipsoid(m,head.shifted(dotPos.x,dotPos.y,dotPos.z),{.00069f,.00048f,.00063f},
                  Paint{0xebdfc3,.142f,.75f,Surface::Glass},5,3);
    }
    auto brow=[&](float u) {
        float a=side>0 ? u : 1-u;
        float x=side*(.0114f+.0491f*a);
        float z=.011f+.0031f*std::sin(pi*a)+.0037f*a-.0076f*face.focus*(1-a)-.0021f*a*a;
        if (who.id==0) {
            x=side*(.0106f+.0458f*a);
            z=.0119f+.0037f*std::sin(pi*a)+.004f*a-.003f*face.focus*(1-a)-.001f*a*a;
        }
        if (who.woman) z+=.0031f+.0017f*std::sin(pi*a);
        return face.at(x,z,.0019f);
    };
    const auto browStart=m.v.size();
    patch(m,head,nx,3,false,[&](float u,float v) {
        float a=side>0 ? u : 1-u;
        float w=(who.woman ? .0053f : .0071f)*(.68f+.47f*std::sin(a*pi))*(1-.86f*a*a);
        V mid=brow(u);
        V xyz=face.at(mid.x,mid.z+w*(v-.5f),.001f+.0014f*std::sin(pi*v));
        V neutral=xyz;
        neutral.z+=(who.id==0 ? .003f : .0076f)*(face.focus-.26f)*(1-a);
        return Point{xyz,tone(who.hair,1.18f+.4f*v),neutral};
    });
    headPatch(m,browStart,head,face,Surface::Face,true);
    if(who.detail>1) {
        for(int j=0;j<12;++j) {
            float u=(float(j)+.57f)/12;
            V start=brow(u);
            V end=start+V{.002f*side,.00044f,.0024f-.0018f*u};
            V root=head.point(start-V{.0011f*side,0,.0027f});
            m.tri(root,root+head.x*.00077f,head.point(end),tone(who.hair,1.66f));
        }
    }
}

struct OralSurface { size_t first,last; };
OralSurface features(Mesh& m, const Frame& head, const Portrait& face) {
    const Person& who=face.person;
    Paint lip=blend(who.skin,Paint{who.woman ? 0x922b32u : 0x82392cu},who.woman ? .699f : .514f);
    int sides=who.density(6,12,24);
    auto lips=[&](float u,float layer,bool neutral) {
        float a=2*u-1;
        float smile=neutral ? 0.f : face.smile;
        float exhale=neutral ? 0.f : face.exhale;
        float x=a*face.mouth*(1+.071f*smile);
        float shape=.025f+.975f*(1-a*a);
        float middle=(who.id==0 ? -.0713f : -.0645f)-.0019f*sq(a)+.0061f*smile*sq(a);
        float upper=.0043f+.002f*bump(std::abs(a)-.34f,.231f);
        float z=middle+shape*(layer>0 ? upper : .0069f)*layer;
        if (layer<0) z-=shape*(.00062f+.0087f*exhale);
        else z+=.0009f*shape*exhale;
        return face.at(x,z,.00054f+.00121f*shape+.00116f*shape*(1-std::abs(layer)));
    };
    const auto start=m.v.size();
    for (float side : {-1.f,1.f}) {
        patch(m,head,sides,who.density(1,2,4),false,[&](float u,float v) {
            float t=side>0 ? v : 1-v;
            float layer=side*(.0001f+.9999f*t);
            V a=lips(u,layer,false);
            a.y+=std::sin(t*pi)*.00191f*std::sin(u*pi);
            return Point{a,tone(lip,side<0 ? 1.07f : .805f),lips(u,layer,true)};
        });
    }
    headPatch(m,start,head,face,Surface::Face,true);
    auto interior=m.v.size();
    patch(m,head,sides,2,false,[&](float u,float v) {
        V p=mix(lips(u,-.0001f,false),lips(u,0,false),v);
        p.y-=.00017f*std::sin(v*pi);
        return Point{p,Paint{0x29151a,0,.152f,Surface::Skin}};
    });
    if (face.exhale>.435f && who.detail>0) {
        float exposure=ramp(face.exhale,.43f,.931f);
        patch(m,head,sides,1,false,[&](float u,float v) {
            float f=mix(.19f,.81f,u);
            V p=lips(f,0,false);
            float edge=.00042f*std::cos(6*tau*u);
            p.z-=(1-v)*(.00011f+exposure*(.00273f+edge)*std::sin(pi*u));
            p.y+=.00014f;
            return Point{p,Paint{0x9e8272,0,.218f,Surface::Skin}};
        });
    }
    OralSurface opening{interior,m.v.size()};
    for (float s : {-1.f,1.f}) {
        float nose=who.shape.nose;
        patch(m,head,who.density(4,6,12),2,false,[&](float u,float v) {
            float a=(u-.5f)*2;
            float x=s*.0087f*nose+a*.0044f*nose;
            float z=(who.id==0 ? -.0445f : -.0407f)+.00068f*a*s+.00155f*(2*v-1)*(.071f+.929f*std::sin(pi*u));
            return Point{face.at(x,z,.00081f),tone(who.skin,v==0 ? .54f : .339f)};
        });
        if(who.detail>1 && face.age>.32f) {
            for (float stripe : {0.f,1.f}) {
                patch(m,head,8,1,false,[&](float u,float v) {
                    float x=s*(.044f+.017f*u);
                    float z=-.007f-.005f*stripe-.004f*std::sin(pi*u)+.00062f*v;
                    float darkness=1-.216f*face.age*std::sin(pi*u);
                    return Point{face.at(x,z,.00046f),tone(who.skin,darkness)};
                });
            }
        }
    }
    return opening;
}

void ears(Mesh& m, const Frame& head, const Portrait& face, float side) {
    const Person& who=face.person;
    const auto start=m.v.size();
    int n=who.density(8,12,18);
    V origin={side*.0775f*who.shape.cheek,-.0137f,-.0141f};
    V across={side*.0116f,-.0157f,0};
    V outward={side*.802f,.593f,0};
    patch(m,head,n,who.density(6,9,13),true,[&](float u,float v) {
        float a=tau*u,latitude=(v-.5f)*(pi-.034f);
        float h=std::sin(latitude),k=std::cos(latitude);
        float horizontal=std::sin(a)*k*(1+.093f*h);
        float depth=std::cos(a)*k;
        float fold=1-.57f*bump2(horizontal+.09f,h-.035f,.54f,.583f);
        float lip=.0022f*bump(std::sqrt(sq(horizontal)+sq(h))-.823f,.119f);
        V point=origin+across*horizontal+outward*(depth*(.0076f*fold+lip));
        point.z+=h*.0314f;
        point.x+=side*(.0038f*h-.0024f*h*h);
        point.y-=.0046f*h;
        // Profile projection through the auricle's local plane also gives
        // useful horizontal coverage when looking straight at the face.
        V projection={side*.101f,-.0135f-.0172f*horizontal-.004f*h,point.z};
        return Point{point,tone(who.skin,.838f+.141f*fold),projection};
    });
    headPatch(m,start,head,face,Surface::Face,true);
}

void stubble(Mesh& m, const Frame& head, const Portrait& face) {
    const Person& who=face.person;
    float density=who.shape.stubble;
    if (density<.25f || who.detail<1) return;
    Rand rand{320381u+uint32_t(who.id)};
    Paint whiskers=blend(who.hair,who.skin,.118f);
    const auto upperStart=m.v.size();
    for (float s : {-1.f,1.f}) {
        patch(m,head,13,3,false,[&](float u,float v) {
            float a=s>0 ? u : 1-u;
            float x=s*(.0016f+.0265f*a);
            float z=(who.id==0 ? -.0619f : -.056f)-.0105f*sq(a)+(.0051f+.0044f*std::sin(pi*a))*(v-.5f);
            V p=face.at(x,z,.00083f+.00137f*std::sin(pi*v));
            float h=(.691f+.057f*std::cos(14*a))*ramp(a,1,.776f)*ramp(a,-.071f,.074f);
            return Point{face.expression(p),blend(who.skin,who.hair,h*density*1.66f),p};
        });
    }
    headPatch(m,upperStart,head,face,Surface::Face,true);
    auto microStart=m.v.size();
    int count=who.detail>1 ? 292 : 84;
    for (int j=0;j<count;++j) {
        float s=j%2 ? -1.f : 1.f;
        float u=rand.real(0,1);
        float x=s*(.001f+u*.067f);
        float low=-.111f+.043f*u*u;
        float high=-.083f+.051f*sq(u)+.008f*bump(u,.15f);
        float z=rand.real(low,high);
        if (j%4==0) {
            x=s*(.001f+.026f*u);
            z=(who.id==0 ? -.060f : -.054f)-.0105f*sq(u)+rand.real(-.003f,.002f);
        }
        if (face.profile(z).radius<std::abs(x)+.0009f) continue;
        V root=face.expression(face.at(x,z,.00084f));
        V end=root+V{s*rand.real(.00012f,.00072f),rand.real(.00026f,.0012f),
                       -density*rand.real(.0018f,.0036f)};
        float w=rand.real(.00017f,.00048f);
        Paint color=rand.real(0,1)<.038f*face.age ? tone(who.skin,.85f) :
                    blend(whiskers,who.skin,rand.real(.012f,.244f));
        m.tri(head.point(root),head.point(end),head.point(root+V{w,0,0}),color);
    }
    headPatch(m,microStart,head,face,Surface::Hair);
}

float hairline(float a, Cut cut) {
    float c=std::cos(a);
    float z=.054f-.033f*ramp(c,.904f,.434f)-.022f*ramp(c,.327f,-.095f)
            -.052f*ramp(c,-.119f,-.894f)-.033f*bump(c-.356f,.094f);
    if (cut==Cut::Quiff || cut==Cut::Crew) z+=.009f*(1-c);
    if (cut==Cut::Crop) {
        z+=.0118f*ramp(c,.487f,.892f)+.0021f*std::sin(a*5)+.0025f*std::cos(a*8);
        z+=.0031f*bump(c-.341f,.088f)-.0062f*bump(c-.41f,.169f);
    }
    return z;
}

// Short sides, a part following the skull, then distinct tapered locks with
// a few fine flyaways. The cloth tie and bun inherit the head, not the torso.
void hair(Mesh& m, const Frame& head, const Portrait& face, const Pose& pose) {
    const Person& who=face.person;
    Cut style=who.shape.cut;
    if(style==Cut::Shaved) return;
    bool tight=style==Cut::Quiff || style==Cut::Crew;
    bool curls=style==Cut::Curls;
    bool shortCut=style==Cut::Crew;
    int radial=who.density(15,30,58),rows=who.density(8,12,19);
    auto scalp=[&](float a,float v) {
        float lo=hairline(a,style),z=mix(lo,.1195f,1-sq(1-v));
        float sn=std::sin(a),c=std::cos(a);
        V skull=face.onRing(face.profile(z),sn,c);
        float fade=tight ? ramp(z,.026f,.066f) : ramp(v,0,.206f);
        float wave=-.0015f*std::cos(27*a-9*v)+.00088f*std::sin(16*v-13*a);
        if(curls) wave+=.0037f*std::sin(a*17)*std::sin(34*v);
        wave*=ramp(v,1,.754f);
        float thickness=.0019f+fade*(.006f+wave);
        if(shortCut) thickness*=.645f;
        if(curls) thickness*=1.885f;
        float volume=(style==Cut::Quiff ? .019f : shortCut ? .002f : curls ? .016f : .011f);
        float top=ramp(z,.04f,.112f);
        V n=unit({sn*(1-.966f*top),c*(1-.933f*top),top});
        V p=skull+n*thickness;
        float fadeAtPart=(1-top)*bump(sn+.18f,.09f)*clamp(c);
        p.z+=top*volume*(.743f+.23f*c*std::sin(v*pi))-.009f*fadeAtPart;
        p.z+=.0012f*std::sin(17*a+11*v)*(1-v);
        if (style==Cut::Crop || style==Cut::Tousled) {
            float lock=bump(a+.36f,.68f)*ramp(v,.845f,.028f);
            p.z+=.009f*lock;
            float roundness=ramp(z,.033f,.083f)*ramp(z,.1195f,.077f);
            p.z+=.009f*roundness;
            p.x+=sn*roundness*(.0067f+.00167f*std::sin(21*a+v*19));
            p.z-=.00194f*top*top*(1-roundness);
            p.z+=.0028f*roundness*std::sin(8*a-4*v);
            p.y+=.012f*lock+.005f*std::sin(21*a-9*v)*lock;
            if (style==Cut::Crop) {
                float peak=top*(1-.22f*roundness);
                float crest=peak*ramp(v,1,.35f)*bump(a+.515f,.956f);
                p.x+=.0045f*peak+.0036f*sn*roundness;
                p.z+=.0103f*crest+.0021f*peak;
                p.y+=.0067f*crest;
            }
        }
        return p;
    };
    patch(m,head,radial,rows,true,[&](float u,float v) {
        float a=(u-.5f)*tau;
        V p=scalp(a,v);
        float grey=.21f*face.age*bump(std::cos(a)-.376f,.23f)*ramp(v,.486f,.022f);
        Paint color=blend(who.hair,who.skin,grey);
        if (tight) {
            float shadow=.45f*ramp(p.z,.052f,.011f);
            color=blend(color,who.skin,shadow);
        }
        color=tone(color,.935f+.135f*std::cos(27*a-9*v));
        return Point{p,color};
    });
    V peak=scalp(0,1);
    ellipsoid(m,head.shifted(peak.x,peak.y,peak.z-.002f),{.006f,.008f,.004f},who.hair,6,4);
    if (who.detail==0) return;
    Rand rand{154704u+uint32_t(who.id)};
    if (curls) {
        int amount=who.detail>1 ? 44 : 13;
        for (int j=0;j<amount;++j) {
            float u=(float(j)+.5f)/float(amount);
            float angle=2.39996f*float(j);
            V tuft=scalp(angle,.113f+.863f*u);
            float size=rand.real(.011f,.019f);
            ellipsoid(m,head.shifted(tuft.x,tuft.y,tuft.z),{size,size*1.23f,size*1.24f},
                      tone(who.hair,rand.real(.88f,1.41f)),7,5);
        }
    }
    if (who.woman) {
        Frame knot=head.shifted(0,-.103f,.074f).rotated(.122f,.42f);
        ellipsoid(m,knot,{.049f,.044f,.049f},who.hair,14,9);
        m.tube(knot.at(0,.019f,-.029f),knot.at(0,.026f,-.038f),.035f,.036f,who.sash,12,false);
        if(who.detail>1) for (int j=0;j<9;++j) {
            float a=tau*float(j)/9;
            V start=knot.at(.021f*std::cos(a),.019f,.021f*std::sin(a));
            V middle=knot.at(.068f*std::cos(a),-.025f,.068f*std::sin(a));
            sweep(m,start,middle,knot.at(0,-.042f,.007f),-knot.y,.009f,.006f,
                  tone(who.hair,rand.real(1.14f,1.75f)),6,4);
        }
    }
    if (shortCut || curls) return;
    // A guide is a tapered lock with a curved cross-section. The centre,
    // tangent and binormal are evaluated once per cross-section so that all
    // three rails turn together as the lock sweeps back from the part.
    auto guide=[&](auto path,int sections,int rails,float width,float lift,Paint dye) {
        V centers[13]{},sides[13]{},normals[13]{};
        for(int j=0;j<=sections;++j) centers[j]=path(float(j)/float(sections));
        // Keep the endpoints fixed but soften kinks as locks cross the part.
        for (int pass=0;pass<2;++pass) {
            V previous=centers[0];
            for(int j=1;j<sections;++j) {
                V current=centers[j];
                centers[j]=current*.5f+(previous+centers[j+1])*.25f;
                previous=current;
            }
        }
        for(int j=0;j<=sections;++j) {
            V tangent=unit(centers[std::min(j+1,sections)]-centers[std::max(j-1,0)],up);
            V away=unit(centers[j]+V{0,.009f,-.002f},head.y);
            sides[j]=unit(cross(away,tangent),j>0 ? sides[j-1] : V{1,0,0});
            if(j>0 && dot(sides[j],sides[j-1])<0) sides[j]=-sides[j];
            normals[j]=unit(cross(tangent,sides[j]),away);
        }
        patch(m,head,rails,sections,false,[&](float u,float t) {
            int k=int(t*float(sections)+.5f);
            float weight=std::sqrt(std::max(0.f,std::sin(t*pi)));
            float scale=(.16f+.84f*weight)*(1-.904f*t*t);
            float arch=std::sin(u*pi);
            V vertex=centers[k]+sides[k]*((2*u-1)*width*scale)+normals[k]*(lift*arch*scale);
            return Point{vertex,tone(dye,.864f+.234f*arch)};
        });
    };
    int strands=who.detail>1 ? 43 : 23;
    for (int j=0;j<strands;++j) {
        float fraction=(float(j)+.5f)/float(strands);
        float a0=mix(-2.25f,2.25f,fraction)+rand.real(-.037f,.037f);
        float side=a0<-.19f ? -1.f : 1.f;
        float outer=ramp(std::abs(a0),.141f,1.47f);
        float phase=rand.real(0,tau);
        float width=rand.real(.00203f,.0061f)*(1-.183f*outer);
        float dye=rand.real(.819f,1.64f);
        float rise=rand.real(.012f,.106f)+(tight ? .226f : 0);
        float drag=rand.real(.834f,1.107f);
        float tip=rand.real(.754f,.953f)-outer*.244f;
        float offset=rand.real(.0013f,.0047f);
        auto lock=[&](float t) {
            float h=std::sin(t*pi);
            float travel=(.73f+.41f*outer)*std::sin(t*pi*.59f)*drag;
            float elevation=mix(rise,tip,t)-.091f*outer*h;
            if (tight || who.woman) {
                travel=.241f*h;
                elevation=mix(rise,.946f,t);
            }
            float a=a0+side*(travel+.063f*std::sin(7*t+phase)*h);
            // A lock sweeping over the temple crosses the short sideburn
            // without dropping down to its root.
            if (style==Cut::Crop || style==Cut::Tousled) {
                float low=hairline(a,style);
                float line=std::max(low,.024f-.07f*ramp(std::cos(a),.11f,-.72f));
                elevation=1-(1-elevation)*std::sqrt((.1195f-line)/(.1195f-low));
            }
            V p=scalp(a,clamp(elevation));
            V normal=unit({p.x,p.y+.006f,.87f*p.z});
            return p+normal*(.00068f+offset*h);
        };
        guide(lock,who.detail>1 ? 10 : 6,2,width,.00121f,tone(who.hair,dye));
    }
    if (tight || who.woman) return;
    if (who.id==0 && who.detail>1) {
        // Older grey locks escape the swept sections at the temples, just
        // above the ear, with shorter scattered ends down the nape.
        for(int j=0;j<70;++j) {
            float side=j%2 ? -1.f : 1.f;
            float phase=rand.real(0,tau);
            bool crown=j<29,nape=j>55;
            float rootAngle=crown ? rand.real(-1.04f,1.04f) :
                            side*(nape ? rand.real(1.97f,2.75f) : rand.real(.268f,1.28f));
            float travel=side*(crown ? rand.real(1.1f,2.53f) : rand.real(.52f,1.42f));
            float rootV=crown ? rand.real(.34f,.655f) : nape ? rand.real(.088f,.267f) : rand.real(.163f,.419f);
            float tipV=crown ? rand.real(.643f,.936f) : nape ? .021f : rand.real(.046f,.176f);
            float width=rand.real(.00025f,.00052f);
            float lift=rand.real(.0034f,.00896f);
            float shade=rand.real(.926f,2.57f);
            auto lock=[&](float t) {
                float weight=std::sin(t*pi);
                float a=rootAngle+travel*t;
                float v=mix(rootV,tipV,t)+weight*(crown ? .089f : .069f)*std::sin(4*t+phase);
                V strand=scalp(a,clamp(v));
                V normal=unit({strand.x,strand.y,strand.z*.77f});
                float movement=std::sin(8*t+phase+.62f*std::sin(pose.time*2));
                V displacement=normal*(lift*weight*(.86f+.14f*movement));
                if (crown) displacement.z+=weight*.0031f;
                if (nape) displacement.z-=t*t*.0154f;
                return strand+displacement;
            };
            guide(lock,10,1,width,0,tone(who.hair,shade));
        }
    }
    // Damp wisps fall independently from the main part and move with breath.
    int count=style==Cut::Tousled ? 26 : 19;
    for (int j=0;j<count;++j) {
        float a=rand.real(-.943f,.793f);
        float dir=style==Cut::Part ? -1.f : a<-.271f ? -1.f : 1.f;
        float tingle=.0016f*std::sin(pose.time*3+float(j));
        float curl=rand.real(.106f,.311f);
        V root=scalp(a,.223f);
        V left=scalp(a+dir*curl,.052f)+V{dir*.009f,.017f,.018f};
        V rightPoint=scalp(a+dir*.041f,.013f)+V{-dir*.0093f,.018f,-.009f};
        V end=scalp(a+dir*.154f,0);
        end.z-=rand.real(.007f,.035f);
        if (style==Cut::Tousled) end.z-=.012f;
        end.y=face.at(end.x,end.z,.0076f+tingle).y;
        float radius=rand.real(.00048f,.00189f);
        auto lock=[&](float t) {
            V low=mix(root,left,t),middle=mix(left,rightPoint,t),high=mix(rightPoint,end,t);
            return mix(mix(low,middle,t),mix(middle,high,t),t);
        };
        guide(lock,who.detail>1 ? 9 : 6,2,radius,.00038f,tone(who.hair,rand.real(.873f,1.53f)));
    }

}

void portrait(Mesh& m, const Frame& frame, const Person& person, const Pose& p) {
    auto start=m.v.size();
    auto startIndex=m.idx.size();
    Portrait face(person,p);
    sculpt(m,frame,face);
    for(float s : {-1.f,1.f}) {
        eyes(m,frame,face,s);
        ears(m,frame,face,s);
    }
    auto opening=features(m,frame,face);
    stubble(m,frame,face);
    headPatch(m,start,frame,face,Surface::Face);
    for(size_t i=opening.first;i<opening.last;++i) {
        Vertex& v=m.v[i];
        v.ink.surface=Surface::Skin;
        V d=v.p-frame.o;
        v.uvw={dot(d,frame.x),dot(d,frame.z),0};
        v.explicitUV=true;
    }
    auto hairStart=m.v.size();
    hair(m,frame,face,p);
    headPatch(m,hairStart,frame,face,Surface::Hair);
    closeHeadSeam(m,startIndex);
}

// BODY RIG
// Pose data and capture use the same anatomical landmarks. The only
// difference is whether the limbs are resolved from targets or from capture.
struct Rig {
    Frame pelvis,trunk,head,feet[2],hands[2];
    V chest,neck;
    bool externalHead=false,nativeArms=false,taped=false;
    Chain arms[2],legs[2];
    float closure[2]{},breath=0,twist=0,stretch=0,activity=0;
};

// The rotation is stored separately from translation. Shortest-arc
// interpolation also handles near-opposed frames without a collapsed axis.
struct Rotation {
    V v;
    float w;
    V apply(V d) const { return d+cross(v,cross(v,d)+d*w)*2; }
    Rotation normalized() const {
        float scale=1/std::sqrt(std::max(.000001f,len2(v)+w*w));
        return {v*scale,w*scale};
    }
};

Rotation rotation(const Frame& f) {
    float trace=f.x.x+f.y.y+f.z.z;
    if (trace>0) {
        float s=2*std::sqrt(trace+1);
        return {{(f.y.z-f.z.y)/s,(f.z.x-f.x.z)/s,(f.x.y-f.y.x)/s},.25f*s};
    }
    if (f.x.x>=f.y.y && f.x.x>=f.z.z) {
        float s=2*std::sqrt(1+f.x.x-f.y.y-f.z.z);
        return {{.25f*s,(f.x.y+f.y.x)/s,(f.x.z+f.z.x)/s},(f.y.z-f.z.y)/s};
    }
    if (f.y.y>=f.z.z) {
        float s=2*std::sqrt(1+f.y.y-f.x.x-f.z.z);
        return {{(f.x.y+f.y.x)/s,.25f*s,(f.y.z+f.z.y)/s},(f.z.x-f.x.z)/s};
    }
    float s=2*std::sqrt(1+f.z.z-f.x.x-f.y.y);
    return {{(f.x.z+f.z.x)/s,(f.z.y+f.y.z)/s,.25f*s},(f.x.y-f.y.x)/s};
}

Frame interpolate(const Frame& a,const Frame& b,float t) {
    if (t<=0) return a;
    if (t>=1) return b;
    Rotation r=rotation(a),s=rotation(b);
    float d=dot(r.v,s.v)+r.w*s.w;
    if (d<0) { d=-d; s.v=-s.v; s.w=-s.w; }
    float wa=1-t,wb=t;
    if (d<.9996f) {
        float angle=std::acos(d),scale=1/std::sin(angle);
        wa=std::sin(angle*wa)*scale;
        wb=std::sin(angle*wb)*scale;
    }
    Rotation q=Rotation{r.v*wa+s.v*wb,r.w*wa+s.w*wb}.normalized();
    return {mix(a.o,b.o,t),q.apply({1,0,0}),q.apply({0,1,0}),q.apply(up)};
}

float soleClearance(const Frame& shoe) {
    auto level=[&](float z,float x,float y,float shift,float rake) {
        return shoe.o.z+shoe.z.z*z+shoe.y.z*shift-
               std::sqrt(sq(shoe.x.z*x)+sq(shoe.y.z*y+shoe.z.z*rake));
    };
    return std::min({level(-.082f,.051f,.127f,.048f,0),level(-.079f,.057f,.136f,.049f,.002f),
                        level(-.067f,.061f,.138f,.049f,.004f)});
}

void clearFloor(Frame& shoe) {
    shoe.o.z-=std::min(0.f,soleClearance(shoe));
}

Frame footstep(float s,float phase,float speed,bool running,bool sparring) {
    float stance=running ? .361f : .57f;
    float slide=(sparring ? .167f : running ? .311f : .254f)*(.58f+.42f*speed);
    float flight=clamp((phase-stance)/(1-stance));
    float travel=1-2*std::min(1.f,phase/stance);
    if (phase>stance)
        travel=-1-.341f*accent(flight,0,.221f,.466f)+2*ramp(flight,.173f,.91f);
    float lift=accent(flight,0,.369f,1)*(running ? .297f : .104f);
    if (sparring) lift*=.55f;
    float tilt=-(running ? 1.04f : .49f)*accent(flight,0,.268f,.829f)
               +.163f*accent(flight,.697f,.91f,1);
    if (sparring) tilt*=.302f;
    Frame f=Frame{{s*(sparring ? .171f : .096f),
                   travel*slide-s*(sparring ? .199f : .008f),.082f+lift}}.rotated(
                 s*(sparring && s>0 ? .624f : .061f),tilt);
    clearFloor(f);
    return f;
}

struct Strike {
    int type=-1;
    float coil=0,drive=0,release=0,impact=0,reach=0,beat=0;
    explicit Strike(const Pose& p) {
        if (p.move<Move::Jab || p.move>Move::Heavy) return;
        type=int(p.move)-int(Move::Jab);
        auto index=size_t(type);
        float contact=contactPhases[index],t=clamp(p.t);
        reach=moveReach[index];
        float wind=contact*(type==0 ? .24f : .522f);
        float tail=mix(contact,1,.29f);
        coil=accent(t,0,wind,contact);
        drive=ramp(t,wind*.56f,contact)*ramp(t,1,tail);
        release=accent(t,contact,tail,1);
        impact=accent(t,wind,contact,mix(contact,1,.83f));
        beat=accent(t,0,contact,1);
    }
};

// Only the opening close-up has both native hands on the binding.
// The walkout shares Intro and retains its own pose.
float bindingPose(const Person& who,const Pose& p) {
    if (p.move!=Move::Intro || who.id!=0 || !p.nativeArms || p.fighting || p.captured) return 0;
    return ramp(p.t,.193f,.26f)*ramp(p.t,.796f,.725f);
}

Rig animate(const Person& who,const Pose& p) {
    Rig rig;
    const float t=clamp(p.t),time=p.time,energy=clamp(p.speed),tired=clamp(p.fatigue);
    const bool walking=p.move==Move::Walk || p.move==Move::Run;
    const bool sit=p.move==Move::Sit;
    const bool combat=p.fighting || (p.move>=Move::Guard && p.move<=Move::Down);
    rig.externalHead=p.hideHead;
    rig.nativeArms=p.nativeArms;
    rig.taped=combat && p.move!=Move::Intro;
    const bool win=p.move==Move::Win;
    const bool coaching=p.move==Move::Coach || p.move==Move::Cheer;
    const Strike action(p);
    const float jab=action.type==0 ? action.drive : 0;
    const float crossBody=action.type==1 ? action.drive : 0;
    const float hook=action.type==2 ? action.drive : 0;
    const float kick=action.type==3 ? action.drive : 0;
    const float heavy=action.type==4 ? action.drive : 0;
    const float guard=p.move==Move::Guard ? ramp(t,0,.235f) : 0;
    const float dodge=p.move==Move::Evade ? accent(t,0,.413f,1) : 0;
    const float flinch=p.move==Move::Hit ? accent(t,-.042f,.163f,1) :
                       p.move==Move::Stagger ? accent(t,-.032f,.253f,1) : 0;
    const float stumble=p.move==Move::Stagger ? accent(t,0,.481f,1) : 0;
    const float collapse=p.move==Move::Down ? ramp(t,.09f,.816f) : 0;
    const float stagger=p.move==Move::Down ? accent(t,0,.344f,.714f) : 0;
    const float bow=p.move==Move::Breathe ? .51f+.12f*std::sin(time*3.f) : 0;
    const float introduction=p.move==Move::Intro ? ramp(t,.01f,.193f)*ramp(t,.982f,.688f) : 0;
    const float wrapGrip=bindingPose(who,p);
    const float liftWrap=wrapGrip>0 ? ramp(t,.397f,.718f) : 0;
    // One continuous, planted movement from bracing the wrist to the
    // last tuck. Only the tape scene uses this action. The arena entrance
    // and the captured guard share neither its support leg nor its timing.
    const bool dressing=who.id==0 && p.move==Move::Intro && !p.fighting && !p.captured;
    const float strap=dressing ? ramp(t,.193f,.26f)*ramp(t,.796f,.725f) : 0;
    const float drawTape=strap*accent(t,.272f,.451f,.593f);
    const float seatTape=strap*accent(t,.472f,.638f,.723f);
    const float settleTape=strap*ramp(t,.646f,.719f);
    const float taunt=p.move==Move::Taunt ? accent(t,0,.379f,1) : 0;
    const float gait=walking ? (p.move==Move::Run ? 1 : .63f) : 0;
    const float beat=walking ? std::cos(t*tau-.126f) : 0;
    const float bounce=walking ? std::sin((t-.076f)*2*tau) : 0;
    const float breathing=std::sin(time*(2.35f+tired*1.9f)+float(who.id));
    const float rhythm=std::sin(time*(4.46f+.092f*float(who.id))+.666f*float(who.id));
    const float bounceWeight=combat && !walking ? (1-action.beat)*(1-collapse) : 0;
    const float load=action.coil;
    const float drive=action.drive;
    const bool lead=action.type==0 || action.type==2;
    const float sideForce=lead ? 1.f : -1.f;
    const float ready=combat ? 1-collapse : 0;
    const float lateral=std::abs(p.lean)>.16f ? p.lean : -.76f;
    rig.breath=breathing;
    rig.activity=clamp(gait+action.beat+stumble+dodge);

    float height=.954f+.0041f*breathing-.088f*ready+.016f*bounceWeight*rhythm
                -.057f*load-.109f*dodge-.038f*guard-.107f*bow-.161f*stagger-.04f*stumble;
    if (walking) height=(combat ? .852f : .918f)-.027f*gait-.027f*gait*bounce;
    height+=.042f*kick+.023f*heavy;
    float forward=(combat ? -.014f+.014f*rhythm*bounceWeight : 0)+.076f*jab+.201f*crossBody+
                  .165f*hook+.579f*kick+.277f*heavy-.042f*load-.081f*flinch-
                  .235f*stumble-.24f*dodge-.172f*stagger;
    float drift=.018f*beat+.013f*breathing-.118f*kick-.092f*crossBody-.064f*heavy+
                .198f*lateral*dodge-.048f*stumble;
    float turnBody=.46f*ready-.258f*gait*beat+.024f*breathing-.407f*sideForce*load+
                   .402f*jab-1.46f*crossBody+.726f*hook-1.08f*kick-1.591f*heavy-
                   .409f*flinch-.164f*dodge+.131f*taunt;
    float pitch=-.021f-.131f*ready-.183f*gait-.034f*tired-.095f*guard-
                .113f*jab-.206f*crossBody-.128f*hook+.51f*kick-.246f*heavy-
                .279f*load-.723f*bow+.278f*flinch+.276f*dodge+.391f*stagger-
                .08f*taunt-.078f*introduction+.062f*float(win);
    float tilt=.009f*breathing-.026f*beat+.233f*lateral*dodge-.175f*flinch-
               .201f*kick+.095f*hook+.104f*heavy+.098f*stumble+.092f*taunt;
    if (sit) {height=.551f;forward=0;turnBody=.026f;pitch=-.37f;tilt=.038f*breathing;}
    if (p.move==Move::Down) {
        height=mix(height,.128f,collapse)+.046f*accent(t,.71f,.832f,.979f);
        forward=mix(forward,-.39f,collapse);
        turnBody=mix(turnBody,.056f,collapse);
        pitch=mix(pitch,1.556f,collapse);
        tilt=mix(tilt,-.046f,collapse);
    }
    if (strap>0) {
        // Let the hip move back as the chest comes over the work. The
        // pulling side takes weight before the hand accelerates. His feet
        // stay planted while the other hip receives the weight again.
        const float loadRight=accent(t,.262f,.392f,.558f);
        height+=strap*(-.019f+.0021f*breathing)+.008f*drawTape-.006f*seatTape+.011f*settleTape;
        forward+=strap*(-.036f+.004f*breathing)+.005f*drawTape-.013f*seatTape+.01f*settleTape;
        drift=mix(drift,-.014f+.013f*breathing+.043f*loadRight-.028f*seatTape-.011f*settleTape,strap);
        turnBody+=.052f*strap+.112f*drawTape-.110f*seatTape+.036f*settleTape;
        pitch+=strap*(-.107f+.0095f*breathing)-.007f*drawTape-.059f*seatTape+.091f*settleTape;
        tilt+=-.014f*strap+.006f*drawTape+.035f*seatTape+.012f*settleTape;
    }
    float hipTurn=turnBody*.497f-.318f*kick+.159f*beat*gait;
    hipTurn=mix(hipTurn,-.091f+.058f*drawTape-.031f*seatTape,strap);
    rig.pelvis=Frame{{drift,forward,height}}.rotated(0,pitch*(.24f+.54f*collapse),tilt*.46f).rotated(hipTurn);
    rig.trunk=Frame{rig.pelvis.at(0,0,.101f)}.rotated(0,pitch,tilt).rotated(turnBody);
    rig.twist=wrap(turnBody-hipTurn);
    float look=(!combat && !sit) ? .118f*std::sin(time*.84f) : .019f*breathing;
    float chin=-.042f-.114f*ready+.199f*flinch-.191f*guard-.196f*bow;
    if (introduction>0) {
        float pull=accent(t,.166f,.461f,.733f);
        // The title gesture is about the last pull on the tape. In the
        // tunnel the same gesture has a different eyeline, towards the ring.
        const float watch=who.id==0&&!combat ? ramp(t,.716f,.56f) : 0.f;
        const float dip=combat?-.123f-.046f*pull:
            who.id==0?-.167f-.076f*pull-.116f*watch:-.261f-.105f*pull;
        chin=mix(chin,dip,introduction);
        look=mix(look,combat?.079f:who.id==0?.052f+.045f*pull:-.042f+.097f*pull,introduction*.731f);
    }
    rig.head=rig.trunk.shifted(0,.028f,.604f+.004f*breathing).rotated(
             -.882f*turnBody+look+.389f*collapse,
             chin-.71f*pitch*(1-collapse)+.166f*stagger,-.519f*tilt-.098f*flinch);
    if (strap>0) {
        // The neck grows from the upper spine. Keep space between the
        // lower jaw and the collar, following the tape with the eyes
        // while the head trails the motion by part of a beat.
        float follow=accent(t,.316f,.487f,.603f);
        float lookAway=ramp(t,.671f,.722f);
        float nod=accent(t,.529f,.65f,.709f);
        float dip=-.416f+.032f*follow-.06f*nod+.297f*lookAway;
        float bearing=-.032f+.081f*follow+.012f*nod-.066f*lookAway;
        // Rotate around the upper neck, not the eyes. This point follows
        // the weight transfer while the hands draw and release the tape.
        Frame watch=rig.trunk.rotated(bearing-.80f*turnBody,
            dip-.64f*pitch,-.56f*tilt-.031f+.055f*nod);
        V pivot=rig.trunk.at(.003f*follow,.028f+.006f*nod-.015f*lookAway,
                            .487f+.003f*breathing-.002f*nod+.003f*lookAway);
        watch.o=pivot+watch.dir({0,.02924f,.11779f});
        rig.head=interpolate(rig.head,watch,strap);
    }
    rig.stretch=.52f;
    rig.chest=rig.trunk.at(0,0,.251f);
    rig.neck=rig.trunk.at(0,0,.419f);
    for(int i=0;i<2;++i) {
        bool left=i==0;
        float s=float(2*i-1);
        V hip=rig.pelvis.at(s*.094f*who.shape.shoulder,0,0);
        float width=(.111f+.066f*ready)*who.shape.shoulder;
        V shoe={s*width,s*(.059f-.307f*ready),.082f};
        float footYaw=s*(left ? .127f : .118f+.54f*ready),sole=0;
        if (strap>0) {
            shoe=mix(shoe,V{s*.156f*who.shape.shoulder,s*.109f,.082f},strap);
            footYaw=mix(footYaw,left?-.286f:.10f,strap);
        }
        if (walking) {
            float phase=t+float(i)*.5f;
            phase-=std::floor(phase);
            rig.feet[i]=footstep(s,phase,energy,p.move==Move::Run,combat);
        } else {
            if (left) {
                shoe.y+=.08f*jab+.179f*crossBody+.039f*hook+.176f*kick+.27f*heavy;
                shoe.z+=.051f*load;
                footYaw-=.913f*kick+.23f*hook;
            } else {
                shoe.y+=.139f*crossBody+.202f*heavy;
                sole=-.54f*crossBody-.33f*hook-.789f*heavy-.273f*jab;
                footYaw-=.72f*crossBody+.615f*heavy;
            }
            shoe.y-=.204f*dodge+.271f*stumble+.115f*stagger;
            shoe.x+=.126f*lateral*dodge;
            if (sit) shoe={s*.197f,.419f,.082f};
            shoe=mix(shoe,{s*.218f,left ? .412f : .484f,.123f},collapse);
            sole=mix(sole,1.19f,collapse);
            Frame foot=Frame{shoe}.rotated(footYaw,sole);
            clearFloor(foot);
            if (!left && action.type==3) {
                float raise=std::max(load,action.drive);
                Frame chamber=Frame{{.166f,.154f,.536f}}.rotated(.28f,-.856f);
                Frame extension=Frame{{.019f,1.437f,1.168f}}.rotated(.027f,.843f,-.189f);
                foot=interpolate(interpolate(foot,chamber,raise),extension,action.impact);
            }
            rig.feet[i]=foot;
        }
        V pole={s*(.351f+.189f*ready),1,.042f};
        if(!left && action.type==3)
            pole=mix(pole,{.422f,.241f,1},std::max(load,kick));
        pole=mix(pole,{s*.386f,.179f,1},collapse);
        Chain leg=reach(hip,rig.feet[i].o,pole,.449f,.445f);
        rig.feet[i].o=leg.c;
        rig.legs[i]=leg;

        V shoulder=rig.trunk.at(s*.202f*who.shape.shoulder,.012f,.39f+.005f*breathing);
        if (strap>0) {
            // Slide the shoulder blades around the rib cage. Drawing the
            // binding retracts the far shoulder and drops the near elbow.
            V clavicle=left?
                V{.005f,.024f+.017f*drawTape-.013f*seatTape,-.025f-.010f*drawTape+.012f*seatTape}:
                V{-.008f,.028f-.015f*drawTape+.015f*seatTape,-.01f+.012f*drawTape-.011f*seatTape};
            shoulder+=rig.trunk.dir(clavicle)*strap;
        }
        V neutral=shoulder+rig.trunk.dir({s*.073f,.063f+.032f*s,-.557f});
        if (walking) {
            float swing=beat*s;
            neutral=shoulder+V{s*.065f,.013f+gait*.434f*swing,
                         -.566f+gait*(.124f*std::abs(swing)+.231f*std::max(0.f,swing))};
        }
        V guardTarget=rig.head.o+V{s*(.147f+.013f*breathing),left ? .305f : .185f,
                                  (left ? -.188f : -.153f)-.105f*tired+.018f*rhythm*s};
        V hand=mix(neutral,guardTarget,ready);
        V axis=mix(V{0,.033f,-1},V{-.11f*s,.402f,.843f},ready);
        V elbow={s*.689f,-.744f,-1.154f};
        float clench=.204f+.765f*ready;
        if (guard>0) {
            hand=mix(hand,rig.head.o+V{s*.091f,.197f,-.071f},guard);
            axis=mix(axis,{-.19f*s,.154f,.982f},guard);
        }
        bool striking=action.type>=0 && action.type!=3 && lead==left;
        if (striking) {
            V retract=shoulder+V{s*(.17f+.117f*float(action.type==2)),-.042f,
                                -.161f-.217f*float(action.type==4)};
            hand=mix(hand,retract,load);
            float z=action.type==4 ? 1.284f : action.type==2 ? 1.474f : 1.534f;
            float lateralSweep=.046f*s+s*(.409f*hook*(1-action.impact)-.213f*action.release);
            V contact={lateralSweep,(action.reach-.24f)/who.shape.height,z};
            hand=mix(hand,contact,action.impact);
            V punch=unit(contact-shoulder);
            if (action.type==2) {
                punch=unit({.593f,1,.071f});
                elbow=mix(elbow,{-1,.196f,.091f},drive);
            }
            axis=mix(axis,punch,action.impact);
        } else if (action.type>=0) {
            V cover=rig.head.o+V{s*.152f,.143f,-.171f};
            if (action.type==3) cover=shoulder+V{s*.392f,-.17f,-.218f};
            hand=mix(hand,cover,drive);
        }
        hand=mix(hand,shoulder+V{s*.247f,.183f,-.205f+s*.081f},flinch);
        hand=mix(hand,shoulder+V{s*.365f,.068f,-.182f},stagger);
        axis=mix(axis,{s*.21f,-.417f,-.989f},stagger);
        if (sit) {
            hand=rig.legs[i].b+V{-s*.071f,.041f,.11f};
            axis={-.541f*s,.623f,-.81f};clench=.399f;
        }
        if (coaching) {
            float beat0=.5f+.5f*std::cos(2*t*tau);
            hand=shoulder+V{-.139f*s+beat0*.155f*s,.329f,-.115f+.102f*s};
            axis={-s*.401f,.751f,.104f};clench=.366f;
        }
        if (win) {
            float victory=ramp(t,0,.53f)*(left ? .436f : 1);
            hand=mix(guardTarget,shoulder+V{s*.133f,.037f,.544f},victory);
            axis=up;clench=1;
        }
        if (taunt>0 && left) {
            hand=mix(hand,shoulder+V{.108f,.465f,.014f},taunt);
            axis=mix(axis,{0,.82f,.41f},taunt);
            clench=mix(clench,.178f+.56f*sq(std::sin(2*t*tau)),taunt);
        }
        if (introduction>0) {
            // One forearm crosses the belt line while the opposite hand
            // pinches the free end. Keep the supporting wrist nearly neutral.
            float pull=accent(t,.166f,.461f,.733f);
            V wrist=left ? V{.034f+.021f*pull,.278f+.016f*pull,.139f-.016f*pull}
                         : V{.061f-.029f*pull,.233f-.012f*pull,.235f+.041f*pull};
            V aim=left ? V{.947f,.334f,-.078f} : V{-.84f,.154f,.533f};
            V guide=left ? V{-1,.159f,-1.1f} : V{1.18f,.094f,-1.22f};
            elbow=mix(elbow,rig.trunk.dir(guide),introduction);
            hand=mix(hand,rig.trunk.point(wrist),introduction);
            axis=mix(axis,rig.trunk.dir(aim),introduction);
            clench=mix(clench,left ? .815f : .939f,introduction);
            if (wrapGrip>0) {
                // Bring the fist clear of the far sleeve. Let the forearms
                // take most of the turn, with a small lift after the tug.
                V at=left ? V{.005f+.014f*(pull-liftWrap),.36f+.013f*pull,.18f-.008f*pull+.079f*liftWrap}
                          : V{.017f-.012f*pull,.295f+.003f*pull,.325f+.027f*pull+.052f*liftWrap};
                V wrapPole=left ? V{-.87f,-.152f,-.868f} : V{1.21f,-.341f,-.917f};
                // The hand drawing the cloth travels up and away. Both
                // wrists come towards one another at the end of the pull.
                V carried={-.012f+.031f*drawTape+.008f*seatTape,
                            .029f+.011f*drawTape+.004f*seatTape,
                            .005f+.008f*drawTape-.042f*seatTape-.042f*settleTape};
                at+=carried;
                if (!left) at+=V{.021f*drawTape+.019f*seatTape,-.020f,.016f+.020f*drawTape+.025f*seatTape};
                wrapPole=left ? V{-.82f+.075f*drawTape,-.149f-.052f*seatTape,-.912f}
                              : V{1.105f+.165f*drawTape,-.345f+.08f*seatTape,-.984f};
                hand=mix(hand,rig.trunk.point(at),wrapGrip);
                elbow=mix(elbow,rig.trunk.dir(wrapPole),wrapGrip);
            }
        }

        if (bow>0) {
            hand=rig.legs[i].b+V{s*.017f,.022f,.122f};
            axis={.04f*s,.311f,-1};
        }
        if (collapse>0) {
            V dropped=shoulder+V{s*.412f,.323f,-.069f};
            hand=mix(hand,dropped,collapse);
            elbow=mix(elbow,{s,.133f,.411f},collapse);
            axis=mix(axis,{s*.771f,.619f,0},collapse);
            clench=mix(clench,.237f,collapse);
        }
        rig.arms[i]=reach(shoulder,hand,elbow,.307f,.274f);
        auto& arm=rig.arms[i];
        float active=striking ? action.impact : 0;
        V fore=unit(arm.c-arm.b);
        float intent=mix(.263f+.363f*ready+.33f*active,.934f,introduction);
        V direction=unit(mix(fore,unit(axis),intent),fore);
        V palm=unit(mix(V{-s,.15f,-.143f},V{-.27f*s,.057f,-1},active));
        if (introduction>0) {
            V wrapping=left ? V{-.187f,-.934f,-.296f} : V{.261f,-.81f,.449f};
            palm=unit(mix(palm,rig.trunk.dir(wrapping),introduction));
        }
        rig.hands[i]=axial(arm.c,direction,palm);
        if (!left && introduction>0) {
            // Supinate just enough to expose the thumb and catch the
            // binding on the index side of the fist.
            float turn=introduction*(1.54f+.156f*accent(t,.166f,.461f,.733f));
            Frame& grip=rig.hands[i];
            grip.x=grip.x*std::cos(turn)+grip.y*std::sin(turn);
            grip.y=cross(grip.z,grip.x);
        }
        if (wrapGrip>0) {
            // Show the back of the resting hand and the outer edge of the
            // curled fingers. The native closure still drives every joint.
            V aim=left ? V{.541f,.827f,-.136f+.192f*liftWrap}
                       : V{-.643f,.672f,.402f+.084f*liftWrap};
            V facing=left ? V{.58f,-.811f,-.385f} : V{-.727f,-.26f,-.644f};
            V axisHeld=mix(fore,unit(rig.trunk.dir(aim)),left?.765f:.545f);
            Frame held=axial(arm.c,axisHeld,rig.trunk.dir(facing));
            rig.hands[i]=interpolate(rig.hands[i],held,wrapGrip);
        }
        rig.closure[i]=clench;
    }
    return rig;
}

bool available(V point) {
    return len2(point)>.000001f && std::isfinite(point.x+point.y+point.z);
}

V relativeTo(const Frame& f,V point) {
    V d=point-f.o;
    return {dot(d,f.x),dot(d,f.y),dot(d,f.z)};
}

// A changing stance needs both planted feet and full-length limbs. Blend
// the direction and bend plane as a rotation, then solve the middle joint
// on the resulting arc. Only a grounded ankle uses a fixed stage target.
Chain blendChain(const Chain& a,const Chain& b,V root,V pole,float t,Frame* shoe) {
    auto plane=[&](const Chain& c) {
        V aim=unit(c.c-c.a,-up);
        V radial=c.b-c.a-aim*dot(c.b-c.a,aim);
        return axial(c.a,aim,len2(radial)>.000001f ? radial : pole);
    };
    Frame arc=interpolate(plane(a),plane(b),t);
    float first=mix(len(a.b-a.a),len(b.b-b.a),t);
    float second=mix(len(a.c-a.b),len(b.c-b.b),t);
    float range=mix(len(a.c-a.a),len(b.c-b.a),t);
    V target=root+arc.z*range;
    if (shoe) {
        float groundA=ramp(a.c.z,.231f,.093f);
        float groundB=ramp(b.c.z,.231f,.093f);
        shoe->o=mix(target,mix(a.c,b.c,t),std::max(groundA,groundB));
        clearFloor(*shoe);
        target=shoe->o;
    }
    V aim=unit(target-root,arc.z);
    float reachLength=clamp(len(target-root),std::max(.00001f,std::abs(first-second)),first+second);
    float along=(sq(first)-sq(second)+sq(reachLength))/(2*reachLength);
    float rise=std::sqrt(std::max(0.f,sq(first)-sq(along)));
    V bend=unit(arc.y-aim*dot(arc.y,aim),unit(cross(aim,arc.x),pole));
    return {root,root+aim*along+bend*rise,root+aim*reachLength};
}

void blendCapture(Rig& result,const Rig& base,float t) {
    const Rig sample=result;
    auto attachment=[&](const Frame& parent,const Frame& a,const Frame& b,V from,V to) {
        return parent.point(mix(relativeTo(a,from),relativeTo(b,to),t));
    };
    result.pelvis=interpolate(base.pelvis,sample.pelvis,t);
    result.trunk=interpolate(base.trunk,sample.trunk,t);
    result.trunk.o=attachment(result.pelvis,base.pelvis,sample.pelvis,base.trunk.o,sample.trunk.o);
    result.head=interpolate(base.head,sample.head,t);
    result.head.o=attachment(result.trunk,base.trunk,sample.trunk,base.head.o,sample.head.o);
    result.stretch=mix(base.stretch,sample.stretch,t);
    result.chest=attachment(result.trunk,base.trunk,sample.trunk,base.chest,sample.chest);
    result.neck=attachment(result.trunk,base.trunk,sample.trunk,base.neck,sample.neck);
    for(int i=0;i<2;++i) {
        float side=float(2*i-1);
        V shoulder=attachment(result.trunk,base.trunk,sample.trunk,base.arms[i].a,sample.arms[i].a);
        V hip=attachment(result.pelvis,base.pelvis,sample.pelvis,base.legs[i].a,sample.legs[i].a);
        result.hands[i]=interpolate(base.hands[i],sample.hands[i],t);
        result.feet[i]=interpolate(base.feet[i],sample.feet[i],t);
        result.arms[i]=blendChain(base.arms[i],sample.arms[i],shoulder,{side,-.7f,-1},t,nullptr);
        result.legs[i]=blendChain(base.legs[i],sample.legs[i],hip,{side*.54f,1,.03f},t,&result.feet[i]);
        result.hands[i].o=result.arms[i].c;
        result.feet[i].o=result.legs[i].c;
    }
}

// Distance-based tread marks follow Motion.bin through flat support.
// Leave room for Daigo's longer left step to reach toe-off.
// Separate left and right marks retain the natural asymmetry of the stride.
void plantStride(Rig& rig,const Person& who,const Pose& p) {
    if (p.fighting || p.variant!=0 || (p.move!=Move::Walk && p.move!=Move::Run)) return;
    constexpr V walk[]={{-.096f,.522f},{.025f,.461f}};
    constexpr V run[]={{-.023f,.452f},{-.003f,.439f}};
    const bool running=p.move==Move::Run;
    const float stride=running?2.74f:1.56f;
    const float gait=ramp(p.speed,.03f,.28f);
    const float clip=p.captured?ramp(p.captureMix,.18f,.98f):0;
    for (int i=0;i<2;++i) {
        float phase=p.t+i*.5f;
        phase-=std::floor(phase);
        const float side=float(2*i-1);
        Frame& shoe=rig.feet[i];
        Chain& leg=rig.legs[i];
        const V centre=shoe.at(0,.048f,-.082f);
        const float on=running?ramp(phase,.009f,.080f)*ramp(phase,.331f,.259f):
                               ramp(phase,.004f,.084f)*ramp(phase,.594f,.493f);
        V mark=running?run[i]:walk[i];
        mark.y-=phase*stride;
        V offset=(mark-centre).xy()*on;
        if (clip<1) {
            // The procedural cycle has a longer flat stance. Ease the
            // leading and trailing ends as the knee nears full extension.
            float t=phase>.84f?phase-1:phase;
            float stance=running?.361f:.57f;
            float y=(stance*.5f-t)*stride;
            float extra=std::max(0.f,std::abs(y)-.234f);
            y-=std::copysign(extra*extra/(extra+(running?.193f:.115f)),y);
            V step={side*.099f,y-side*.008f};
            float planted=ramp(t,-.15f,0)*ramp(t,stance+.156f,stance);
            offset=mix((step-centre).xy()*planted,offset,clip);
        }
        // Settle a slowing walk toward the idle stance. An airborne
        // shoe retains clearance right up to the change to Rest.
        if (!running && gait<1) {
            const float gap=soleClearance(shoe);
            const float amount=1-gait;
            Frame level=Frame{shoe.o}.rotated(side*(i==0?.127f:.118f));
            shoe=interpolate(shoe,level,amount);
            shoe.o.z+=mix(gap,std::min(gap,.017f),amount)-soleClearance(shoe);
        }
        V rest={side*.111f*who.shape.shoulder,side*.059f};
        offset=mix((rest-shoe.o).xy(),offset,gait);
        if (gait>=1 && len2(offset)<1e-12f) continue;
        V shift=(shoe.o-leg.a).xy()+offset;
        const float upper=len(leg.a-leg.b),lower=len(leg.c-leg.b);
        const float radius=std::sqrt(std::max(0.f,sq(upper+lower-.001f)-sq(shoe.o.z-leg.a.z)));
        // Ease into extension for the longer procedural contact interval.
        const float margin=.026f*(1-clip),excess=len(shift)-radius+margin;
        if (excess>0) shift=unit(shift)*std::max(0.f,radius-sq(margin)/(margin+excess));
        const V aim=unit(leg.c-leg.a),thigh=leg.b-leg.a;
        const V pole=thigh-aim*dot(thigh,aim);
        leg=reach(leg.a,leg.a.xy()+shift+up*shoe.o.z,pole,upper,lower);
        shoe.o=leg.c;
    }
}

// Captured positions already include stage placement. Convert them exactly
// once into this fighter's working scale before dressing the moving skeleton.
void retarget(Rig& rig, const Person& who, const Pose& p) {
    if (!p.captured || !(p.captureMix>0)) {
        plantStride(rig,who,p);
        return;
    }
    const Rig basePose=rig;
    const Skeleton& data=*p.captured;
    const float scale=std::max(.0001f,who.shape.height*p.size);
    auto object=[&](V v) {return local(v-p.pos,-p.angle)/scale;};
    V hip=object(data.pelvis),neck=object(data.neck);
    if (!std::isfinite(len2(neck-hip)) || len(neck-hip)<.194f) return;
    V lateral=unit(object(data.shoulders[1])-object(data.shoulders[0]),rig.trunk.x);
    V spread=unit(object(data.hips[1])-object(data.hips[0]),rig.pelvis.x);
    V spine=unit(neck-hip,up);
    V upper=available(data.chest) ? object(data.chest) : mix(hip,neck,.662f);
    rig.pelvis=bone(hip,mix(neck,upper,.674f),spread);
    rig.trunk=bone(mix(hip,upper,.273f),neck,lateral);
    rig.stretch=clamp(len(neck-hip),.399f,.619f);
    rig.chest=upper;
    rig.neck=neck;
    V look=available(data.gaze) ? unit(local(data.gaze-data.eyes,-p.angle),rig.trunk.y) : rig.trunk.y;
    V eyeAxis=available(data.eyes) ? object(data.eyes)-look*.088f : neck+spine*.17f;
    V vertical=available(data.crown) ? unit(object(data.crown)-eyeAxis,spine) : spine;
    rig.head=axial(eyeAxis,vertical,look);
    for(int i=0;i<2;++i) {
        float s=float(2*i-1);
        Chain arm={object(data.shoulders[i]),object(data.elbows[i]),object(data.wrists[i])};
        Chain leg={object(data.hips[i]),object(data.knees[i]),object(data.ankles[i])};
        V fore=arm.c-arm.b;
        if (len2(arm.a-arm.b)>.01f && len2(fore)>.008f) {
            V direction=available(data.knuckles[i]) ? object(data.knuckles[i])-arm.c : fore;
            V palm=rig.hands[i].y;
            rig.arms[i]=arm;
            rig.hands[i]=axial(arm.c,direction,palm);
        }
        if (len2(leg.a-leg.b)>.02f && len2(leg.b-leg.c)>.02f) {
            Frame foot=Frame{leg.c}.rotated(.101f*s);
            if (available(data.toes[i])) {
                // The toe marker sits 39 mm below the ankle in a level shoe.
                // Remove its rest angle before reconstructing the foot axis.
                V target=object(data.toes[i])-leg.c;
                if (len2(target)>.0025f) {
                    float pitch=std::atan2(target.z,len(target.xy()))+std::atan2(.039f,.147f);
                    foot=Frame{leg.c}.rotated(yaw(target),pitch);
                }
            }
            clearFloor(foot);
            // Correcting a noisy toe marker at contact can lift the ankle.
            // Resolve the knee on the original recording's bend plane so the
            // tibia keeps its measured length even on a fully planted step.
            if (foot.o.z-leg.c.z>.00001f) {
                leg=blendChain(leg,leg,leg.a,{s*.54f,1,.03f},0,&foot);
                foot.o=leg.c;
            } else leg.c=foot.o;
            rig.feet[i]=foot;
            rig.legs[i]=leg;
        }
    }
    if (p.captureMix<1) blendCapture(rig,basePose,p.captureMix);
    plantStride(rig,who,p);
}

// A parallel-transport frame keeps both sides of the elbow and knee connected
// through deep flexion. No spheres, separate caps, or cuts at the joint.
struct Limb {
    Chain joints;
    V lateral,lower,upper;
    float split;
    Limb(const Chain& c,V x):joints(c) {
        lower=unit(c.b-c.c,up);upper=unit(c.a-c.b,up);
        float first=len(c.b-c.c),second=len(c.a-c.b);
        split=clamp(first/std::max(.001f,first+second),.369f,.619f);
        V fallback=unit(cross(std::abs(upper.z)<.81f ? up : V{0,1,0},upper),{1,0,0});
        lateral=unit(x-upper*dot(x,upper),fallback);
    }
    Frame station(float u) const {
        float blendWidth=.131f;
        float lo=split-blendWidth,hi=split+blendWidth;
        V o,z;
        if (u<=lo) {o=mix(joints.c,joints.b,u/split);z=lower;}
        else if (u>=hi) {o=mix(joints.b,joints.a,(u-split)/(1-split));z=upper;}
        else {
            float t=(u-lo)/(hi-lo);
            V p0=mix(joints.c,joints.b,lo/split);
            V p1=mix(joints.b,joints.a,(hi-split)/(1-split));
            V a=mix(p0,joints.b,t),b=mix(joints.b,p1,t);
            o=mix(a,b,t);z=unit(b-a,lower);
        }
        // Minimal rotation from the proximal cross section to this tangent.
        V turnAxis=cross(upper,z);
        V x=lateral+cross(turnAxis,lateral)+cross(turnAxis,cross(turnAxis,lateral))/
            std::max(.0001f,1+dot(upper,z));
        x=unit(x-z*dot(x,z),lateral);
        return {o,x,cross(z,x),z};
    }
};

// Read the actual posed triangles for bindings, seams and topstitching. This
// also works at lower detail where an analytic offset could float or clip.
struct StitchGrid {
    struct Sample { V p,n; Color color; };
    size_t first;
    int cols,rows;
    Sample sample(const Mesh& m,float u,float v) const {
        float x=clamp(u)*cols,y=clamp(v)*rows;
        int i=std::min(int(x),cols-1),j=std::min(int(y),rows-1);
        float du=x-i,dv=y-j;
        size_t index=first+size_t((cols+1)*j+i);
        const auto& a=m.v[index];
        const auto& b=m.v[index+size_t(du>dv?1:cols+1)];
        const auto& c=m.v[index+size_t(cols+2)];
        float wa=1-std::max(du,dv),wb=std::abs(du-dv),wc=std::min(du,dv);
        return {a.p*wa+b.p*wb+c.p*wc,unit(a.n*wa+b.n*wb+c.n*wc,a.n),a.ink.color*wa+b.ink.color*wb+c.ink.color*wc};
    }
    V raised(const Mesh& m,float u,float v,float height) const {
        auto point=sample(m,u,v);
        return point.p+point.n*height;
    }
};

void joinNormals(Mesh& m,size_t i,size_t j) {
    Vertex& a=m.v[i];Vertex& b=m.v[j];
    a.n=b.n=unit(a.n+b.n,a.n);
}

// A vest and its arms share these rings. The sleeve opening follows the
// shoulder blade. Advancing or lifting a shoulder changes the armhole cut.
Frame shoulderFrame(const Rig& rig) {
    Frame shoulder=rig.trunk.shifted(0,.001f,.392f*rig.stretch/.52f);
    shoulder.o=mix(shoulder.o,(rig.arms[0].a+rig.arms[1].a)*.5f,.73f);
    return shoulder;
}

int sleeveSteps(const Person& who) { return who.density(12,16,24); }

struct ArmOpening {
    Frame socket;
    float side,breadth,depth,press,lift;
    ArmOpening(const Person& who,const Rig& rig,int i):
        socket(shoulderFrame(rig)),side(float(2*i-1)),
        breadth(who.shape.shoulder),depth(.68f+.32f*who.shape.bulk) {
        V relative=rig.arms[i].a-socket.o;
        socket.o+=socket.z*(dot(relative,socket.z)*.79f)+socket.y*(dot(relative,socket.y)*.58f);
        V arm=unit(rig.arms[i].b-rig.arms[i].a,-socket.z);
        press=dot(arm,socket.y);
        lift=ramp(dot(arm,socket.z),-.75f,.85f);
    }
    V point(float front,float high) const {
        float under=clamp(-high),top=clamp(high);
        float x=(.16f-.012f*sq(front)+.009f*top-.009f*under)*breadth;
        x+=.009f*press*sq(front);
        float y=.004f+.017f*press+front*(.088f*depth+.007f*clamp(press));
        float z=-.043f+high*(.105f-.012f*under)+.023f*lift;
        return socket.at(side*x,y,z);
    }
};

// A signed ridge with a soft trough on the low side. All dimensions are
// expressed in the unwrapped coordinates of the garment or muscle.
float ridge(float offset,float width) {
    float t=offset/width;
    float crown=clamp(1-t*t);
    float valley=clamp(1-sq((t+1.24f)*.839f));
    return crown*crown-.613f*valley*valley;
}

// Move a perpendicular vector with the shortest rotation between two axes.
V carry(V x,V from,V to) {
    V c=cross(from,to);
    V result=x+cross(c,x)+cross(c,cross(c,x))/std::max(.00001f,1+dot(from,to));
    return unit(result-to*dot(result,to),x);
}

// A circular bend at the elbow gives the forearm and upper arm a continuous
// tangent. The inner crease can compress while the olecranon stays prominent.
struct ArmCurve {
    V elbow,fore,humerus,hinge,lateral;
    float angle,halfCos,radius,tangent,foreLength,upperLength;
    ArmCurve(const Chain& chain,const ArmOpening& opening):
        elbow(chain.b),fore(unit(chain.b-chain.c,up)),humerus(unit(chain.a-chain.b,up)),
        foreLength(len(chain.b-chain.c)),upperLength(len(chain.a-chain.b)) {
        V outward=opening.socket.x*opening.side;
        lateral=carry(opening.socket.z*opening.side,-outward,humerus);
        hinge=unit(cross(fore,humerus),lateral);
        float cosine=clamp(dot(fore,humerus),-1,1);
        angle=std::acos(cosine);
        halfCos=std::max(.071f,std::sqrt(.5f+.5f*cosine));
        float halfTan=std::sqrt(.5f-.5f*cosine)/halfCos;
        radius=std::min(.053f,.32f*std::min(foreLength,upperLength)/std::max(halfTan,.001f));
        tangent=radius*halfTan;
    }
    Frame station(float d) const {
        V center,z;
        if (d<=-tangent || d>=tangent) {
            z=d<0 ? fore : humerus;
            center=elbow+z*d;
        } else {
            float a=angle*.5f*(1+d/tangent);
            z=unit(fore*std::cos(a)+cross(hinge,fore)*std::sin(a),fore);
            center=elbow-fore*tangent+cross(hinge,fore-z)*radius;
        }
        V x=carry(lateral,humerus,z);
        return {center,x,cross(z,x),z};
    }
};

// A draw call uses the same ring spacing for skin and the fastening seam.
// Profiles are evaluated once per section, independent of radial density.
struct ArmProfile {
    Frame basis;
    V inner;
    float fore,upper,elbow,bulge,flexors,extensors,biceps,triceps,compression,bone,thickness,crease;
    ArmProfile(const ArmCurve& curve,float d,float effort,float bulk) {
        basis=curve.station(d);
        inner=cross(curve.hinge,basis.z);
        fore=1+d/curve.foreLength;
        upper=d/curve.upperLength;
        float proximal=ramp(d,-.042f,.052f);
        elbow=bump(d,.049f);
        bulge=bump(fore-.697f,.313f);
        flexors=bump(fore-.747f,.222f);
        extensors=bump(fore-.784f,.372f);
        biceps=bump(upper-.401f,.224f);
        triceps=bump(upper-.421f,.306f);
        float thick=.0308f+.0117f*ramp(fore,.027f,.523f)+.0078f*bulge;
        thick=mix(thick,.045f+.0137f*ramp(upper,.037f,.398f),proximal);
        thickness=thick*(.79f+.21f*bulk)+(.027f*bulge+.046f*biceps)*(bulk-1);
        float hinge=ramp(curve.angle,.39f,1.986f);
        compression=hinge*bump(d,std::max(.026f,curve.tangent*1.24f));
        bone=(.006f+curve.radius*(1/curve.halfCos-1))*hinge*bump(d,.055f);
        crease=hinge*bump(d-.002f,.012f);
        biceps*=.86f+.27f*effort;
    }
};

// A wound cotton band is cut on a slight bias. Each turn laps over the
// last, leaving a rolled lip, a recessed edge and unevenly bleached yarn.
void winding(Mesh& m,const Person& who,const Frame& wrist,float side,float shape,
             const ArmCurve* nativeCurve=nullptr) {
    // The native forearm fills out toward the ulna. The distal end turns
    // with the thumb while the wider end turns only partway with the hand.
    V ulnar{side,0,0},proximal=ulnar;
    if (nativeCurve) {
        V across=-nativeCurve->humerus+wrist.z*dot(nativeCurve->humerus,wrist.z);
        V direction=unit(across,wrist.x*side);
        V inWrist{dot(direction,wrist.x),dot(direction,wrist.y),0};
        proximal=mix(ulnar,inWrist,ramp(len(across),.067f,.354f));
    }
    const int turns=who.density(3,4,6);
    int rows=turns*who.density(2,3,4)+1;
    const int radial=who.density(10,14,20);
    const float length=who.id==0?.114f:.081f+.009f*float(who.id%4);
    auto windingPoint=[&](float u,float v) {
        float a=tau*u,sn=std::sin(a),cs=std::cos(a);
        float t=v*float(rows),wind=clamp((t-.5f)/float(rows-1));
        float step=wind*float(turns),phase=step-std::floor(step);
        float tilt=.0083f*std::sin(a+step*.529f)+.0042f*std::sin(2*a+.91f*side);
        float d=mix(-.013f,length,wind)+tilt+.0037f*std::sin(5*wind+side);
        float crimp=std::sin(7*a+wind*4.9f+1.11f*side);
        float lip=ramp(phase,.43f,.87f)-.28f*ramp(phase,.426f,.003f);
        float edge=1-ramp(t,0,1)*ramp(t,float(rows),float(rows-1));
        float layers=.0049f+.00121f*lip+.00086f*crimp+.00056f*std::cos(step*2.37f)+.00087f*std::sin(3*a+step*.33f);
        layers-=.00204f*edge;
        float progression=ramp(d,-.023f,.153f);
        float thickness=(.031f+.0146f*progression)*shape+layers;
        float depth=(.0258f+.0187f*progression)*shape+layers;
        float dye=.801f+.142f*lip-.113f*edge+.084f*crimp+.058f*std::sin(3*a-1.31f*step);
        Paint paint=tone(who.tape,dye);
        paint.gloss=.058f+.024f*lip;
        if (nativeCurve) {
            // Fit measured wrist cross sections. Continue the taper through
            // the angled edge, including the folded lip at each turn.
            const float extent=clamp(d/.114f,0,1.16f);
            const float wristEnd=1-ramp(d,.003f,.037f);
            const float pad=1-ramp(d,.022f,.072f);
            const float angular=.045f*(1/std::cos(pi/radial)-1);
            const float heel=.0028f*wristEnd*clamp(-.66f*side*sn-.75f*cs);
            const float fold=.0048f+.61f*(layers-.0049f)+.0014f*edge+angular+heel;
            const float x=.0397f+.0097f*extent+.005f*wristEnd+.0037f*pad+fold;
            const float y=.0318f+.0089f*extent+.0123f*sq(extent)+.004f*pad+fold;
            V offset=mix(ulnar,proximal,.43f*clamp(extent))*(.0016f+.0112f*extent);
            offset.x+=side*(.0026f*wristEnd-.0011f*bump(d-.047f,.024f));
            offset.y-=.0032f*sq(extent)+.0034f*pad;
            return Point{offset+V{x*sn,y*cs,d},paint};
        }
        return Point{{thickness*sn,depth*cs,d},paint};
    };
    StitchGrid turnsGrid{m.v.size(),radial,rows};
    panel(m,wrist,radial,rows,true,{.266f,length+.013f},windingPoint);
    if(who.detail>0) {
        // The last diagonal pass overlaps the wrist-side turns.
        panel(m,Frame{},radial,4,false,{.221f,.033f},[&](float u,float v){
            float x=.09f+.82f*u;
            float y=.259f+.132f*std::sin(tau*x+.377f*side)+v*.231f;
            float edge=.00064f+.00168f*std::sin(pi*v);
            V pt=turnsGrid.raised(m,x,y,edge);
            float wear=.837f+.047f*std::sin(37.32f*u)+.109f*std::sin(1.27f*pi*v);
            return Point{pt,tone(who.tape,wear)};
        });
    }
    if (who.detail<2 || who.id!=0) return;
    for(int k=0;k<9;++k) {
        float u=.25f+.49f*std::sin(19.61f*k+side);
        float v=k%3==1 ? .021f : .978f;
        Point edge=windingPoint(u,v);
        V rad={std::sin(u*tau),std::cos(u*tau),0};
        V along=cross(up,rad);
        V loose=along*(.0047f*std::sin(4.36f*k))+rad*.0023f+up*(v<.5f?-.004f:.006f);
        panel(m,wrist,1,2,false,{.0013f,.006f},[&](float x,float y) {
            return Point{edge.xyz+loose*y+along*((x-.5f)*.0013f*(1-.793f*y))+rad*(.001f*y*(1-y)),
                         tone(edge.paint,1.32f-.26f*y)};
        });
    }
}

#include "DaigoRim.inl"

// Transfer the native opening into the garment frame. The native twists
// are attached at one third and two thirds of the bind length.
struct ShoulderRim {
    struct Sample { V p,n,contact; float clearance=0; };
    Sample edge[40];
    V centre;

    void pose(const Chain& arm,int i,V upper,V forward,V axis,V front,float roll,float mass) {
        const float side=float(2*i-1);
        const float length=i==0?.276021f:.270012f;
        const V stretch=arm.b-arm.a-axis*(mass*length);
        auto turn=[&](float angle,V shift) {
            const V y=front*std::cos(angle)+cross(axis,front)*std::sin(angle);
            return Frame{arm.a+shift,cross(y,axis)*side,y,axis};
        };
        const V chestY=unit(forward-upper*dot(forward,upper));
        const Frame chest{arm.a,cross(chestY,upper)*side,chestY,upper};
        const Frame base=turn(roll,{});
        const Frame a=turn(roll*(.22f+.78f*.33f),stretch*.33f);
        const Frame b=turn(roll*(.22f+.78f*.67f),stretch*.67f);
        const V from=base.dir({-.034267f,.595897f,.802330f});
        const V to=unit(arm.c-arm.b);
        const V spin=cross(from,to);
        auto swing=[&](V v) {
            return v+cross(spin,v)+cross(spin,cross(spin,v))/std::max(.00001f,1+dot(from,to));
        };
        const float scale=mix(1.f,mass,.48f);
        const Frame fore{arm.b-swing(axis)*(length*scale),swing(base.x),swing(base.y),swing(axis)};
        centre={};
        for(int j=0;j<40;++j) {
            const auto& s=daigoRim[i][j];
            const V p=V{float(s.x),float(s.y),float(s.z)}*.0001f;
            const float c=s.chest*.0001f,u=s.upper*.0001f,t=s.twist01*.0001f,f=s.fore*.0001f;
            const float other=1-c-u-t-f;
            edge[j].p=chest.point(p*mass)*c+base.point(p*mass)*u+a.point(p*mass)*t+
                      b.point(p*mass)*other+fore.point(p*scale)*f;
            auto normal=[&](V n) {
                return unit(chest.dir(n)*c+base.dir(n)*u+a.dir(n)*t+b.dir(n)*other+fore.dir(n)*f);
            };
            edge[j].n=normal({float(s.nx),float(s.ny),float(s.nz)});
            edge[j].contact=normal({float(s.mx),float(s.my),float(s.mz)});
            centre+=edge[j].p*(1.f/40);
        }
    }

    Sample at(V direction,V axis) const {
        const V plane=cross(axis,direction);
        const Sample* before=&edge[39];
        float lo=dot(before->p-centre,plane);
        for(const auto& after:edge) {
            const float hi=dot(after.p-centre,plane);
            if((lo<0)!=(hi<0) && dot(after.p-centre,direction)>0) {
                const float f=lo/(lo-hi);
                return {mix(before->p,after.p,f),unit(mix(before->n,after.n,f)),
                        unit(mix(before->contact,after.contact,f))};
            }
            before=&after;
            lo=hi;
        }
        return {centre+direction*.075f,direction,direction};
    }
};
// The assembled body begins below the shoulder. Follow the same upper-arm
// roll as the native twists, then ease the fabric over the deltoid into
// the exact front and back armhole vertices. All dimensions are metres.
void nativeShoulder(Mesh& m,const Person& who,const Rig& rig,int i,
                    const ArmOpening& opening,const ArmCurve& curve) {
    // Daigo wears a cutaway top. Ren keeps the teal sleeves.
    const bool sleeve=who.id!=0;
    const Chain& arm=rig.arms[i];
    const Frame& socket=opening.socket;
    const float side=opening.side;
    const V across=rig.arms[1].a-rig.arms[0].a;
    const float mass=clamp(1.f+.65f*(len(across)/.404f-1.f),.92f,1.10f);
    const V rightAxis=unit(across,socket.x);
    const V forward=unit(cross(rig.neck-rig.pelvis.o,rightAxis),socket.y);
    const V vertical=cross(rightAxis,forward);
    const V upper=unit(rightAxis*(side*.607f)+forward*.027f-vertical*.795f);
    const V lower=unit(rightAxis*(side*.504f)+forward*.617f-vertical*.604f);
    const V axis=-curve.humerus;
    const V front=carry(unit(forward-upper*dot(forward,upper)),upper,axis);
    const V initial=carry(unit(lower-upper*dot(lower,upper)),upper,axis);
    const V bend=-curve.fore+axis*dot(curve.fore,axis);
    const float roll=std::atan2(dot(axis,cross(initial,bend)),dot(initial,bend))*
                     ramp(len(bend),.035f,.345f);
    const V forwardArm=cross(curve.humerus,curve.lateral);
    const V outward=socket.x*side;
    const int radial=sleeveSteps(who);
    const int capRows=who.density(5,7,10);
    const int bandRows=sleeve?7:8;
    const int rows=bandRows+capRows;
    const size_t first=m.v.size();
    // The missing upper end spans 46 to 51 percent of the bind length.
    // The inside of the hem turns back into the arm, sealing oblique views.
    const float cuff=sleeve?.626f:.615f;
    const float start=.395f;
    ShoulderRim::Sample rim[24];
    if(!sleeve) {
        ShoulderRim native;
        native.pose(arm,i,upper,forward,axis,front,roll,mass);
        for(int j=0;j<radial;++j) {
            const float angle=tau*float(j)/radial;
            const V ray=curve.lateral*std::sin(angle)+forwardArm*std::cos(angle);
            rim[j]=native.at(ray,axis);
        }
        // Circumscribe the measured opening with the current garment
        // polygon. Only the columns at a tight bend need extra clearance.
        for(int j=0;j<radial;++j) {
            auto& a=rim[j];
            auto& b=rim[(j+1)%radial];
            const V tangent=unit(cross(b.p-a.p,axis));
            const V normal=dot(a.p-native.centre,tangent)>0?tangent:-tangent;
            float reach=0;
            for(const auto& sample:native.edge) reach=std::max(reach,dot(sample.p-a.p,normal));
            auto extend=[&](ShoulderRim::Sample& sample) {
                const V r=sample.p-native.centre;
                const V ray=unit(r-axis*dot(axis,r));
                sample.clearance=std::max(sample.clearance,reach/std::max(.45f,dot(normal,ray)));
            };
            extend(a);
            extend(b);
        }
    }
    auto section=[&](float fraction,V direction,float ease,int column) {
        if(!sleeve) {
            const auto& skin=rim[column];
            const float axial=curve.upperLength*fraction-dot(skin.p-arm.a,axis);
            // Approximate the radius change with the two measured slopes.
            // At the contact line their average spans the native contour.
            auto taper=[&](V n) {return dot(n,axis)/std::max(.56f,dot(n,direction));};
            const float run=std::max(.005f,.565f*curve.upperLength-dot(skin.p-arm.a,axis));
            const float slope=mix(taper(skin.n),taper(skin.contact),.5f*clamp(axial/run));
            const float margin=.0008f+.00115f*ramp(axial,.001f,.010f);
            return skin.p+axis*axial+direction*(skin.clearance+(margin+ease)*mass-slope*axial);
        }
        const float spin=roll*(.22f+.78f*fraction);
        const V y=front*std::cos(spin)+cross(axis,front)*std::sin(spin);
        const V x=cross(y,axis)*side;
        const float atCuff=ramp(fraction,.46f,.63f);
        const float rx=.080f-.004f*atCuff,ry=.089f-.004f*atCuff;
        const float angular=.082f*(1/std::cos(pi/radial)-1);
        const float inner=clamp(dot(direction,x));
        const float radius=1.f/std::sqrt(sq(dot(direction,x)/rx)+sq(dot(direction,y)/ry))+
                           angular+.0048f*inner*(1-atCuff);
        const V offset=x*(.026f-.0017f*atCuff)-y*.0075f;
        return arm.a+axis*(curve.upperLength*fraction)+(offset+direction*(radius+ease))*mass;
    };
    panel(m,Frame{},radial,rows,true,{.505f,.244f},[&](float u,float v) {
        const int row=int(v*rows+.5f);
        const int column=int(u*radial+.5f)%radial;
        const float sn=std::sin(tau*u),cs=std::cos(tau*u);
        const float high=sn*side,top=.5f+.5f*high;
        const V direction=curve.lateral*sn+forwardArm*cs;
        if(row<=bandRows) {
            if(sleeve) {
                constexpr float stations[]={.042f,.014f,0,.023f,.128f,.163f,.579f,1};
                constexpr float lip[]={-.051f,-.004f,.0004f,.0023f,.0021f,.0005f,.0002f,0};
                constexpr float shade[]={.39f,.47f,.74f,1.09f,.99f,.68f,.91f,.95f};
                const float station=mix(cuff,start,stations[row]);
                const float crease=.0011f*std::sin(5*tau*u+3*v)*std::sin(pi*stations[row]);
                return Point{section(station,direction,lip[row]+crease,column),tone(who.top,shade[row])};
            }
            // Cross the skin over several rows, away from the open cut.
            const float station=mix(cuff,start,float(row)/bandRows);
            const float sink=.018f*ramp(station,.542f,cuff);
            Paint skin=tone(who.skin,.789f-.042f*clamp(-high));
            skin.gloss=-.594f;
            return Point{section(station,direction,-sink,column),skin};
        }
        const float t=float(row-bandRows)/capRows;
        const float belly=std::sin(pi*t);
        const V base=section(start,direction,0,column);
        const V edge=opening.point(cs,high);
        const V span=edge-base;
        const float pull=.55f*clamp(dot(span,curve.humerus)*.57f,.008f,.10f)+.45f*(.012f+.089f*top);
        const float reach=.49f*clamp(-dot(span,outward)*.663f,.003f,.125f)+.51f*(.009f+.101f*top);
        const V p1=base+curve.humerus*pull+direction*((.005f+.012f*top)*mass);
        const V p2=edge+outward*(reach*mass)+socket.y*(.012f*cs)-socket.z*(.007f*top);
        const V a=mix(base,p1,t),b=mix(p1,p2,t),c=mix(p2,edge,t);
        V p=mix(mix(a,b,t),mix(b,c,t),t);
        const V normal=unit(mix(direction,outward,t),outward);
        if(sleeve) {
            const float fold=std::sin(6*tau*u+.83f*side+5*t)*(.29f+sq(1-top));
            p+=normal*(.0028f*belly*fold);
            return Point{p,tone(who.top,.95f-.17f*t-.092f*clamp(-high)+.066f*fold*belly)};
        }
        const float head=clamp(high+.31f);
        const float groove=ridge(cs-.52f+.18f*t,.196f)+.79f*ridge(-cs-.56f,.232f);
        const float sculpt=head*(.0051f*belly-.0033f*groove-.003f*bump(t-.17f-.15f*sq(cs),.12f));
        p+=normal*(belly*sculpt);
        // Taper the front and rear heads of the deltoid into the upper arm.
        // Leave the short spans at the armpit and the native return alone.
        const float exposed=ramp(high,-.14f,.58f)*ramp(dot(span,curve.humerus),.067f,.170f);
        const float divide=bump(cs-.25f-.56f*t,.28f)+.74f*bump(cs+.30f+.48f*t,.31f);
        const float taper=bump(t-.14f-.09f*sq(cs),.19f);
        const float relief=.0032f*belly-(.007f+.0018f*sq(cs))*taper-.0031f*divide;
        p+=direction*(mass*exposed*ramp(t,0,.235f)*ramp(t,.76f,.34f)*relief);
        Paint skin=tone(who.skin,.789f+5*sculpt-.072f*sq(t)-.042f*clamp(-high));
        skin.gloss=-.594f+.065f*belly*head;
        return Point{p,skin};
    });
    // Use the skinned native normals across the overlap, then fade into
    // the procedural deltoid. The hidden return never catches a highlight.
    if(!sleeve) for(int row=0;row<=rows;++row) for(int column=0;column<=radial;++column) {
        auto& vertex=m.v[first+size_t(row*(radial+1)+column)];
        // Explicit skin UVs use xy. The sign of z identifies the native
        // arm and its magnitude follows the same actor scale as xy.
        vertex.uvw.z=side;
        if(row>bandRows) continue;
        const auto& skin=rim[(column+radial/2)%radial];
        const float blend=ramp(float(row),5.f,float(bandRows));
        const V target=mix(skin.contact,skin.n,ramp(float(row),2.f,4.f));
        vertex.n=unit(mix(target,vertex.n,blend));
        vertex.ink.color=vertex.ink.color*mix(Color{1.01f,.98f,.935f},Color{1,1,1},blend);
    }
}


void forearm(Mesh& m,const Person& who,const Rig& rig,int i) {
    const Chain& arm=rig.arms[i];
    const ArmOpening opening(who,rig,i);
    const ArmCurve curve(arm,opening);
    const Frame& socket=opening.socket;
    float side=opening.side,bulk=who.shape.bulk;
    V outward=socket.x*side;
    const Frame& hand=rig.hands[i];
    V wide=carry(hand.x,-hand.z,curve.fore);
    V dorsum=cross(curve.fore,wide);
    V thumb=-side*wide;
    Frame wrist{arm.c,wide,dorsum,curve.fore};
    float flex=clamp(.42f*rig.closure[i]+.57f*ramp(curve.angle,.12f,2.1f)+.18f*rig.activity);
    float mass=(.68f+.32f*bulk)*(who.id==0?.887f:1);
    float definition=who.woman?.65f:who.id==4?.73f:who.id==0?1.12f:1;
    float wristSize=.79f+.21f*bulk;
    int radial=sleeveSteps(who);
    if (rig.nativeArms) {
        nativeShoulder(m,who,rig,i,opening,curve);
        winding(m,who,wrist,side,wristSize,&curve);
        return;
    }
    int foreRows=who.density(6,10,16),upperRows=who.density(4,6,9);
    int capRows=who.density(5,7,11),armRows=foreRows+upperRows;
    float junction=curve.upperLength*.473f;
    auto muscle=[&](const ArmProfile& r,float sn,float cs) {
        V normal=r.basis.x*sn+r.basis.y*cs;
        float inside=dot(normal,r.inner),outside=sn*side;
        float bend=ramp(curve.angle,.188f,1.31f);
        float anterior=mix(cs,inside,.728f*bend);
        float back=clamp(-anterior),front=clamp(anterior);
        float radialSide=dot(normal,thumb),dorsal=dot(normal,dorsum);
        float styloid=ramp(r.fore,.689f,.069f);
        // Pronator and extensor masses run obliquely, with a visible
        // flat along the ulna and a narrow bony wrist under the binding.
        float brachio=clamp(radialSide+.23f*dorsal);
        float extensor=clamp(dorsal+.287f*radialSide);
        float forePart=.0076f*r.extensors*sq(brachio)+.0055f*r.flexors*sq(clamp(-dorsal))+
                       .0048f*r.bulge*sq(extensor)-.0081f*styloid*sq(dorsal);
        float foreLine=ridge(radialSide-.29f+.62f*(r.fore-.5f),.313f)*clamp(dorsal);
        float furrow=ridge(radialSide+.55f-.39f*(r.fore-.5f),.312f)*clamp(dorsal);
        float sinew=r.extensors*(foreLine*.00394f+furrow*.0031f);
        float artery=ridge(radialSide-.02f+.117f*std::sin(7.3f*r.fore+side),.146f)*
                     sq(clamp(dorsal))*bump(r.fore-.563f,.306f);
        // The biceps tightens into the elbow. The longer triceps heads
        // extend in the opposite direction to the posterior shoulder.
        float upperPart=(.0117f+.0068f*flex)*r.biceps*sq(front)+.01f*r.triceps*sq(back);
        float head=ridge(anterior+.437f-.32f*r.upper,.317f)*r.triceps*clamp(outside);
        float line=ridge(anterior-.174f-.49f*r.upper,.247f)*r.biceps*clamp(outside);
        float separation=.0052f*head-.0037f*line+.0029f*r.biceps*sq(clamp(outside));
        float core=who.id==0 ? .927f+.073f*styloid : .975f+.025f*styloid;
        float radius=r.thickness*core+mass*(upperPart+forePart)+definition*(sinew+separation+.0013f*artery);
        float inner=clamp(inside),outer=clamp(-inside);
        float squeeze=clamp(r.compression*(1.21f*sq(inner)));
        radius=mix(radius,std::min(radius,.79f*curve.radius),squeeze);
        radius+=r.bone*sq(outer)-(.003f*r.crease)*inner;
        float relief=(sinew+separation)*definition;
        float pigment=.913f+relief*23+.055f*r.biceps*front+.041f*r.bulge*extensor-
                      .112f*r.elbow-.174f*r.crease*inner-.041f*squeeze-.049f*artery;
        Paint ink=tone(who.skin,pigment);
        ink.color=ink.color*Color{1+.048f*r.elbow-.045f*artery,1-.034f*r.elbow,1-.042f*r.elbow+.046f*artery};
        ink.gloss+=.053f*r.bulge*extensor+.039f*r.biceps*front+.027f*outer;
        return Point{r.basis.o+normal*radius,ink};
    };
    ArmProfile ring(curve,0,flex,bulk);
    const ArmProfile last(curve,junction,flex,bulk);
    StitchGrid skinGrid{m.v.size(),radial,armRows+capRows};
    panel(m,Frame{},radial,armRows+capRows,true,{.344f,.657f},[&](float u,float v) {
        int row=int(v*float(armRows+capRows)+.5f);
        float sn=std::sin(tau*u),cs=std::cos(tau*u);
        if (row<=armRows) {
            if (u==.5f) {
                float d=row<foreRows ? curve.foreLength*(float(row)/float(foreRows)-1) :
                                        junction*float(row-foreRows)/float(upperRows);
                ring=ArmProfile(curve,d,flex,bulk);
            }
            return muscle(ring,sn,cs);
        }
        // The three lobes of the deltoid flow directly into the armhole.
        // No radial projection onto a ball and no averaged shoulder normals.
        float t=float(row-armRows)/float(capRows),high=side*sn,part=.5f+.5f*high;
        Point from=muscle(last,sn,cs);
        V end=opening.point(cs,high);
        V span=end-from.xyz;
        V radialDir=last.basis.x*sn+last.basis.y*cs;
        float along=clamp(dot(span,curve.humerus)*.57f,.008f,.10f);
        float across=clamp(-dot(span,outward)*.663f,.003f,.125f);
        float reach=.009f+.101f*part;
        float pull=.55f*along+.45f*(.012f+.089f*part);
        float insertion=.49f*across+.51f*reach;
        V p1=from.xyz+curve.humerus*pull+radialDir*(.009f+.012f*part)*mass;
        V p2=end+outward*insertion*mass+socket.y*(.012f*cs)-socket.z*(.007f*part);
        V a=mix(from.xyz,p1,t),b=mix(p1,p2,t),c=mix(p2,end,t);
        V skin=mix(mix(a,b,t),mix(b,c,t),t);
        float belly=std::sin(pi*t);
        float head=clamp(high+.29f);
        float groove=ridge(cs-.547f+.211f*(t-.5f),.212f)+.73f*ridge(-cs-.551f,.247f);
        float insertionLine=bump(t-.194f-.164f*sq(cs),.103f)*head;
        float sculpt=.0052f*belly*head-.0031f*groove*head-.0038f*insertionLine;
        skin+=unit(mix(radialDir,outward,t),outward)*(belly*sculpt*definition);
        float shade=.929f+.053f*belly+9.81f*sculpt-.125f*sq(t)-.096f*clamp(-high);
        Paint ink=tone(who.skin,shade);
        ink.gloss+=.086f*belly*head;
        return Point{skin,blend(from.paint,ink,ramp(t,0,.243f))};
    });
    if(who.detail>0) {
        // Three low, tapering arcs track the extensor tendons up the
        // dorsal forearm. Their sides lie directly on the posed skin.
        Frame low=curve.station(-.5f*curve.foreLength);
        float longitude=.5f+std::atan2(dot(dorsum,low.x),dot(dorsum,low.y))/tau;
        int count=who.density(0,1,3);
        for (int j=0;j<count;++j) {
            constexpr int cols=4,maxSteps=14;
            int steps=who.density(4,9,maxSteps);
            float start=j==2?.631f:.427f;
            float reach=j==1?.813f:j==2?.879f:.968f;
            float rise=j==0?.00107f:.00079f;
            V underlying[(cols+1)*(maxSteps+1)];
            int index=0;
            size_t first=m.v.size();
            panel(m,Frame{},cols,steps,false,{.0084f,(reach-start)*.274f},[&](float u,float v) {
                float arc=j==0?.52f-.42f*v+.085f*std::sin(8*v+side):
                          j==1?-.633f+.271f*v+.067f*std::sin(5*v):.26f+.439f*v;
                float taper=.198f+.802f*std::sin(pi*v);
                float x=longitude+side*arc/tau+(u-.5f)*.025f*taper;
                float y=mix(start,reach,v)*foreRows/float(armRows+capRows);
                auto surface=skinGrid.sample(m,x-std::floor(x),y);
                float bulge=sq(std::sin(pi*u))*std::sin(pi*v);
                V point=surface.p+surface.n*(.00017f+rise*bulge*definition);
                Paint paint=who.skin;
                paint.color=surface.color*Color{1-.051f*bulge,1-.008f*bulge,1+.027f*bulge};
                underlying[index++]=surface.n;
                return Point{point,paint};
            });
            for(int k=0;k<index;++k) {
                Vertex& vertex=m.v[first+size_t(k)];
                float weight=.52f*std::sin(pi*float(k/(cols+1))/steps)*std::sin(pi*float(k%(cols+1))/cols);
                vertex.n=unit(mix(underlying[k],vertex.n,weight),underlying[k]);
            }
        }
    }
    winding(m,who,wrist,side,wristSize);
}

// A single palm opening separates into four rounded rectangular roots.
// Neighbouring fingers share the web between them. The public attachment
// and knuckle marker stay at the original skeletal positions.
int handSides(const Person& who,int fingers) {
    return 2*(fingers*who.density(2,2,4)+who.density(1,2,2));
}

V handWeb(const Person& who,float side,float scale,float u,int digit=-1) {
    int fingers=digit<0?4:1;
    float width=float(fingers*who.density(2,2,4)),edge=float(who.density(1,2,2));
    float perimeter=2*(width+edge);
    float t=perimeter*u+.5f*width;
    if (t>=perimeter) t-=perimeter;
    float q,face;
    if (t<=width) {q=t/width;face=1;}
    else if (t<=width+edge) {q=1;face=1-2*(t-width)/edge;}
    else if (t<=2*width+edge) {q=1-(t-width-edge)/width;face=-1;}
    else {q=0;face=2*(t-2*width-edge)/edge-1;}
    float rank=digit<0?q*4:q+(side<0?3-digit:digit);
    float x=.5f*rank-1;
    float bone=sq(std::sin(pi*rank));
    float depth=.0211f+.00142f*bone-.0071f*sq(sq(x));
    return {.0418f*x*scale,depth*face,.052f-.0048f*x*side-.0042f*sq(x)};
}

// The index and middle knuckles define the punch plane. The ring and little
// fingers step back from it, with independent lengths, natural splay and curl.
void finger(Mesh& m,const Frame& hand,int digit,float side,float bend,float breadth,
            const Person& who,const StitchGrid& palmGrid,bool bound) {
    struct Digit { float knuckle,proximal,middle,distal,width; };
    constexpr Digit pattern[]={{.080f,.042f,.024f,.019f,.0113f},
                               {.082f,.044f,.028f,.021f,.0116f},
                               {.077f,.042f,.026f,.020f,.0111f},
                               {.069f,.035f,.021f,.018f,.00991f}};
    const auto& d=pattern[digit];
    float spread=(float(digit)-1.5f)*side;
    float curl=clamp(bend+.026f*float(digit)*(1-bend));
    float tension=bound?ramp(curl,.71f,.953f):0;
    float radius=d.width*breadth*(1-.024f*tension);
    float length=.769f+.231f*breadth;
    float a=.043f+curl*1.407f+.026f*float(digit);
    float b=a+.052f+curl*1.616f;
    float c=b+.054f+curl*1.069f;
    auto tangent=[&](float angle) {
        return unit({spread*(.071f-.086f*curl),std::sin(angle),std::cos(angle)});
    };
    V directions[]={{0,0,1},tangent(a),tangent(b),tangent(c)};
    V base={.0209f*spread*breadth,-.0125f+.00131f*sq(spread),d.knuckle*length-.0021f*tension};
    V pip=base+directions[1]*(d.proximal*length);
    V dip=pip+directions[2]*(d.middle*length);
    V fingertip=dip+directions[3]*(d.distal*length);
    struct Key {V p,tangent;float width,depth,joint,shade;};
    constexpr int maxSegments=3;
    Key keys[4+3*(maxSegments+1)];
    int count=0;
    keys[count++]={base-up*.036f+V{-spread*.0022f,.0094f,0},directions[0],.556f,.55f,0,.904f};
    const V pivots[]={base,pip,dip};
    const float radiusAtJoint[]={.016f,digit==3?.0109f:.0126f,.0094f};
    const int segments=who.density(1,2,maxSegments);
    for(int j=0;j<3;++j) {
        float arc=radiusAtJoint[j]*length;
        for(int q=0;q<=segments;++q) {
            float t=float(q)/segments;
            V direction=unit(mix(directions[j],directions[j+1],t),directions[j]);
            V center=pivots[j]+(directions[j+1]*sq(t)-directions[j]*sq(1-t))*arc;
            float hinge=std::sin(pi*t);
            float k=1-.051f*j;
            float width=k*(1.014f+.088f*hinge);
            float depth=k*(1.024f+.149f*hinge);
            if(j==0) {
                float web=sq(1-t);
                center.y+=web*(.0029f+.00119f*sq(spread));
                width*=1-.055f*web;
            }
            float pigment=.954f-.031f*j+.084f*hinge-.045f*sq(std::cos(pi*t));
            keys[count++]={center,direction,width,depth,hinge,pigment};
        }
    }
    keys[count++]={fingertip-directions[3]*.0047f,directions[3],.764f,.737f,0,.934f};
    keys[count++]={fingertip-directions[3]*.0015f,directions[3],.501f,.498f,0,.905f};
    keys[count++]={fingertip,directions[3],.067f,.064f,0,.884f};
    int sides=handSides(who,1);
    StitchGrid grid{m.v.size(),sides,count-1};
    panel(m,hand,sides,count-1,true,{radius*tau,.117f},[&](float u,float v) {
        int row=int(v*(count-1)+.5f);
        if(row==0) return Point{handWeb(who,side,breadth,u,digit),tone(who.skin,.91f)};
        const auto& ring=keys[row];
        V normal=unit(cross(ring.tangent,{1,0,0}));
        V across=cross(normal,ring.tangent);
        float sn=std::sin(u*tau),cs=std::cos(u*tau);
        float pad=clamp(cs),back=clamp(-cs);
        float squash=1-.434f*ring.joint*curl*pad;
        float furrow=.071f*bump(v-.538f,.037f)*back;
        squash-=furrow;
        float crease=ring.joint*pad*curl;
        V skin=across*(sn*ring.width)+normal*(cs*ring.depth*squash);
        Paint tint=tone(who.skin,ring.shade-.167f*crease+.037f*back-.133f*sq(sn)-furrow);
        tint.color=tint.color*Color{1+.051f*ring.joint,1-.026f*ring.joint,1-.044f*ring.joint};
        V point=ring.p+skin*radius;
        if(row<=2) {
            V bridge=handWeb(who,side,breadth,u,digit);
            bridge.z=point.z;
            point=mix(bridge,point,row==1?.424f:.763f);
        }
        return Point{point,tint};
    });
    const size_t end=palmGrid.first+size_t(palmGrid.rows*(palmGrid.cols+1));
    for(int i=0;i<=sides;++i) {
        auto fingerEdge=grid.first+size_t(i);
        for(int col=0;col<=palmGrid.cols;++col) {
            size_t palmEdge=end+size_t(col);
            if(len2(m.v[palmEdge].p-m.v[fingerEdge].p)<1.e-10f)
                joinNormals(m,palmEdge,fingerEdge);
        }
    }
    if (who.detail>1) {
        // The nail follows the last phalanx even when folded into the palm.
        Paint bed=blend(who.skin,Paint{0xe6baa7},.337f);
        panel(m,Frame{},4,3,false,{.011f,.011f},[&](float u,float v) {
            float x=(u-.5f)*.156f*(.829f+.171f*std::sin(pi*v));
            float y=1-(3.47f-2.22f*v-.27f*sq(2*u-1))/float(count-1);
            V p=grid.raised(m,x<0?x+1:x,y,.00041f+.00033f*std::sin(pi*u));
            return Point{p,tone(bed,.818f+.21f*v)};
        });
    }
}

void palmAndDigits(Mesh& m,const Person& who,const Rig& rig,int i,float b) {
    const Frame& hand=rig.hands[i];
    float side=float(2*i-1),curl=clamp(rig.closure[i]);
    int n=handSides(who,4);
    int rows=who.density(6,9,14);
    StitchGrid palmGrid{m.v.size(),n,rows};
    panel(m,hand,n,rows,true,{.234f,.079f},[&](float u,float v) {
        float a=tau*u,sn=std::sin(a),cs=std::cos(a);
        V web=handWeb(who,side,b,u);
        float flare=ramp(v,.16f,.912f);
        float x=mix(.031f*sn*b,web.x,flare);
        float z=mix(-.018f,web.z,v);
        float dorsal=clamp(-cs),palm=clamp(cs);
        float track=web.x/(.0209f*b);
        float tendon=-.00138f*std::cos(track*tau)*bump(v-.64f,.211f)*dorsal;
        float thenar=.00861f*bump2(sn+.57f*side,v-.527f,.391f,.217f);
        float hypothenar=.00476f*bump2(sn-.61f*side,v-.441f,.411f,.241f);
        float vein=ridge(sn-.14f*side-.263f*std::sin(7.34f*v),.118f)*bump(v-.557f,.233f)*dorsal;
        float depth=.0251f+.0034f*bump(v-.479f,.272f);
        float y=mix(depth*cs,web.y,flare);
        y+=((thenar+hypothenar)*palm+tendon+.0014f*vein)*cs*ramp(v,1,.731f);
        float dye=.917f+.017f*v-.057f*palm+17*tendon-.045f*vein;
        return Point{{x,y,z},tone(who.skin,dye)};
    });
    for(int j=0;j<4;++j) finger(m,hand,j,side,curl,b,who,palmGrid,rig.taped);

    // The thumb pivots out from the thenar pad, then crosses the curled
    // index finger. A continuous oval tapers to the distal pad and nail.
    V first={-side*.022f*b,.005f,.009f};
    V middle={-side*.056f*b,.012f+.003f*curl,.048f};
    V second={-side*(.061f-.009f*curl)*b,.023f+.014f*curl,.078f};
    V end={-side*(.051f-.047f*curl)*b,.026f+.017f*curl,.099f-.027f*curl};
    int count=who.density(6,10,15);
    int radial=who.density(5,8,10);
    StitchGrid thumb{m.v.size(),radial,count};
    panel(m,hand,radial,count,true,{.089f,.112f},[&](float u,float v) {
        V p0=mix(first,middle,v),p1=mix(middle,second,v),p2=mix(second,end,v);
        V a=mix(p0,p1,v),c=mix(p1,p2,v);
        V tangent=unit(c-a,up);
        V facing={-side*(.674f-.522f*v),.738f,.141f};
        V lateral=unit(cross(facing,tangent),{1,0,0});
        V normal=cross(tangent,lateral);
        float joint=bump(v-.651f,.111f);
        float width=(.0176f-.00675f*v+.00163f*joint)*b;
        width*=std::sqrt(1-.997f*sq(ramp(v,.858f,1)));
        V d=lateral*(width*std::sin(u*tau))+normal*(width*.923f*std::cos(u*tau));
        return Point{mix(a,c,v)+d,tone(who.skin,.903f+.051f*joint+.051f*v)};
    });
    if(who.detail>1) {
        Paint bed=blend(who.skin,Paint{0xebbca5},.269f);
        panel(m,Frame{},5,3,false,{.014f,.013f},[&](float u,float v) {
            float a=.5f+(u-.5f)*(.171f+.032f*std::sin(pi*v));
            V p=thumb.raised(m,a,.754f+.173f*v,.00051f+.00024f*std::sin(pi*u));
            return Point{p,tone(bed,.922f+.121f*v)};
        });
    }
}

// The last turns run from the back of the wrist across the knuckles.
// Leave the thumb and the inside of the fingers free. The second layer
// follows the first so that their surfaces move together as the fist opens.
void knuckleBinding(Mesh& m,const Person& who,const Frame& hand,float b,float side,float curl) {
    const int cols=who.density(8,12,16),rows=who.density(7,10,15);
    const float cover=ramp(curl,.49f,.937f);
    StitchGrid pad{m.v.size(),cols,rows};
    panel(m,hand,cols,rows,false,{.154f,.121f},[&](float u,float v) {
        float across=(.5f-u)*pi*1.049f;
        float sn=std::sin(across),cs=std::cos(across),edge=sq(sq(sn));
        float along=clamp(v/.561f),arc=clamp((v-.561f)/.316f);
        float angle=arc*(.18f+1.394f*cover);
        float over=clamp((v-.877f)/.123f);
        float slip=v+.042f*sn*side+.025f*std::sin(2*across-4.1f*v);
        float ridge1=ridge(slip-.226f,.084f);
        float ridge2=ridge(slip-.522f,.115f);
        float uneven=std::sin(5.761f*sn+13.27f*v+side);
        float roll=.00157f*ridge1+.00126f*ridge2+.00068f*uneven;
        float width=(.0371f+.0096f*ramp(v,0,.476f)+roll)*b;
        float rear=.0326f+.0011f*along+roll-.0041f*sq(cs)*ramp(v,.607f,.326f);
        float y=-rear*cs+.0041f*edge+.027f*(1-std::cos(angle))*(1-.527f*edge);
        float z=-.001f+.065f*along+.03f*std::sin(angle);
        z+=.0047f*ramp(v,.411f,.728f)*cover;
        y+=over*(.004f+.018f*cover);
        z+=over*(.0051f-.0046f*cover);
        z-=(.006f*sn*side+.0048f*sq(sn))*along+.004f*edge*arc;
        z+=.00066f*uneven*over;
        float dye=.923f+.143f*ridge1+.116f*ridge2+.061f*uneven-.147f*edge;
        dye-=.131f*ramp(v,.924f,1);
        return Point{{sn*width,y,z},tone(who.tape,dye)};
    });
    if(who.detail==0) return;
    panel(m,Frame{},cols,4,false,{.149f,.032f},[&](float u,float v) {
        float base=.317f+.136f*side*(u-.5f)+.037f*std::sin(5.81f*u);
        float h=.00064f+.00182f*std::sin(pi*v);
        V p=pad.raised(m,u,base+.233f*v,h);
        return Point{p,tone(who.tape,.772f+.226f*std::sin(pi*v)+.041f*std::sin(29*u))};
    });
}

void fist(Mesh& m,const Person& who,const Rig& rig,int i) {
    const Frame& hand=rig.hands[i];
    float side=float(2*i-1),curl=clamp(rig.closure[i]);
    float b=(.83f+.17f*who.shape.bulk)*(who.id==0?1.087f:1.031f);
    if (!rig.nativeArms) palmAndDigits(m,who,rig,i,b);
    if (rig.taped) knuckleBinding(m,who,hand,b,side,curl);
    // Lock the end diagonally behind the thumb. The opening scene has
    // only this first turn so the free hand can pinch the loose tape.
    panel(m,hand,who.density(10,14,20),who.density(3,5,7),true,{.241f,.036f},[&](float u,float v) {
        float a=tau*u,sn=std::sin(a),cs=std::cos(a);
        float z=mix(-.019f,.015f,v)+.0047f*side*sn-.0036f*std::sin(2*a+.862f);
        float bias=std::sin(4*a+v*3.17f);
        float fold=.00091f*std::sin(3*pi*v)+.00074f*bias;
        float radius=.0357f+.0051f*v+fold;
        float depth=.0314f+.0016f*v+fold;
        float dye=.814f+.089f*std::sin(3*pi*v)+.061f*bias;
        if (rig.nativeArms) {
            // The last turn widens onto the thumb pad, away from the wrist.
            float x=(.0514f+.0037f*v+fold)*sn+side*(.0033f-.0041f*v);
            float y=(.0405f+.0053f*v+fold)*cs+.004f+.006f*v;
            return Point{{x,y,z},tone(who.tape,dye)};
        }
        return Point{{radius*b*sn,depth*cs,z},tone(who.tape,dye)};
    });
}

// Shared cuts leave no open seam between the shirt, sash and trousers.
int trouserSegments(const Person& who) {return who.density(12,16,24);}

V waistLine(const Person& who,float sn,float cs) {
    float depth=.114f*(.63f+.37f*who.shape.bulk);
    float rise=-.009f-.011f*cs+.0043f*sn+.0031f*sn*cs;
    return {.171f*who.shape.shoulder*sn,depth*cs-.004f,rise};
}

V shirtHem(const Person& who,float sn,float cs) {
    V foot=waistLine(who,sn,cs);
    float height=who.id==0?.077f:who.id==4?.074f:.059f;
    return foot+V{-.0041f*sn,-.0027f*cs,height+.0057f*sn+.0032f*cs};
}

struct Collar {
    Frame frame;
    float length,size;
    bool woman,inset,native;
    Collar(const Person& who,const Rig& rig,const Frame& shoulder):
        size(.624f+.376f*who.shape.bulk),woman(who.woman),inset(rig.externalHead),
        native(rig.externalHead&&rig.nativeArms) {
        V base=shoulder.at(0,-.014f,.003f),end=rig.head.at(0,-.019f,-.022f);
        frame=bone(base,end,unit(mix(shoulder.x,rig.head.x,.34f)));
        length=std::max(.066f,len(end-base));
    }
    float cut(float front) const {
        // Raise the crew neck under the native jaw. Ease the front into
        // the sides so the ribbing and the skin follow one continuous cut.
        if(native) return std::min(length-.006f,.076f-.035f*sq(clamp(front))+.003f*sq(clamp(-front)));
        return .076f-.058f*sq(clamp(front))+.003f*clamp(-front);
    }
    // Skin from the clavicles to the mastoids. Both neck cords travel
    // with the skull. Broad muscles at the back fill out the trapezius.
    Point section(float a,float h,const Person& who) const {
        float sn=std::sin(a),cs=std::cos(a);
        float v=h/length;
        float front=clamp(cs),rear=clamp(-cs);
        float hollow=bump(v-.429f,.281f);
        float base=sq(clamp(1-v));
        float clearance=inset ? .013f*ramp(h-cut(cs),.003f,.069f) : 0;
        if(native) clearance=.004f+.024f*ramp(h-cut(cs),.001f,.056f);
        float width=(.058f+.023f*base+.0049f*v)*size-clearance;
        float depth=(.061f+.022f*base+.005f*v)*size-clearance;
        float track=std::abs(sn)-(.177f+.947f*v);
        float cord=ridge(track,.177f)*clamp(front+.17f);
        float tendon=.0058f*cord+.0022f*bump(track+.217f,.065f)*front;
        float throat=bump2(sn,v-.549f,.219f,.115f)*front;
        float groove=ridge(v-.47f-.04f*sq(sn),.039f)*front;
        float bulk=tendon+.0041f*base*rear;
        float chin=ramp(v,.552f,.912f)*front;
        float y=cs*(depth+bulk)+throat*(woman?.0021f:.0067f)+.00136f*groove;
        y+=.0061f*base*front-.0077f*chin;
        float tint=.913f+.073f*cord-.045f*hollow+.043f*throat+.021f*groove-
                   .263f*chin-.114f*ramp(h-cut(cs),.027f,-.002f);
        Paint skin=tone(who.skin,tint*(native?.681f:inset?.81f:1));
        skin.gloss+=.031f*front;
        return Point{frame.at(sn*(width+bulk),y,h),skin};
    }
};

#include "MoriVest.inl"

// The front and back of the cut are separate panels joined at the side
// seams and across the shoulders. Each armhole and the crew neck are
// actual openings. Their vertex positions coincide with the skin rings.
void singlet(Mesh& m,const Person& who,const Rig& rig) {
    const float bulk=who.shape.bulk,frameWidth=who.shape.shoulder;
    const int cols=who.density(12,16,24),yokeRows=sleeveSteps(who)/2;
    const int skirtRows=who.density(8,12,18),rows=skirtRows+yokeRows;
    const Frame shoulder=shoulderFrame(rig);
    const ArmOpening sockets[2]={{who,rig,0},{who,rig,1}};
    const Collar neck(who,rig,shoulder);
    const float hemWidth=.171f*frameWidth+.011f*(bulk-1);
    const float depth=.68f+.32f*bulk;
    const float tension=rig.twist;
    const bool cotton=who.id==0;
    auto neckPoint=[&](float a) {
        float cs=std::cos(a);
        auto point=neck.section(a,neck.cut(cs),who);
        return point.xyz+neck.frame.dir({.001f*std::sin(a),.001f*cs,0});
    };
    // The fitted heads already carry continuous skin below the jaw.
    // Turn the shirt edge in under that mesh, leaving its throat exposed.
    const bool facing=neck.native&&(who.id==0||who.id==2);
    // Keep the return inside the throat as the head turns. The upper
    // point is between the two measured neck_02 centres in head space.
    const V throat=relativeTo(neck.frame,rig.head.at(0,-.021f,-.114f));
    const V seat=mix(V{0,.033f,.048f},throat,.56f);
    panel(m,Frame{},cols,who.density(6,10,14),true,{.407f,facing?.063f:.169f},[&](float u,float v) {
        float a=u*tau;
        if(facing) {
            float sn=std::sin(a),cs=std::cos(a);
            V rim=neckPoint(a);
            V inner=neck.frame.at(seat.x+.006f*sn,seat.y+.006f*cs,.048f);
            V fold=mix(rim,inner,v)+neck.frame.z*((seat.z-.048f)*sq(sq(v))-.0065f*std::sin(pi*v));
            return Point{fold,tone(who.top,.78f-.37f*ramp(v,.03f,.51f))};
        }
        float h=mix(neck.cut(std::cos(a))-.012f,neck.length,v);
        return neck.section(a,h,who);
    });
    V under[2],crown[2];
    for(int j=0;j<2;++j) {
        under[j]=relativeTo(shoulder,sockets[j].point(0,-1));
        crown[j]=relativeTo(shoulder,sockets[j].point(0,1));
    }
    const float chestBottom=.5f*(under[0].z+under[1].z);
    StitchGrid sheets[2]{};
    for (int face=0;face<2;++face) {
        float sign=face==0?1.f:-1.f;
        float front=clamp(sign),back=1-front;
        float centerY=(front*(who.woman?.154f:.143f)-back*.126f)*depth;
        V centerTop=relativeTo(shoulder,neckPoint(face==0?0.f:pi));
        // Index the top contour by material columns so shoulder seams
        // are shared and the neck edge follows the actual curve of the jaw.
        auto panelPoint=[&](float u,float v) {
            float s=(2*u-1)*sign,w=std::abs(s),side=s<0?-1.f:1.f;
            int j=s<0?0:1;
            float x=std::sin(.5f*pi*w),y=1-std::cos(.5f*pi*w);
            float row=std::round(v*rows);
            float lo=clamp(row/skirtRows),hi=clamp((row-skirtRows)/yokeRows);
            float h=lo*.597f+hi*.403f;
            V world;
            float stretch=1+.36f*sq(tension)*lo*(1-lo);
            if (hi<=0) {
                float taper=who.woman?.035f:.019f;
                float waist=bump(lo-.407f,.364f)*ramp(lo,1,.694f),ribs=bump(lo-.812f,.223f);
                float width=mix(hemWidth,std::abs(under[j].x),lo)-waist*taper+.019f*ribs*(1-lo);
                if(cotton) width+=.0061f*accent(lo,.43f,.728f,.905f)-.0034f*accent(lo,0,.378f,.651f);
                float thick=mix(.125f*sign*depth,centerY,lo)-sign*.018f*waist;
                float lateralY=under[j].y*lo;
                float z=mix(chestBottom,under[j].z,y);
                V cut=shirtHem(who,side*x,sign*(1-y));
                float hem=cut.z;
                V base=rig.pelvis.at(side*width*x*stretch,mix(thick*stretch,lateralY,y),hem);
                V chest=shoulder.at(side*width*x*stretch,mix(thick*stretch,lateralY,y),z);
                world=mix(base,chest,lo);
                if(row==0) world=rig.pelvis.point(cut);
            } else {
                float arc=hi*pi;
                V edge=relativeTo(shoulder,sockets[j].point(sign*std::sin(arc),-std::cos(arc)));
                float across=mix(x,w,.537f*ramp(hi,0,.55f));
                float taper=mix(y,w*w,.56f*ramp(hi,0,.61f));
                float center=mix(centerY,centerTop.y,hi);
                center+=sign*(.031f+.004f*rig.breath)*std::sin(pi*hi);
                float chest=front*bump(hi-.307f,.27f)*std::sin(pi*hi);
                float rise=mix(chestBottom,centerTop.z,hi);
                V cloth{across*edge.x,mix(center,edge.y,taper),mix(rise,edge.z,y)};
                cloth.y+=.011f*chest*(bump(w-.422f,.279f)-.418f*bump(w,.115f));
                float halfAngle=mix(face==0?0.f:pi,.5f*pi,clamp(2*w));
                V seam=relativeTo(shoulder,neckPoint(side*halfAngle));
                if (w>.5f) {
                    float track=2*w-1;
                    seam=mix(seam,crown[j],track);
                    seam.z+=.0042f*std::sin(track*pi);
                }
                V reference{mix(x,w,.537f)*crown[j].x,
                    mix(centerTop.y,crown[j].y,mix(y,w*w,.56f)),mix(centerTop.z,crown[j].z,y)};
                cloth+=(seam-reference)*ramp(hi,.345f,1);
                world=shoulder.point(cloth);
            }
            // Broad tension folds hang from each shoulder. Smaller buckles
            // collect above the waistband as the trunk rotates over the hips.
            float diagonal=w-.41f-.487f*(h-.80f)+s*.094f*tension+.062f*side;
            float pull=.0137f*ridge(diagonal,.11f)-.0098f*ridge(diagonal-.217f,.089f);
            pull*=bump(h-.799f,.21f)*(front+.607f*back);
            float blade=.0139f*back*bump2(w-.437f,h-.702f,.281f,.178f);
            float spine=-.0094f*back*bump2(w,h-.654f,.157f,.269f);
            float pinch=rig.breath*.006f+.031f*side*tension;
            float buckle=.0134f*ridge(h-.132f-.091f*s-.044f*sq(s)+pinch,.071f);
            buckle+=.0109f*ridge(h-.264f+.115f*s-.097f*sq(s),.076f)*ramp(s,-.96f,.181f);
            buckle+=.0126f*ridge(h-.334f-.193f*w+.061f*side,.071f)*w;
            buckle+=.0083f*ridge(h-.061f+.042f*s-.017f*sq(s),.047f);
            float hanging=.0076f*ridge(s+.17f-.314f*h+.049f*tension,.126f)*bump(h-.46f,.29f);
            float gather=.0063f*std::sin(18.4f*s+3.9f*h)*bump(h-.08f,.147f);
            float clearEdge=ramp(w,1,.819f)*ramp(h,1,.914f)*ramp(h,0,.069f);
            float fold=(pull+buckle+blade+spine+hanging+gather)*clearEdge;
            float crease=fold;
            if(cotton) {
                // Cotton follows the moving shoulder but stays anchored at
                // the collar, the arm opening and the tucked-in lower edge.
                float arm=ramp(h,.392f,.576f)*ramp((1-w)*cols*.5f,2.85f,.92f);
                float drape=(1-arm)*ramp(rows-row,0.f,2.45f)*clearEdge;
                float reach=sockets[j].press,lift=sockets[j].lift;
                float slack=1-h;
                float line=w-.607f+.031f*side+slack*(.794f-.211f*reach)+.091f*sq(slack);
                float strength=(.0157f-.0047f*lift)*(.96f-.13f*side);
                float fan=strength*ridge(line,.108f)*bump(h-.773f,.241f);
                fan+=.0091f*ridge(line-.196f-.346f*slack,.087f)*bump(h-.749f,.194f);
                fan+=.0062f*ridge(line+.208f-.341f*slack,.083f)*bump(h-.869f,.119f);
                float turn=.031f*tension*side;
                float fall=w-.431f-.056f*side-.197f*sq(h-.575f)-s*tension*.124f+.392f*(h-.51f);
                fan+=.0106f*ridge(fall,.105f)*bump(h-.423f,.223f);
                fan+=.0067f*ridge(h-.817f-.168f*w+.031f*s,.041f)*bump(w,.30f);
                // Compressed cloth at the ribs feeds a diagonal fold across
                // the stomach and two shallow rolls above the sash.
                float bias=h-.256f+.154f*s-.076f*sq(s)+.046f*tension*s;
                float rolls=.0126f*ridge(bias,.058f)*bump(s+.161f,.637f);
                rolls+=.0108f*ridge(h-.158f-.076f*s-.094f*sq(s),.053f)*bump(s-.365f,.594f);
                rolls+=.0086f*ridge(h-.088f+.028f*s-.056f*sq(s),.045f);
                rolls+=.0084f*ridge(h-.244f-.216f*w+.042f*s+turn,.054f)*w;
                rolls+=.0079f*ridge(h-.384f-.126f*w+.023f*side+turn,.053f)*bump(w-.704f,.246f);
                crease=mix(fold,fan+rolls,drape);
                fold=mix(fold,fan+rolls+.67f*(blade+spine),.926f*drape);
            }
            V normal=unit(mix(rig.pelvis.dir({side*x,sign*(1-y),0}),
                              shoulder.dir({side*x,sign*(1-y),.58f*hi}),lo),shoulder.y);
            world+=normal*fold;
            // Match the sleeve perimeter exactly, even on a turning torso.
            if(w>=1 && row>=skirtRows)
                world=sockets[j].point(sign*std::sin(hi*pi),-std::cos(hi*pi));
            Paint paint;
            if(cotton) {
                // The existing textile supplies the weave. Vary absorption
                // in material space so damp areas stay put through a turn.
                float nap=std::sin(37.4f*s+23.1f*h)*std::sin(53.7f*h-13.4f*s);
                float damp=bump2(s+.036f*nap,h-.815f,.31f,.207f)
                           +.765f*bump2(w-.94f,h-.572f,.172f,.196f)
                           +.473f*back*bump2(s-.026f,h-.527f,.114f,.236f);
                float wear=1.009f+.053f*nap+.071f*hi-.234f*damp+24.6f*crease;
                paint=tone(Paint{0x1d262c,0,.022f,Surface::Fabric},clamp(wear,.493f,1.577f));
                paint.gloss+=.051f*damp+.013f*hi;
            } else {
                // A darker sweat patch sits below the collar and spreads down
                // the spine. A faded, irregular dye is brighter on raised folds.
                float sweat=bump2(s-.023f,h-.771f,.277f,.236f)+.85f*bump2(w-.975f,h-.561f,.159f,.208f);
                float salt=std::sin(17*s+12*h)*std::sin(24*h-5.1f*s);
                float wear=1.041f-.226f*sweat+.061f*salt+fold*14.6f+.094f*hi;
                paint=tone(who.top,wear);
                paint.gloss*=.81f+.49f*sweat;
            }
            return Point{world,paint};
        };
        sheets[face]={m.v.size(),cols,rows};
        panel(m,Frame{},cols,rows,false,{.528f,.571f},panelPoint);
    }
    const int stride=cols+1;
    for (int row=0;row<=skirtRows;++row) for (int edge : {0,cols}) {
        joinNormals(m,sheets[0].first+size_t(row*stride+edge),
                      sheets[1].first+size_t(row*stride+cols-edge));
    }
    for (int col=0;col<=cols;++col) if(col<=cols/4 || col>=3*cols/4) {
        joinNormals(m,sheets[0].first+size_t(rows*stride+col),
                      sheets[1].first+size_t(rows*stride+cols-col));
    }

    if(cotton) {
        for(auto sheet:sheets)moriVestTrim(m,who,sheet,skirtRows);
        return;
    }
    Paint finish=who.shape.trim==1 ? tone(who.top,.65f) :
                 who.shape.trim==4 ? tone(who.sash,.75f) : who.top;
    for (auto sheet : sheets) {
        // Turned collar and a second row of topstitching. The band lies
        // down over the front of the vest as it passes the throat.
        int hemRows=who.density(3,5,7);
        panel(m,Frame{},cols,hemRows,false,{.228f,.022f},[&](float u,float v) {
            float w=2*u-1;
            float below=1-v;
            float x=.5f+w*(.25f+.049f*below),y=1-.059f*below*std::cos(w*.5f*pi);
            float welt=.0019f+.00215f*std::sin(pi*v)+.00064f*std::sin(3*pi*v);
            V p=sheet.raised(m,x,y,welt);
            float tint=.784f+.551f*std::sin(pi*v)+.166f*std::sin(3*pi*v);
            return Point{p,tone(finish,tint)};
        });
        panel(m,Frame{},cols,3,false,{.538f,.023f},[&](float u,float v) {
            V p=sheet.raised(m,u,v*.043f,.0012f+.0021f*std::sin(pi*v));
            return Point{p,tone(who.top,.842f+.394f*std::sin(pi*v))};
        });
        for (int side=0;side<2;++side) {
            int stitchCols=who.density(2,4,6);
            panel(m,Frame{},stitchCols,yokeRows,false,{.022f,.322f},[&](float u,float v) {
                float d=side?1-u:u;
                float x=side?1-.055f*d:.055f*d;
                float y=(skirtRows+v*yokeRows)/rows;
                float raised=.0014f+.00211f*std::sin(pi*d)+.00053f*std::sin(3*pi*d);
                float dye=.699f+.551f*std::sin(pi*d)+.215f*std::sin(3*pi*d);
                return Point{sheet.raised(m,x,y,raised),tone(finish,dye)};
            });
            if (who.detail==0) continue;
            panel(m,Frame{},2,skirtRows,false,{.008f,.333f},[&](float u,float v) {
                float x=side?1-.012f*(1-u):.012f*u;
                float y=v*skirtRows/rows;
                V pt=sheet.raised(m,x,y,.0016f+.0011f*std::sin(pi*u));
                return Point{pt,tone(who.top,.814f+.397f*std::sin(pi*u))};
            });
            if(who.detail<2) continue;
            // A worn, double-needle joining seam runs across each shoulder.
            for (float seam : {.916f,.938f}) {
                panel(m,Frame{},9,2,false,{.08f,.004f},[&](float u,float v) {
                    float x=(side?.791f:.049f)+.16f*u;
                    float y=seam+.025f*(side?1-u:u)+.0094f*v;
                    V pt=sheet.raised(m,x,y,.0022f+.0017f*std::sin(pi*v));
                    float dye=.999f+.697f*std::sin(pi*v)+.126f*std::sin(34*u);
                    return Point{pt,tone(finish,dye)};
                });
            }
        }
    }
}

// The two ties fall from the knot as individual strips of cloth. Each
// strip bends over the hip or the thigh that is raised under it. Rebuild
// from the pose rather than the previous frame so a replay scrubs cleanly.
void sashTie(Mesh& m,const Person& who,const Rig& rig,const Pose& pose,const Frame& knot,int i) {
    const float side=float(2*i-1);
    const Chain& leg=rig.legs[i];
    const Frame& hip=rig.pelvis;
    float energy=rig.activity;
    float length=who.id==0?(i?.218f:.316f):(i?.133f:.192f);
    constexpr int maxSteps=12;
    const int steps=who.density(5,8,maxSteps);
    float link=length/steps;
    V path[maxSteps+1];
    path[0]=knot.at(side*.009f,.008f,.002f);
    V thigh=unit(leg.b-leg.a,-hip.z);
    V gravity=unit(mix(-up,-hip.z,.42f));
    float raised=ramp(dot(thigh,hip.y),.346f,.934f);
    V drape=unit(mix(gravity,thigh,.746f*raised),-hip.z);
    V axis=unit(mix(hip.y,up,ramp(dot(hip.y,up),.423f,.96f)),hip.y);
    float motion=pose.time*(3.1f+side*.32f);
    float wide=who.id==0?.026f:.021f;
    V previous=drape;
    for (int j=1;j<=steps;++j) {
        float v=float(j)/steps;
        float wave=std::sin(motion-v*3.62f+side);
        float loose=.052f*wave+energy*(.22f*wave+.041f);
        V swing=hip.x*(.163f*side+loose)+axis*(.079f+.274f*energy+.053f*wave);
        V direction=unit(drape+swing+.44f*previous,drape);
        V point=path[j-1]+direction*link;
        // Keep the ribbon on the front of the supporting thigh, with
        // room for its full width. When the knee is raised the fabric
        // lies on top of the quadriceps instead of passing through them.
        for(const auto& support:rig.legs) {
            V along=support.b-support.a;
            float t=clamp(dot(point-support.a,along)/std::max(len2(along),.001f));
            V off=point-mix(support.a,support.b,t);
            float clearance=.131f-.031f*sq(t);
            if(len2(off)>sq(clearance+wide)) continue;
            float over=ramp(dot(unit(along),hip.y),.363f,.924f);
            V normal=unit(mix(axis,hip.z,.875f*over),axis);
            float gap=dot(off,normal);
            float sideGap=std::max(0.f,len(off-normal*gap)-wide*.823f);
            float limit=std::sqrt(std::max(0.f,sq(clearance)-sq(sideGap)));
            point+=normal*clamp(limit-gap,0,.918f*link);
        }
        point.z=std::max(.022f,point.z);
        previous=unit(point-path[j-1],direction);
        path[j]=path[j-1]+previous*link;
    }
    // Parallel transport avoids a half turn as a kick takes the strip
    // through the forward axis. The two ties roll independently.
    Frame section[maxSteps+1];
    V tangent=unit(path[1]-path[0],drape);
    V across=carry(-hip.x,-hip.z,tangent);
    for(int j=0;j<=steps;++j) {
        V next=unit(path[std::min(steps,j+1)]-path[std::max(j-1,0)],tangent);
        across=carry(across,tangent,next);
        tangent=next;
        float v=float(j)/steps;
        float roll=.142f*side+.225f*std::sin(v*4.3f+side)+.138f*v*std::sin(motion);
        V width=unit(across+cross(tangent,across)*roll,across);
        section[j]={path[j],width,cross(tangent,width),tangent};
    }
    panel(m,Frame{},who.density(6,8,12),steps,true,{.109f,length},[&](float u,float v) {
        int row=int(v*steps+.5f);
        float x=std::sin(u*tau),y=std::cos(u*tau);
        float crease=.0033f*std::sin(4.7f*x+.941f*side+v*1.71f)+.0028f*std::sin(2.37f*x-v*4);
        float width=wide*(.74f+.26f*ramp(v,0,.19f));
        float fringe=sq(v)*(.0021f*std::sin(8*x)+.0038f*x*side);
        V pt=section[row].at(x*width,crease+.0021f*y,fringe);
        float faded=.81f+.031f*std::sin(17*x+26*v)+24*crease+.147f*ramp(v,0,.173f);
        float seam=.218f*ramp(std::abs(x),.77f,1)+.143f*ramp(v,.947f,1);
        return Point{pt,tone(who.sash,faded-seam)};
    });
}

// Burnt cotton layered in shallow intersecting folds. On the back two
// narrow keepers pull the folds together. A twisted knot closes the front.
void belt(Mesh& m,const Person& who,const Rig& rig,const Pose& pose) {
    const int n=2*trouserSegments(who);
    const int rows=who.density(6,9,14);
    const Frame& hip=rig.pelvis;
    const bool tied=who.id==0 || who.id==4 || who.id==8;
    Paint cotton=tied?who.sash:tone(who.sash,.827f);
    cotton.gloss=.061f;
    StitchGrid wrapGrid{m.v.size(),n,rows};
    panel(m,hip,n,rows,true,{.989f,.078f},[&](float u,float v) {
        float a=tau*u,sn=std::sin(a),cs=std::cos(a);
        float step=std::round(u*n);
        V bottom=waistLine(who,sn,cs);
        if(int(step)%2) {
            float half=tau/float(n);
            bottom=mix(waistLine(who,std::sin(a-half),std::cos(a-half)),
                       waistLine(who,std::sin(a+half),std::cos(a+half)),.5f);
        }
        V top=shirtHem(who,sn,cs);
        float lower=.216f+.104f*std::sin(2*a+.39f)+.053f*std::cos(5*a);
        float middle=.527f-.171f*std::sin(a+.731f)+.061f*std::cos(3*a);
        float upper=.784f+.109f*std::cos(2*a-.369f)+.032f*std::sin(4*a);
        float gather=.00146f*std::sin(8*a+v*2.91f)+.00093f*std::cos(13*a-v*1.8f);
        float roll=.0039f*ridge(v-lower,.136f)+.0051f*ridge(v-middle,.146f)+
                    .0034f*ridge(v-upper,.124f);
        float pinched=clamp(1-.433f*bump(sn-.143f,.187f)*clamp(cs));
        float relief=(.0045f+gather+roll*pinched)*ramp(v,0,.109f)*ramp(v,1,.891f);
        V point=mix(bottom,top,v)+V{sn*relief,cs*relief,0};
        float wear=.887f+43*roll+21*gather-.121f*ramp(v,.89f,1)-.123f*ramp(v,.09f,0);
        return Point{point,tone(cotton,wear)};
    });
    if (who.detail>0) {
        panel(m,Frame{},n,4,true,{.982f,.027f},[&](float u,float v) {
            float x=u>=.5f?u-.5f:u+.5f;
            float h=.324f+.19f*std::sin(u*tau-1.47f)-.083f*std::sin(3*u*tau-.391f);
            float y=h+.277f*v;
            V p=wrapGrid.raised(m,x,y,.0016f+.00176f*std::sin(pi*v));
            float toneScale=.731f+.287f*std::sin(pi*v)+.061f*std::sin(13*u*tau+v);
            return Point{p,tone(cotton,toneScale)};
        });
        for(float side:{-1.f,1.f}) {
            panel(m,Frame{},4,7,false,{.019f,.069f},[&](float u,float v) {
                float x=(side<0?.121f:.879f)+.019f*(u-.5f)+side*.004f*std::sin(pi*v);
                V p=wrapGrid.raised(m,x,.039f+.922f*v,.0041f+.0016f*std::sin(pi*u));
                return Point{p,tone(cotton,.539f+.292f*std::sin(pi*u))};
            });
        }
    }
    if (!tied) return;
    float x=who.id==4?-.052f:.022f;
    V join=waistLine(who,x/(.171f*who.shape.shoulder),1);
    Frame knot=hip.shifted(x,join.y+.018f,join.z+.033f).rotated(.083f,.101f,-.18f);
    for(float side:{-1.f,1.f}) {
        auto fold=knot.shifted(.011f*side,-.003f*side,0).rotated(.341f*side,.123f*side,.554f*side-.234f);
        panel(m,fold,who.density(7,10,14),who.density(4,6,8),true,{.126f,.059f},[&](float u,float v) {
            float height=.062f*v-.031f;
            float roll=.0022f*std::sin(4*u*tau+v*3.8f)*std::sin(pi*v);
            roll+=.0013f*ridge(v-.448f-.144f*std::sin(u*tau),.174f);
            float tuck=ramp(v,0,.231f)*ramp(v,1,.783f);
            float width=.013f+.0077f*tuck+roll;
            float depth=.011f+.0124f*tuck+roll;
            return Point{{width*std::sin(u*tau),depth*std::cos(u*tau),height},
                         tone(cotton,.749f+.206f*tuck+31*roll)};
        });
    }
    if (who.id!=4) for(int i=0;i<2;++i) sashTie(m,who,rig,pose,knot,i);
}

// One frayed end is pinched between thumb and index finger. Its free
// length follows the animated wrist separation, with slack before the tug.
void bindWrist(Mesh& m,const Person& who,const Rig& rig,const Pose& p) {
    if (p.move!=Move::Intro || who.id!=0) return;
    float freeHand=p.captured ? 1-clamp(p.captureMix) : 1;
    float catchTape=ramp(p.t,.184f,.257f)*ramp(p.t,.72f,.659f)*freeHand;
    if (catchTape<.015f) return;
    const Frame& left=rig.hands[0];
    const Frame& opposite=rig.hands[1];
    V start=left.at(-.0003f,-.0322f,-.0089f);
    V end=opposite.at(-.0332f,.0269f,.0688f);
    float pull=accent(p.t,.166f,.461f,.733f);
    V control=mix(start,end,.51f)+rig.trunk.dir({.006f,.035f-.018f*pull,-.024f*(1-pull)});
    const float closeup=bindingPose(who,p);
    if (closeup>0) {
        // Leave the dorsal edge of the cuff and brush the pads of the
        // curled fingers before the thumb traps the selvage at the index.
        start=mix(start,left.at(.014f,-.033f,-.005f),closeup);
        end=mix(end,opposite.at(-.038f,.06239f,.066f),closeup);
        V mid=relativeTo(opposite,mix(start,end,.51f));
        control=mix(control,opposite.at(mid.x,.096f-.006f*pull,mid.z+.009f-.005f*pull),closeup);
    }
    int cols=who.density(4,6,10),rows=who.density(6,10,18);
    StitchGrid grid{m.v.size(),cols,rows};
    panel(m,Frame{},cols,rows,false,{mix(.039f,.046f,closeup),.21f},[&](float u,float v) {
        float t=v;
        V a=mix(start,control,t),b=mix(control,end,t);
        V along=unit(b-a,up);
        V facing=unit(mix(-left.y,rig.trunk.y-.24f*rig.trunk.x,t));
        if (closeup>0) {
            // Turn the strip onto its edge under the curled fingertips.
            V normal=mix(.28f*left.x-left.y,opposite.z,t);
            V pad=opposite.y+.33f*opposite.z;
            facing=mix(facing,unit(mix(normal,pad,ramp(t,.24f,.69f))),closeup);
        }
        V across=unit(cross(facing,along),rig.trunk.x);
        V normal=cross(along,across);
        float pinch=ramp(t,.62f,.984f);
        float span=mix(.039f-.019f*pinch,.046f-.023f*pinch,closeup);
        float width=span*(.172f+.828f*catchTape);
        float fibers=.00043f*std::sin(97*t+u*13.f)*std::sin(pi*t);
        float ripple=(.0041f*std::sin(pi*u)+.00116f*std::sin(3*pi*u+3.16f*t))*ramp(t,0,.18f)*ramp(t,1,.83f);
        V cloth=mix(a,b,t)+across*((u-.5f)*width+fibers)+normal*(ripple+fibers);
        float selvedge=.154f*ramp(std::abs(u-.5f),.347f,.486f);
        float faded=.929f-.076f*std::sin(57*t+3*u)+.053f*std::sin(29*u)-.144f*pinch;
        if (closeup>0) {
            // Raised warp threads and a faded hem, held in the same rest
            // UVs as the strip while its length changes.
            float rib=.5f-.5f*std::cos(5*tau*u);
            float hem=ridge(std::abs(u-.5f)-.397f,.069f);
            cloth+=normal*((.00032f*rib+.00072f*hem)*std::sin(pi*t)*closeup);
            // Ease over the middle phalanx before seating the thumb edge.
            cloth+=opposite.y*(.0036f*accent(t,.684f,.846f,1.f)*closeup);
            faded+=closeup*(.099f*rib+.148f*hem-.062f*std::sin(38*t+u*4.77f));
        }
        return Point{cloth,tone(who.tape,faded-selvedge)};
    });
    if(who.detail<2) return;
    for(int j=0;j<12;++j) {
        float side=j%2==0?-1.f:1.f;
        float along=(float(j)+.721f)/13;
        auto edge=grid.sample(m,side<0?0.f:1.f,along);
        V loose=rig.trunk.dir({side*(.002f+.0013f*std::sin(13.9f*j)),.0012f,-.0038f});
        panel(m,Frame{},1,2,false,{.001f,.005f},[&](float u,float v) {
            V p0=edge.p+loose*v+edge.n*(.0012f*std::sin(pi*v));
            return Point{p0+rig.trunk.x*((.5f-u)*.00091f*(1-.77f*v)),tone(who.tape,1.12f)};
        });
    }
}

// Each leg runs from the ankle to half the waist and half of a shared
// saddle-shaped inseam. The cut flexes over the seat and the raised knee.
void trouser(Mesh& m,const Person& who,const Rig& rig,int i) {
    const Chain& leg=rig.legs[i];
    Limb limb(leg,rig.pelvis.x);
    const float side=float(2*i-1),width=.61f+.39f*who.shape.bulk;
    const float athletic=who.shape.trim==1?.76f:who.shape.trim==3?1.12f:1;
    const int radial=trouserSegments(who);
    const int lower=who.density(12,19,29),upper=who.density(5,7,10);
    const int rows=lower+upper;
    const float bent=clamp(.57f*(1-dot(limb.lower,limb.upper)));
    const Frame& pelvis=rig.pelvis;
    V middleLeg=unit((rig.legs[0].b-rig.legs[0].a)+(rig.legs[1].b-rig.legs[1].a),-pelvis.z);
    V fork=pelvis.z*(-.046f)+middleLeg*.069f;
    StitchGrid mesh{m.v.size(),radial,rows};
    const float split=.79f;
    const float hem=who.woman?.097f:who.id==3?.086f:.093f;
    auto panelShape=[&](float u,float v) {
        float angle=tau*u,sn=std::sin(angle),cs=std::cos(angle);
        float outside=side*sn,inside=clamp(-outside);
        float row=std::round(v*rows),t=clamp((row-lower)/upper);
        float q=mix(hem,split,clamp(row/lower));
        Frame legFrame=limb.station(q);
        float knee=bump(q-limb.split,.093f);
        float calf=bump(q-.281f,.158f);
        float thigh=ramp(q,.466f,.781f);
        float shin=.0057f*sq(clamp(cs))*calf;
        float cuff=.011f*ramp(q,.161f,.056f);
        float cut=.063f+cuff*.527f+.016f*calf+.014f*knee+.0357f*thigh;
        cut-=.0143f*ramp(q,hem+.057f,hem);
        float compression=.61f+.58f*bent;
        // The cloth stretches out over the kneecap and gathers behind
        // the knee. Diagonal folds stack naturally above each cuff.
        float back=clamp(-cs),front=clamp(cs);
        float stack=.011f*ridge(q-.156f+.034f*sn+.022f*cs,.039f);
        stack+=.0089f*ridge(q-.216f-.031f*sn+.024f*cs,.042f)*athletic;
        float kneeLine=q-limb.split-.046f*outside-.029f*cs;
        float folds=.0109f*ridge(kneeLine+.042f,.044f)-.0074f*ridge(kneeLine-.073f,.039f);
        folds+=.0075f*ridge(q-.41f+.068f*outside,.048f)*front;
        folds*=compression*(.771f+.473f*back-.418f*front);
        float crease=.00381f*ridge(sn-.173f*side-.262f*(q-.63f),.235f)*front;
        crease+=.0049f*ridge(q-.714f+.119f*outside,.061f)*front;
        float hanging=.00456f*std::sin(6*angle+q*2.18f)*athletic;
        float wrinkle=(stack+folds+crease+hanging)*ramp(q,hem,hem+.048f);
        float lateral=(cut+.003f*thigh)*width-.0039f*thigh*inside+wrinkle;
        float depth=(cut+.007f*calf+.009f*thigh)*width+shin+wrinkle;
        float pressure=back*knee*bent;
        depth+=.008f*knee*front*bent-.017f*pressure;
        V point=legFrame.at(sn*lateral,cs*depth-.009f*calf+.008f*thigh);
        if (t>0) {
            V hemline=pelvis.point(waistLine(who,sn,cs));
            V seat=pelvis.dir({side*.016f*.5f*(1+outside),-.018f*back,-.064f});
            if (outside<0) {
                V center=pelvis.point(waistLine(who,0,cs));
                hemline=center+fork*inside;
                seat=mix(seat,pelvis.x*(side*.031f)-pelvis.z*.024f,inside);
            }
            V a=point+limb.upper*(.122f-.077f*inside);
            V b=hemline+seat;
            float arc=std::sin(pi*t);
            float seatFold=.011f*ridge(t-.33f-.241f*outside,.18f)*front;
            seatFold+=.0082f*ridge(t-.638f+.241f*outside,.166f)*front;
            seatFold+=.0083f*ridge(t-.82f+.421f*outside,.196f)*back;
            V press=legFrame.dir({sn,cs,0})*(seatFold*arc);
            point=mix(mix(mix(point,a,t),mix(a,b,t),t),mix(mix(a,b,t),mix(b,hemline,t),t),t)+press;
            wrinkle=mix(wrinkle,0,t)+seatFold*arc;
        }
        float worn=.956f+.084f*knee+.048f*calf+.043f*std::sin(4*angle+q*14);
        Paint cloth=tone(who.pants,worn+17*wrinkle-.142f*pressure);
        return Point{point,cloth};
    };
    panel(m,Frame{},radial,rows,true,{.517f,.932f},panelShape);
    int ribbing=who.density(2,4,6);
    Paint cuff=who.id==2?tone(who.top,.874f):tone(who.pants,.78f);
    panel(m,Frame{},radial,ribbing,true,{.319f,.048f},[&](float u,float v) {
        float x=u>=.5f?u-.5f:u+.5f;
        float rib=.00087f*std::cos(4*pi*v)+.00071f*std::sin(9*tau*u);
        auto sample=mesh.sample(m,x,v*.047f);
        V pos=sample.p+sample.n*(.0028f+rib);
        return Point{pos,tone(cuff,.91f+73*rib)};
    });
    if(who.detail==0) return;
    const float center=.5f+.25f*side;
    float trim=who.shape.trim==1?.037f:who.shape.trim==4?.028f:.012f;
    Paint piping=who.shape.trim==1?tone(who.top,.718f):
                      who.shape.trim==4?tone(who.sash,.719f):tone(who.pants,1.238f);
    panel(m,Frame{},3,rows,false,{.019f,.857f},[&](float u,float v) {
        float x=center+(u-.5f)*trim;
        V point=mesh.raised(m,x,.047f+.953f*v,.0018f+.00127f*std::sin(pi*u));
        return Point{point,tone(piping,.823f+.289f*std::sin(pi*u))};
    });
    // Keep the cargo pouch against the thigh on deep stances. The gusset
    // opens under its overlapping flap, with a dull press stud at each end.
    if(who.id==0 || who.id==4 || who.id==7 || who.id==8) {
        int cols=who.density(5,7,10),height=who.density(4,6,8);
        float x0=center-side*.036f;
        float widthUV=.211f;
        auto pocket=[&](float u,float v,float relief) {
            float x=x0+(u-.5f)*widthUV*(1+.039f*std::sin(pi*v));
            float y=.566f+.207f*v+.006f*(u-.5f)*side;
            return mesh.raised(m,x,y,relief);
        };
        panel(m,Frame{},cols,height,false,{.128f,.175f},[&](float u,float v) {
            float crease=.0029f*ridge(u-.28f+.046f*v,.157f)-.0026f*ridge(u-.755f,.143f);
            float edge=ramp(u,0,.136f)*ramp(u,1,.856f)*ramp(v,0,.16f)*ramp(v,1,.86f);
            float depth0=.00196f+(.0106f+crease)*edge;
            float tint=.724f+.206f*edge+24*crease;
            return Point{pocket(u,v,depth0),tone(who.pants,tint)};
        });
        StitchGrid flap{m.v.size(),cols,4};
        panel(m,Frame{},cols,4,false,{.131f,.042f},[&](float u,float v) {
            float h=.791f+.243f*v-.043f*std::sin(pi*u);
            float edge=ramp(u,0,.119f)*ramp(u,1,.879f);
            float depth0=.0031f+.0124f*edge*(1-.43f*v)+.0027f*std::sin(pi*v);
            float tint=.883f+.211f*std::sin(pi*v)+.061f*std::cos(18*u);
            return Point{pocket(u,h,depth0),tone(who.pants,tint)};
        });
        for(float stud:{.156f,.844f}) {
            auto anchor=flap.sample(m,stud,.379f);
            V tangent=unit(cross(limb.upper,anchor.n),rig.pelvis.x);
            V bitangent=cross(anchor.n,tangent);
            Paint metal{0x62533f,0,.443f,Surface::Brass};
            panel(m,Frame{},6,2,true,{.025f,.004f},[&](float u,float v) {
                V delta=tangent*std::sin(tau*u)+bitangent*std::cos(tau*u);
                V p=anchor.p+delta*(.0042f-.0039f*sq(v))+anchor.n*(.00021f+.0018f*v);
                return Point{p,metal};
            });
        }
    }
    // A slanted pocket welt and top bar tack are stitched onto each hip.
    panel(m,Frame{},3,8,false,{.013f,.173f},[&](float u,float v) {
        float x=center-side*mix(.031f,.116f,v)+(u-.5f)*.024f;
        V point=mesh.raised(m,x,.801f+.148f*v,.0017f+.0021f*std::sin(pi*u));
        Paint thread=tone(who.pants,.719f+.581f*std::sin(pi*u));
        return Point{point,thread};
    });
    if (who.detail>1) {
        panel(m,Frame{},2,2,false,{.016f,.004f},[&](float u,float v) {
            float x=center-side*.031f+(u-.5f)*.029f;
            return Point{mesh.raised(m,x,.797f+.007f*v,.0043f),tone(who.sash,.436f)};
        });
    }
}

// The boot flexes at the ankle. Its rubber sole follows the recorded foot
// whilst the padded leather cuff tilts with the shin and stays inside the
// trouser cuff, even on toe-off. All dimensions are in local metres.
void shoes(Mesh& m,const Person& who,const Frame& f,int i,V shin={},float other=.32f,const Pose* pose=nullptr) {
    const int n=who.density(8,12,20);
    const float side=float(2*i-1);
    const bool light=who.id==1 || who.id==6;
    Paint leather=light?ivory.as(Surface::Leather):Paint{0x222126,0,.324f,Surface::Leather};
    Paint sole=light?tone(ivory,.721f).as(Surface::Rubber):Paint{0x161519,0,.156f,Surface::Rubber};
    Paint trim=light?tone(leather,.57f):tone(leather,1.86f);
    Frame cuff=f;
    if (len2(shin)>.1f) cuff=bone(f.o,f.o+shin,f.x);
    const size_t start=m.v.size();
    auto shaped=[&](const Section& level,float u) {
        float a=tau*u,sn=std::sin(a),cs=std::cos(a);
        float toe=clamp(cs),heel=clamp(-cs);
        float toeBox=ramp(level.h,.024f,-.051f);
        float arch=bump(cs+.096f,.33f)*clamp(-sn*side);
        float wide=1+toeBox*(.446f*sq(cs)-.212f*heel-.103f*arch);
        float x=level.w*sn*wide-side*.0067f*sq(toe)*toeBox;
        float y=level.offset+level.d*cs;
        float z=level.h+cs*level.rake;
        return V{x,y,z};
    };
    // Tread, welt and a narrow abrasion line around the toe.
    constexpr Section base[]={{-.082f,.054f,.127f,.048f},{-.079f,.057f,.136f,.049f,.002f},
        {-.069f,.060f,.138f,.049f,.004f},{-.064f,.061f,.139f,.049f,.005f},
        {-.059f,.058f,.136f,.049f,.005f}};
    panel(m,f,n,4,true,{.661f,.023f},[&](float u,float v) {
        int j=int(v*4+.5f);
        V point=shaped(base[j],u);
        float shade=j==3?1.42f:j==1?.873f:1;
        return Point{point,tone(sole,shade)};
    });
    const uint32_t bottom=uint32_t(m.v.size());
    for(int j=0;j<n;++j) {
        auto p=shaped(base[0],float(j)/n);
        m.v.push_back({f.point(p),-f.z,tone(sole,.69f),{p.x,p.y,0},true,true});
    }
    for(uint32_t j=1;j+1<uint32_t(n);++j) m.idx.insert(m.idx.end(),{bottom,bottom+j,bottom+j+1});
    // Allow a few millimetres of compliance in the supporting sole.
    // Keep a lifted foot free when the opposite shoe is planted. This
    // never changes the recorded skeletal ankle and toe markers.
    float gap=1;
    for(size_t j=start;j<m.v.size();++j) gap=std::min(gap,m.v[j].p.z);
    float support=gap>0?ramp(gap-other,.009f,.001f):1;
    float settle=gap*ramp(gap,.027f,.012f)*support;
    // The feet can straddle a curb. Offset the lower leather with the
    // rubber so the ankle stays joined. Leave the leg and swing intact.
    if (pose && pose->ground && gap<.043f) {
        const float scale=std::max(.0001f,who.shape.height*pose->size);
        const float radius=.001f+.068f*pose->speed;
        float flat=-1,contact=-1;
        // Sample the flat tread and the outer bevel, including the tip.
        const size_t edge=start+2*size_t(n+1);
        for (size_t j=start;j<edge;++j) {
            const V v=m.v[j].p;
            const V world=pose->pos+local(v,pose->angle)*scale;
            const float floor=(pose->ground(world,radius)-pose->pos.z)/scale;
            flat=std::max(flat,-v.z);
            contact=std::max(contact,floor-v.z);
        }
        settle-=(contact-flat)*ramp(gap,.043f,.012f);
    }
    for(size_t j=start;j<m.v.size();++j) m.v[j].p.z-=settle;
    if(pose && pose->treads){
        // Derive both centres from this frame's actual tread ring. Capture the
        // local curb correction, including toe-off, without moving the pose.
        const float scale=pose->size*who.shape.height;
        auto centre=[&](float y) {
            const V v=f.at(0,y,base[0].h)-up*settle;
            return pose->pos+local(v,pose->angle)*scale;
        };
        const auto& tread=base[0];
        const float span=tread.d-tread.w;
        (*pose->treads)[2*i]=centre(tread.offset-span);
        (*pose->treads)[2*i+1]=centre(tread.offset+span);
    }
    constexpr Section upper[]={{-.061f,.057f,.136f,.049f,.004f},
        {-.048f,.057f,.135f,.049f,.006f},{-.034f,.056f,.128f,.045f,.001f},
        {-.019f,.055f,.115f,.039f,-.006f},{-.003f,.052f,.094f,.022f,-.012f},
        {.022f,.051f,.072f,.009f,-.011f},{.039f,.049f,.061f,.003f,-.005f},
        {.064f,.05f,.058f,-.001f},{.079f,.052f,.057f,-.003f},
        {.097f,.051f,.056f,-.004f},{.111f,.041f,.047f,-.004f}};
    constexpr int levels=int(sizeof(upper)/sizeof(*upper))-1;
    StitchGrid body{m.v.size(),n,levels};
    panel(m,Frame{},n,levels,true,{.533f,.218f},[&](float u,float v) {
        int j=int(v*levels+.5f);
        V point=shaped(upper[j],u);
        float weight=ramp(point.z,-.017f,.063f);
        V position=mix(f.point(point),cuff.point(point),weight);
        position.z-=settle*ramp(v,.359f,.09f);
        float crease=.906f+.097f*std::cos(j*1.877f+tau*u);
        float wax=j==8?1.241f:j==7?.736f:crease;
        return Point{position,tone(leather,wax)};
    });
    if(who.detail==0) return;
    // Toe cap and lateral heel stay follow the surface rather than ending
    // on a floating chord through the shoe.
    panel(m,Frame{},8,2,false,{.201f,.005f},[&](float u,float v) {
        float x=.291f+.418f*u;
        float y=.168f+.133f*std::sin(pi*u)+.023f*v;
        V pos=body.raised(m,x,y,.00126f+.0011f*std::sin(pi*v));
        return Point{pos,trim};
    });
    for (float sign : {-1.f,1.f}) {
        panel(m,Frame{},4,6,false,{.027f,.113f},[&](float u,float v) {
            float x=.5f+sign*(.208f+.153f*v)+.064f*(u-.5f);
            float y=.082f+.562f*v;
            V pos=body.raised(m,x,y,.0018f+.00116f*std::sin(pi*u));
            return Point{pos,tone(leather,.827f+.498f*std::sin(pi*u))};
        });
    }
    // Padded tongue, crossing laces and a small heel pull.
    panel(m,Frame{},5,7,false,{.063f,.144f},[&](float u,float v) {
        float x=.5f+.147f*(u-.5f);
        V pos=body.raised(m,x,.326f+.523f*v,.0023f+.0026f*std::sin(pi*u));
        return Point{pos,tone(leather,.726f+.232f*std::sin(pi*u))};
    });
    int pairs=who.detail>1?6:3;
    Paint lace=tone(leather,light?.738f:1.591f).as(Surface::Fabric);
    for(int j=0;j<pairs;++j) for(float sign : {-1.f,1.f}) {
        float h=.338f+.431f*j/pairs;
        panel(m,Frame{},6,1,false,{.061f,.004f},[&](float u,float v) {
            float x=.418f+.164f*u;
            float y=h+.049f*(.5f+sign*(u-.5f))+.016f*v;
            float lift=.0041f+.0023f*std::sin(pi*u)+.00083f*sign;
            return Point{body.raised(m,x,y,lift),lace};
        });
    }
    panel(m,Frame{},4,5,false,{.022f,.093f},[&](float u,float v) {
        float x=.068f*(u-.5f);
        float lift=.0023f+.0044f*std::sin(pi*v);
        return Point{body.raised(m,x-std::floor(x),.431f+.472f*v,lift),tone(trim,.69f)};
    });
}

void fighter(Mesh& m, const Person& who, const Rig& rig, const Pose& p) {
    singlet(m,who,rig);
    for(int i=0;i<2;++i) {
        trouser(m,who,rig,i);
        auto shoeStart=m.v.size();
        V shin=unit(rig.legs[i].b-rig.legs[i].c);
        shoes(m,who,rig.feet[i],i,shin,soleClearance(rig.feet[1-i]),&p);
        anchor(m,shoeStart,rig.feet[i],true);
        forearm(m,who,rig,i);
        fist(m,who,rig,i);
    }
    belt(m,who,rig,p);
    bindWrist(m,who,rig,p);
    if (!p.hideHead) portrait(m,rig.head,who,p);
}

// Export the final pose at the same scale, heading and ground offset as
// the vertices, including foot placement and any procedural blend. All
// markers use the recording convention. Only palm directions are unit axes.
void solvedPose(Skeleton& result,const Pose& pose,const Rig& rig,float scale,float rise) {
    auto stage=[&](V p) {
        return pose.pos+(local(p,pose.angle)+up*rise)*scale;
    };
    result.pelvis=stage(rig.pelvis.o);
    result.chest=stage(rig.chest);
    result.neck=stage(rig.neck);
    result.eyes=stage(rig.head.at(0,.088f,0));
    result.gaze=stage(rig.head.at(0,.486f,0));
    result.crown=stage(rig.head.at(0,0,.119f));
    for(int i=0;i<2;++i) {
        const Chain& leg=rig.legs[i];
        const Chain& arm=rig.arms[i];
        result.hips[i]=stage(leg.a);
        result.knees[i]=stage(leg.b);
        result.ankles[i]=stage(leg.c);
        result.toes[i]=stage(rig.feet[i].at(0,.147f,-.039f));
        result.shoulders[i]=stage(arm.a);
        result.elbows[i]=stage(arm.b);
        result.wrists[i]=stage(arm.c);
        result.knuckles[i]=stage(rig.hands[i].at(0,0,.097f));
        result.palm[i]=local(rig.hands[i].y,pose.angle);
        result.closure[i]=clamp(rig.closure[i]);
    }
}

// Root travel has already closed the distance. Take the excess lunge out
// of the recording at close range, keeping both shoes on their own marks.
void makeRoom(Rig& rig,const Pose& p,float gap,float scale) {
    if (p.move==Move::Kick || p.move==Move::Evade) return;
    const float space=.5f*(gap-.427f)/scale;
    const float excess=rig.head.at(0,.088f,0).y-space;
    if (excess<=0) return;
    const float excessLean=std::max(0.f,rig.head.o.y-rig.pelvis.o.y-.117f);
    const float shift=excess*ramp(excess,0,.056f);
    const float pitch=std::min(shift,excessLean)/.678f;
    const Frame settle=Frame{}.rotated(0,pitch);
    const V hips=rig.pelvis.o;
    auto sitBack=[&](V v){return hips+settle.dir(v-hips);};
    V pull={0,rig.head.o.y-sitBack(rig.head.o).y-shift,0};
    for (const Chain& leg:rig.legs) {
        const float span=len(leg.b-leg.a)+len(leg.c-leg.b)-.001f;
        const float height=std::sqrt(std::max(0.f,sq(span)-len2((leg.a+pull-leg.c).xy())));
        pull.z=std::min(pull.z,leg.c.z+height-leg.a.z);
    }
    rig.pelvis.o+=pull;
    rig.trunk={sitBack(rig.trunk.o)+pull,settle.dir(rig.trunk.x),settle.dir(rig.trunk.y),settle.dir(rig.trunk.z)};
    rig.chest=sitBack(rig.chest)+pull;
    rig.neck=sitBack(rig.neck)+pull;
    rig.head.o=sitBack(rig.head.o)+pull;
    for (int i=0;i<2;++i) {
        Chain& arm=rig.arms[i];
        const V offset=sitBack(arm.a)+pull-arm.a;
        arm.a+=offset;
        arm.b+=offset;
        arm.c+=offset;
        rig.hands[i].o+=offset;
        Chain& leg=rig.legs[i];
        const V aim=unit(leg.c-leg.a),thigh=leg.b-leg.a;
        const V knee=thigh-aim*dot(aim,thigh);
        leg=reach(leg.a+pull,leg.c,knee,len(thigh),len(leg.c-leg.b));
    }
}

// Fit the moving knuckle to the other performer's actual guard, cheek or
// torso after retargeting. Never change the contact time or either root.
void fitStrike(Rig& rig,const Pose& p,float scale,const Rig& other,const Pose& q,float otherScale,
               const Skeleton* previous=nullptr,float elapsed=-1) {
    if (p.move<Move::Jab || p.move>Move::Heavy || p.move==Move::Kick || q.move==Move::Evade) return;
    const V delta=local(q.pos-p.pos,-p.angle);
    const float facing=ramp(unit(delta).y,.65f,.93f);
    if (facing<=0) return;
    const int i=p.move==Move::Jab || p.move==Move::Hook ? 0 : 1;
    const float side=float(2*i-1);
    auto opponent=[&](V pt){return (delta+local(pt,q.angle-p.angle)*otherScale)/scale;};
    const bool body=p.move==Move::Heavy;
    V target=opponent(other.head.at(-side*.034f,.107f,-.043f));
    // A high kick can carry the head outside the original punching line.
    // The hand must not chase it or follow a hit reaction away from us.
    target.x=clamp(target.x,delta.x/scale-.089f,delta.x/scale+.089f);
    target.y=clamp(target.y,(delta.y-.245f*otherScale)/scale,(delta.y-.156f*otherScale)/scale);
    if (body)
        target=opponent(mix(other.chest,other.neck,.42f))+V{0,-.132f*otherScale/scale,0};
    if (q.move==Move::Guard) {
        const Chain& guard=other.arms[1-i];
        const V mark=body?mix(guard.b,guard.c,.53f):other.hands[1-i].at(0,0,.073f);
        target=opponent(mark)+V{0,-.052f*otherScale/scale,0};
    }
    Chain& arm=rig.arms[i];
    Frame& hand=rig.hands[i];
    const float upper=len(arm.b-arm.a),lower=len(arm.c-arm.b),pad=.097f;
    const float contact=contactPhases[int(p.move)-int(Move::Jab)];
    const float weight=accent(p.t,.03f,contact,.94f)*facing;
    if (weight<=0) return;
    const V recorded=hand.at(0,0,pad);
    const float range=ramp(len(delta),1.59f,1.12f);
    const float amount=ramp(weight,0,.86f)*range;
    if (amount<=0) return;
    V tip=mix(recorded,target,weight);
    tip.y=std::min({recorded.y,tip.y,target.y-.122f*(1-weight)});
    const V pole={side*(p.move==Move::Hook?1.7f:.69f),-.55f,p.move==Move::Hook?-.14f:-1.f};
    const Chain line=reach(arm.a,tip,pole,upper,lower+pad);
    const V axis=unit(line.c-line.b);
    const V wrist=mix(arm.c,line.b+axis*lower,amount);
    const V aim=unit(arm.c-arm.a),first=arm.b-arm.a;
    const V elbow=p.captured?unit(first-aim*dot(first,aim),pole):V{side*.689f,-.744f,-1.154f};
    arm=reach(arm.a,wrist,mix(elbow,pole,amount),upper,lower);
    // Transport the grip with the forearm, retaining its original roll.
    const Rotation align=Rotation{cross(hand.z,axis),1+dot(hand.z,axis)}.normalized();
    hand=interpolate(hand,axial(arm.c,axis,align.apply(hand.y)),amount);
    // A guard can disappear between two samples. Turn the elbow smoothly
    // through that change, using simulation time so hit stop holds the pose.
    if (previous && elapsed>=0 && elapsed<.09f) {
        auto here=[&](V v){return local(v-p.pos,-p.angle)/scale;};
        const Chain last={here(previous->shoulders[i]),here(previous->elbows[i]),here(previous->wrists[i])};
        const float travel=std::max(len(arm.c-last.c),len(arm.b-last.b));
        const float allowance=elapsed*(p.move==Move::Jab && !p.captured ? 11.6f : 8.7f);
        if (travel>allowance && len2(last.c-last.b)>.01f) {
            const float t=allowance/travel;
            Chain blend=blendChain(last,arm,arm.a,pole,t,nullptr);
            arm=reach(arm.a,blend.c,blend.b-arm.a,upper,lower);
            Frame grip=axial(last.c,here(previous->knuckles[i])-last.c,local(previous->palm[i],-p.angle));
            hand=interpolate(grip,hand,t);
        }
    }
    hand.o=arm.c;
}

void renderFighter(Mesh& out,const Pose& p,const Person& who,const Rig& rig,Skeleton* result) {
    const auto start=out.v.size();
    fighter(out,who,rig,p);
    float rise=0;
    // A falling fighter may land on a palm, hip or shoulder before the back.
    if (p.move==Move::Down) {
        for(size_t j=start;j<out.v.size();++j)
            rise=std::max(rise,-out.v[j].p.z);
    }
    float scale=p.size*who.shape.height;
    attachHead(p,rig.head,.088f,scale,rise);
    if (result) solvedPose(*result,p,rig,scale,rise);
    place(out,start,p,scale,rise);
}

} // namespace cast

void drawExchange(Mesh& out,const std::array<Pose,2>& poses,
                  const std::array<Skeleton*,2>& joints,const std::array<float,2>& elapsed) {
    const float gap=len(poses[1].pos-poses[0].pos);
    cast::Person who[]={cast::Person(poses[0]),cast::Person(poses[1])};
    cast::Rig rig[2];
    float scale[2];
    for (int i=0;i<2;++i) {
        scale[i]=poses[i].size*who[i].shape.height;
        rig[i]=cast::animate(who[i],poses[i]);
        cast::retarget(rig[i],who[i],poses[i]);
        cast::makeRoom(rig[i],poses[i],gap,scale[i]);
    }
    for (int i=0;i<2;++i) {
        cast::fitStrike(rig[i],poses[i],scale[i],rig[1-i],poses[1-i],scale[1-i],joints[i],elapsed[i]);
        cast::renderFighter(out,poses[i],who[i],rig[i],joints[i]);
    }
}

void drawActor(Mesh& out, const Pose& p) {
    drawActor(out,p,nullptr);
}

void drawActor(Mesh& out,const Pose& p,Skeleton* result) {
    const auto start=out.v.size();
    if (p.kind==Kind::Spectator) {
        if (result) *result={};
        cast::spectator(out,p);
        cast::place(out,start,p,p.size);
        return;
    }
    cast::Person who(p);
    cast::Rig rig=cast::animate(who,p);
    cast::retarget(rig,who,p);
    cast::renderFighter(out,p,who,rig,result);
}

} // namespace siraj

#include "Oki.inl"
