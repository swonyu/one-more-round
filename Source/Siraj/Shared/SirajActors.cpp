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

constexpr Paint black{0x181920,0,.085f,Surface::Fabric};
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
    {0xb07d5f,0x14151a,0x242529,0x1b1e23,0xe7621a,0xdf5715,Cut::Crop,1.f,1.035f,1.03f,1.026f,1.019f,1.095f,.681f,0},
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
        skin(shape.complexion,0,.147f,Surface::Skin),hair(shape.hair,0,.186f,Surface::Fabric),
        top(shape.shirt,0,id==1 ? .43f : .093f,Surface::Fabric),
        pants(shape.pants,0,id==1 ? .218f : .103f,Surface::Fabric),
        sash(shape.sash,id==0 ? .031f : .002f,.162f,Surface::Fabric),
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

// Baked crowd members have a closed silhouette at bleacher scale. Variants
// change street clothes separately from their face and build.
void spectator(Mesh& m, const Pose& p) {
    Person person(p);
    const bool seated=p.move==Move::Sit, cheering=p.move==Move::Cheer;
    const uint32_t variant=uint32_t(p.variant);
    const float phase=tau*p.t+.791f*float(variant%13u);
    // A tired spectator relaxes into exactly the standing pose. The
    // response has its own amplitude and never changes the vertex order.
    const float response=cheering ? 1-clamp(p.fatigue) : 0;
    const float bounce=.5f+.5f*std::sin(phase);
    const float lift=response*bounce;
    constexpr uint32_t colors[]={0x677590,0x434847,0x834036,0xb9ad91,0x384851,0xb77939,
                                 0x625861,0x20655d,0xb0b2b1,0x9a6367,0x505060,0x323238};
    Paint coat{colors[(variant*7u+variant/8u)%12u],0,.075f,Surface::Fabric};
    Paint jeans{colors[(variant*5u+3u)%12u],0,.062f,Surface::Fabric};
    jeans=tone(jeans,.56f);
    float stature=person.shape.height;
    V hip={0,0,seated ? .555f : .912f*stature+.036f*lift};
    Frame trunk=Frame{hip}.rotated(.1f*std::sin(float(variant)),-(seated ? .235f : .039f)+lift*.105f,
                                     .044f*std::sin(phase));
    float build=.17f*person.shape.bulk;
    loft(m,trunk,coat,6,{{-.112f,build,.132f},{.139f,build*.87f,.114f},
                         {.423f,build+.043f,.141f},{.51f,.072f,.064f}});
    Frame head=trunk.shifted(0,.028f,.645f*stature).rotated(.166f*std::cos(phase),lift*.19f);
    m.tube(trunk.at(0,0,.415f),head.o,.073f,.059f,person.skin,5,false);
    attachHead(p,head,.101f,p.size);
    if (!p.hideHead) {
        loft(m,head,person.skin,6,{{-.118f,.052f,.068f,.027f},{-.026f,.094f,.111f},
                                  {.062f,.096f,.107f},{.117f,.046f,.061f}});
        loft(m,head,person.hair,6,{{-.022f,.101f,.117f,-.012f,.074f},
                                    {.09f,.102f,.111f,-.015f},{.147f,.057f,.076f,-.013f}});
        if (variant%4u==1u) {
            m.obox(head.at(0,.095f,.064f),head.x*.079f,head.y*.066f,head.z*.011f,coat);
            m.tube(head.at(0,0,.066f),head.at(0,0,.156f),.121f,.075f,coat,7);
        }
    }
    for (float s : {-1.f,1.f}) {
        V eye=head.at(s*.036f,.1f,-.007f);
        if (!p.hideHead)
            m.tri(eye-head.x*.024f,eye+head.x*.021f,eye+head.y*.011f+head.z*.013f,person.hair);
        V thigh=hip+V{s*.103f,0,0};
        V knee=seated ? V{s*.174f,.392f,.483f} : V{s*.136f,.056f,.497f*stature};
        V ankle=seated ? V{s*.166f,.406f,.078f} : V{s*.184f,.057f*s,.078f};
        m.tube(thigh+up*.043f,knee-up*.049f,.108f,.082f,jeans,6,false);
        m.tube(knee+up*.034f,ankle-up*.016f,.089f,.058f,jeans,6,false);
        m.obox(ankle+V{0,.042f,-.021f},V{.063f,0,0},V{0,.137f,0},V{0,0,.057f},rubber);
        V shoulder=trunk.at(s*(build+.019f),0,.391f);
        V elbow=trunk.at(s*(build+.106f),.053f,.134f);
        V hand=trunk.at(s*(build+.091f),.133f,-.09f);
        if (seated) {
            elbow=trunk.at(s*.225f,.151f,.146f);
            hand=trunk.at(s*.146f,.368f,.082f);
        } else {
            if (variant%3u==0) {
                elbow=trunk.at(.197f*s,.16f,.155f);
                hand=trunk.at(-.045f*s,.184f,.214f+s*.049f);
            }
            if (response>0) {
                float k=variant%3u && s<0 ? 1-bounce : bounce;
                V raisedElbow=trunk.at(s*(.383f-.096f*k),.095f,.53f+.12f*k);
                V raisedHand=trunk.at(s*(.202f+.107f*k),.241f,.681f+.24f*k);
                V arc=trunk.dir({s*.153f,.147f,0})*std::sin(response*pi);
                elbow=mix(elbow,raisedElbow,response)+arc;
                hand=mix(hand,raisedHand,response)+arc+trunk.y*(.202f*std::sin(response*pi));
            }
        }
        m.tube(shoulder,elbow,.092f,.066f,coat,5,true);
        m.tube(elbow,hand,.066f,.041f,variant%2u ? coat : person.skin,5,false);
        m.tube(hand,hand+unit(hand-elbow)*.089f,.053f,.044f,person.skin,5,true);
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

void clearFloor(Frame& shoe) {
    auto level=[&](float z,float x,float y,float shift,float rake) {
        return shoe.o.z+shoe.z.z*z+shoe.y.z*shift-
               std::sqrt(sq(shoe.x.z*x)+sq(shoe.y.z*y+shoe.z.z*rake));
    };
    float low=std::min({level(-.082f,.051f,.127f,.048f,0),level(-.079f,.057f,.136f,.049f,.002f),
                        level(-.067f,.061f,.138f,.049f,.004f)});
    shoe.o.z-=std::min(0.f,low);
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

Rig animate(const Person& who,const Pose& p) {
    Rig rig;
    const float t=clamp(p.t),time=p.time,energy=clamp(p.speed),tired=clamp(p.fatigue);
    const bool walking=p.move==Move::Walk || p.move==Move::Run;
    const bool sit=p.move==Move::Sit;
    const bool combat=p.fighting || (p.move>=Move::Guard && p.move<=Move::Down);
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
    float hipTurn=turnBody*.497f-.318f*kick+.159f*beat*gait;
    rig.pelvis=Frame{{drift,forward,height}}.rotated(0,pitch*(.24f+.54f*collapse),tilt*.46f).rotated(hipTurn);
    rig.trunk=Frame{rig.pelvis.at(0,0,.101f)}.rotated(0,pitch,tilt).rotated(turnBody);
    rig.twist=wrap(turnBody-hipTurn);
    float look=(!combat && !sit) ? .118f*std::sin(time*.84f) : .019f*breathing;
    float chin=-.042f-.114f*ready+.199f*flinch-.191f*guard-.196f*bow-.41f*introduction;
    rig.head=rig.trunk.shifted(0,.028f,.604f+.004f*breathing).rotated(
             -.882f*turnBody+look+.389f*collapse,
             chin-.71f*pitch*(1-collapse)+.166f*stagger,-.519f*tilt-.098f*flinch);
    rig.stretch=.52f;
    for(int i=0;i<2;++i) {
        bool left=i==0;
        float s=float(2*i-1);
        V hip=rig.pelvis.at(s*.094f*who.shape.shoulder,0,0);
        float width=(.111f+.066f*ready)*who.shape.shoulder;
        V shoe={s*width,s*(.059f-.307f*ready),.082f};
        float footYaw=s*(left ? .127f : .118f+.54f*ready),sole=0;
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
            float pull=accent(t,.186f,.473f,.749f);
            V wrist=left ? V{.012f+.023f*pull,.311f,.174f-.018f*pull}
                         : V{.059f-.027f*pull,.234f-.045f*pull,.235f+.043f*pull};
            V aim=left ? V{.976f,.122f,-.187f} : V{-.746f,.133f,.441f};
            if(!left) elbow=mix(elbow,{1.393f,.128f,-1.098f},introduction);
            hand=mix(hand,rig.trunk.point(wrist),introduction);
            axis=mix(axis,rig.trunk.dir(aim),introduction);
            clench=mix(clench,left ? .878f : .935f,introduction);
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
            V wrapping=left ? V{-.187f,-.934f,-.296f} : V{-.161f,-.877f,-.148f};
            palm=unit(mix(palm,rig.trunk.dir(wrapping),introduction));
        }
        rig.hands[i]=axial(arm.c,direction,palm);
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

// Captured positions already include stage placement. Convert them exactly
// once into this fighter's working scale before dressing the moving skeleton.
void retarget(Rig& rig, const Person& who, const Pose& p) {
    if (!p.captured || !(p.captureMix>0)) return;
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

// A shared seam curve is the edge of both the garment and the deltoid.
// The four quarter points are the front seam, shoulder ridge, back seam
// and armpit. The arm socket follows the scapula independently of the waist.
Frame shoulderFrame(const Rig& rig) {
    Frame shoulder=rig.trunk.shifted(0,.001f,.392f*rig.stretch/.52f);
    shoulder.o=mix(shoulder.o,(rig.arms[0].a+rig.arms[1].a)*.5f,.73f);
    return shoulder;
}

struct ArmOpening {
    Frame socket;
    float side,breadth,depth,press;
    ArmOpening(const Person& who,const Rig& rig,int i):
        socket(shoulderFrame(rig)),
        side(float(2*i-1)),breadth(who.shape.shoulder),depth(.73f+.27f*who.shape.bulk) {
        V relative=rig.arms[i].a-socket.o;
        socket.o+=socket.z*(dot(relative,socket.z)*.79f)+socket.y*(dot(relative,socket.y)*.58f);
        V down=unit(rig.arms[i].b-rig.arms[i].a,-socket.z);
        press=clamp(dot(down,socket.y));
    }
    V point(float front,float high,float distance=1,float relief=0) const {
        float top=std::max(0.f,high),under=std::min(0.f,high);
        float x=.154f*breadth+.019f*top+.014f*sq(under);
        float y=.004f+front*(.092f*depth+relief);
        float z=-.047f+high*(.111f+relief)+.019f*sq(under);
        x+=.009f*press*sq(front)+relief;
        y+=.039f*press*ramp(front,-.73f,.886f);
        float inside=clamp(1-distance),outside=std::max(0.f,distance-1);
        x-=.081f*outside+.171f*inside;
        z+=high*(.019f*outside-.101f*inside);
        y+=front*(.031f*outside-.096f*inside);
        return socket.at(side*x,y,z);
    }
};

void forearm(Mesh& m, const Person& who, const Rig& rig, int i) {
    const Chain& arm=rig.arms[i];
    ArmOpening opening(who,rig,i);
    const auto& socket=opening.socket;
    float side=opening.side;
    V axis=unit(arm.a-arm.b,socket.z);
    V outward=socket.x*side;
    V reference=socket.z*side;
    V rotation=cross(-outward,axis);
    reference+=cross(rotation,reference)+cross(rotation,cross(rotation,reference))/
               std::max(.001f,1-dot(outward,axis));
    Limb limb(arm,reference);
    float size=who.shape.bulk,flex=clamp(rig.closure[i]+.26f*rig.activity);
    int radial=who.density(8,13,21),steps=who.density(13,22,36);
    V center=arm.a+outward*.003f+socket.y*(.028f*opening.press)-socket.z*.039f;
    auto surface=[&](float a,float u) {
        float phase=u*1.146f;
        float q=std::min(phase,.758f);
        Frame f=limb.station(q);
        float sn=std::sin(a),cs=std::cos(a);
        float elbow=bump(q-limb.split,.078f);
        float fore=bump(q-.303f,.168f);
        float bicep=bump(q-.692f,.138f);
        float shoulder=bump(q-.987f,.152f);
        float radius=.031f+.0248f*fore+.0123f*elbow+.0201f*bicep+.0382f*shoulder+.009f*ramp(q,.431f,.712f);
        float thick=.0261f+.0301f*fore+.0138f*elbow+(.0228f+.0043f*flex)*bicep+
                    .0451f*shoulder+.0096f*ramp(q,.45f,.719f);
        float line=.0019f*bump(std::sin(a+q*2.2f+side*.43f),.131f)*bump(q-.27f,.196f);
        float outside=std::max(0.f,sn*side);
        float fold=.0032f*bump(q-.817f,.147f)*std::sin(3*a+7*q+side*.35f);
        float extensor=bump(sn*side-.716f,.352f)*bump(q-.371f,.131f)*.0037f;
        float triceps=bump(cs+.786f,.352f)*bump(q-.78f,.153f)*.0058f;
        float vein=bump(std::sin(a-4.34f*q+side),.154f)*bump(q-.281f,.16f);
        float vessel=.0021f*vein;
        V radialDir=f.x*sn+f.y*cs;
        float extension=dot(radialDir,limb.lower-limb.upper);
        float elbowBone=.0119f*elbow*extension;
        float tension=.0033f*flex*bicep*std::max(0.f,-extension);
        float shape=.0036f*shoulder*outside+.0031f*fore*sq(outside)+triceps+extensor+
                    .0065f*bicep*sq(std::max(0.f,cs))-.0027f*elbow*cs+line+elbowBone+tension+fold+vessel;
        float x=(radius+shape)*size*sn;
        float y=(thick+shape)*size*cs-.006f*elbow+.004f*bicep;
        float tendon=fold*10+line*19+extensor*9;
        float shade=1-.093f*elbow-.037f*std::sin(3*a+q*7)+tendon-.042f*vein;
        Paint albedo=tone(who.skin,shade);
        albedo.color=albedo.color*Color{1+.046f*elbow-.055f*vein,1-.013f*elbow,1-.032f*elbow+.044f*vein};
        V xyz=f.at(x,y,0);
        if (phase>.758f) {
            float t=clamp((phase-.758f)/.388f);
            float high=sn*side;
            float part=.5f+.5f*high;
            V boundary=opening.point(cs,high,.971f);
            float extension0=mix(.031f,.138f,part);
            float extension1=mix(.012f,.143f,part)*size;
            V from=xyz+limb.upper*extension0;
            V to=boundary+outward*extension1-socket.z*(.013f*part);
            from+=f.y*(cs*.026f)+f.x*(sn*.022f);
            to+=socket.y*(cs*.024f);
            V a0=mix(xyz,from,t),a1=mix(from,to,t),a2=mix(to,boundary,t);
            xyz=mix(mix(a0,a1,t),mix(a1,a2,t),t);
            // Round the outer belly of the deltoid. Local volume travels
            // with the humerus while the upper edge remains on the seam.
            V d=xyz-center;
            float radialDistance=std::sqrt(sq(dot(d,outward)/.073f)+sq(dot(d,socket.y)/.098f)+
                                           sq(dot(d,socket.z)/.105f))/size;
            float morph=.867f*(1-sq(sq(2*t-1)))*ramp(high,-.683f,.21f)*(1-.623f*opening.press);
            xyz=mix(xyz,center+d/clamp(radialDistance,.557f,1.37f),morph);
            albedo=tone(albedo,1-.134f*sq(t)-.053f*std::min(high,0.f));
        }
        return Point{xyz,albedo,{x,y,phase*.578f}};
    };
    const auto armStart=m.v.size();
    panel(m,Frame{},radial,steps,true,{.323f,.661f},[&](float u,float v) {return surface(tau*u,v);});
    // Blend the normal field across compressed axillary folds. The actual
    // surface tangents remain dominant where the arm enters the binding.
    for (int j=steps*6/10;j<=steps;++j) {
        float v=float(j)/float(steps);
        float shoulder=ramp(v,.638f,.792f)*ramp(v,.998f,.889f);
        for (int k=0;k<=radial;++k) {
            Vertex& vert=m.v[armStart+size_t(j*(radial+1)+k)];
            V delta=vert.p-center;
            V radialNormal=unit(delta+outward*(dot(delta,outward)*.431f));
            float amount=ramp(dot(delta,socket.z),-.123f,-.042f)*shoulder*.844f;
            vert.n=unit(mix(vert.n,radialNormal,amount),radialNormal);
        }
    }
    // Overlapping layers of cotton tape are wound up the forearm. The
    // diagonal edge is raised by only a millimetre above the preceding turn.
    int wraps=who.density(2,4,5);
    for (int j=0;j<wraps;++j) {
        float lo=-.022f+.182f*float(j)/float(wraps);
        float hi=lo+.238f/float(wraps);
        panel(m,Frame{},radial,who.density(1,2,3),true,{.261f,.0269f},[&](float u,float v) {
            float a=tau*u;
            float turn=.0146f*std::sin(a+.574f*float(j))+.0038f*std::sin(3*a+v);
            float q=mix(lo,hi,v)+turn;
            Frame f=limb.station(q);
            Point skin=surface(a,q/1.146f);
            V normal=unit(skin.xyz-f.o);
            float crimp=std::sin(8*a+float(j)*.734f+1.43f*v);
            float height=.0032f+.00196f*std::sin(v*pi*.84f)+float(j)*.000218f+.00079f*crimp;
            V p=skin.xyz+normal*height;
            float dye=.817f+.177f*v+.034f*std::cos(float(j))+.046f*crimp;
            return Point{p,tone(who.tape,dye),
                         V{skin.anchor.x,skin.anchor.y,q*.58f}};
        });
    }
}

// Curl each phalanx by travelling along the finger's centre line. Bending
// over a short arc keeps the skin continuous on both sides of each knuckle.
// The inner pad compresses as the knuckles curl into a closed fist.
void finger(Mesh& m, const Frame& hand, int digit, float bend, float breadth,
            const Person& who) {
    const float spread=float(digit)-1.5f;
    const float radius=(.01142f-.00061f*std::abs(spread))*breadth;
    const float length=(.101f-.0063f*std::abs(spread))*(.893f+.107f*breadth);
    const float a=.036f+1.31f*bend+.026f*std::abs(spread);
    const float b=a+.059f+1.61f*bend;
    const float c=b+.073f+1.021f*bend;
    auto angle=[&](float u) {
        float metacarpal=mix(-.107f,a,ramp(u,.034f,.376f));
        float proximal=mix(metacarpal,b,ramp(u,.374f,.726f));
        return mix(proximal,c,ramp(u,.725f,.941f));
    };
    int steps=who.density(5,9,15);
    int n=who.density(5,7,8);
    V p={spread*.0213f*breadth,-.0068f+.0012f*sq(spread),.058f-.0036f*sq(spread)};
    V centers[16]{p};
    float delta=1.f/float(steps);
    for (int j=1;j<=steps;++j) {
        float t=(float(j)-.5f)*delta;
        float w=angle(t);
        V advance={spread*(.048f-.027f*bend),std::sin(w),std::cos(w)};
        centers[j]=centers[j-1]+advance*(length*delta);
    }
    panel(m,hand,n,steps,true,{.066f,length},[&](float u,float v) {
        int row=int(v*float(steps)+.5f);
        float w=angle(v);
        float sn=std::sin(tau*u),cs=std::cos(tau*u);
        float joint=bump(v-.191f,.114f)+.85f*bump(v-.556f,.092f)+.61f*bump(v-.824f,.068f);
        float cap=std::sqrt(1-.997f*sq(ramp(v,.886f,1)));
        float width=radius*(.995f+.113f*joint-.183f*v)*cap;
        float compression=1-.318f*joint*bend*std::max(0.f,cs);
        float depth=width*(1.14f-.077f*v)*compression;
        V d={sn*width,std::cos(w)*cs*depth,-std::sin(w)*cs*depth};
        float tint=.971f+.034f*joint-.086f*std::max(0.f,cs)*joint;
        return Point{centers[row]+d,tone(who.skin,tint),{sn*width,cs*depth,length*v}};
    });
    if (who.detail>1) {
        V tip=centers[steps];
        Frame nail=hand.shifted(tip.x,tip.y,tip.z).rotated(0,-c);
        nail=nail.shifted(0,-.00874f*breadth,-.0087f);
        Paint bed=blend(who.skin,Paint{0xf8cbb4},.22f);
        ellipsoid(m,nail,{.0051f,.0012f,.0063f},bed,6,3);
    }
}

void fist(Mesh& m, const Person& who, const Rig& rig, int i) {
    Frame hand=rig.hands[i];
    float s=float(2*i-1),curl=clamp(rig.closure[i]),b=.83f+.176f*who.shape.bulk;
    int n=who.density(7,10,16);
    // A broad palm narrows at the wrist. Its backs follow four raised
    // metacarpals, most prominent just beneath the finger joints.
    panel(m,hand,n,who.density(5,9,13),true,{.237f,.104f},[&](float u,float v) {
        float a=tau*u,sn=std::sin(a),cs=std::cos(a);
        float cap=std::sqrt(1-.999f*sq(ramp(v,.801f,1)));
        float width=(.031f+.013f*ramp(v,.214f,.643f))*b;
        float x=width*sn*cap;
        float tendon=.00167f*std::cos(x*294.4f)*bump(v-.689f,.196f)*sq(std::min(0.f,cs));
        float pad=.0042f*bump2(sn+.48f*s,v-.457f,.417f,.211f);
        float depth=.0232f+.0032f*bump(v-.506f,.271f)-.0041f*ramp(v,.549f,.974f);
        float y=(depth+pad+tendon)*cs*cap;
        float z=mix(-.022f,.083f,v)-.0069f*sq(sn)*v*v;
        return Point{{x,y,z},tone(who.skin,.94f+.043f*cs+.081f*v)};
    });
    for(int j=0;j<4;++j) finger(m,hand,j,curl,b,who);
    V root=hand.at(-s*.028f*b,.006f,.021f);
    V knuckle=hand.at(-s*(.061f-.014f*curl)*b,.025f+.011f*curl,.058f);
    V tip=hand.at(-s*(.058f-.046f*curl)*b,.027f+.029f*curl,.093f-.032f*curl);
    sweep(m,root,knuckle*2-(root+tip)*.5f,tip,hand.y,.0171f*b,.0158f,who.skin,
          who.density(4,8,12),who.density(5,7,9),.618f);
    ellipsoid(m,Frame{tip,hand.x,hand.y,hand.z},{.0116f*b,.0112f,.0114f},who.skin,n/2+1,5);
    for(int j=0;j<who.density(1,2,3);++j) {
        float h=-.024f+.013f*float(j);
        panel(m,hand,n,3,true,{.247f,.0229f},[&](float u,float v) {
            float a=tau*u;
            float z=h+.0229f*v+.0053f*s*std::sin(a+.497f*float(j));
            float r=.0379f+.0058f*ramp(z,-.012f,.029f)+.00093f*std::sin(pi*v);
            float crease=.0009f*std::cos(3*a+7*v);
            float depth=.0313f+.00063f*float(j)+crease;
            return Point{{(r+crease)*b*std::sin(a),depth*std::cos(a),z},
                         tone(who.tape,.776f+.233f*std::sin(v*2.36f))};
        });
    }
}

// The top follows the pelvis at the hem and the shoulder line above the ribs.
// Cloth displacement is in garment space: the weave stays attached to the knit.
void singlet(Mesh& m, const Person& who, const Rig& rig) {
    float bulk=who.shape.bulk,frameWidth=who.shape.shoulder;
    int n=who.density(12,22,38);
    float scale=rig.stretch/.52f;
    Frame shoulder=shoulderFrame(rig);
    ArmOpening sockets[2]={{who,rig,0},{who,rig,1}};
    Frame centre=rig.pelvis;
    // Close the neck at the base of the jaw, spanning the trapezius muscles
    // as the head turns independently of the ribcage.
    V collar=shoulder.at(0,-.008f,.001f);
    V occiput=rig.head.at(0,-.019f,-.022f);
    Frame neck=bone(collar,occiput,unit(mix(shoulder.x,rig.head.x,.29f)));
    float neckSpan=std::max(.066f,len(occiput-collar));
    panel(m,neck,n,who.density(5,9,15),true,{.386f,.188f},[&](float u,float v) {
        float a=u*tau;
        float sn=std::sin(a),cs=std::cos(a);
        float width=(.0571f+.038f*sq(1-v)*sq(1-v)+.0057f*sq(v))*(.55f+.45f*bulk);
        float depth=(.0584f+.021f*sq(1-v)+.0039f*sq(v))*(.67f+.33f*bulk);
        float anterior=std::max(0.f,cs);
        float cord=bump(std::abs(sn)-(.269f+.717f*v),.144f)*anterior;
        float throat=(who.woman ? .0017f : .0058f)*bump2(sn,v-.517f,.362f,.128f)*anterior;
        float flexure=.0011f*std::sin(49*v+2*std::abs(sn))*bump(v-.623f,.136f)*anterior;
        float muscle=.0062f*cord+flexure;
        float pigment=.964f-.082f*bump(v-.883f,.193f)+.051f*cord+15*flexure;
        return Point{{(width+muscle)*sn,(depth+muscle+throat)*cs,neckSpan*v-.006f},
                     tone(who.skin,pigment)};
    });
    auto surface=[&](float a,float t,float relief=0.f) {
        float sn=std::sin(a),cs=std::cos(a);
        float front=std::max(0.f,cs),back=std::max(0.f,-cs);
        float lateral=std::abs(sn);
        float abdomen=bump(t-.225f,.212f);
        float ribs=bump(t-.577f,.231f);
        float chest=bump(t-.696f,.151f);
        float across=ramp(t,.651f,.861f);
        float collarBlend=ramp(t,.899f,1);
        float waist=.162f*frameWidth-(who.woman ? .028f : .012f)*abdomen;
        float width=(waist+.016f*ribs+.023f*chest+.017f*across)*(.72f+.28f*bulk);
        width-=.014f*bump(t-.616f,.123f)*sq(lateral);
        width=mix(width,.148f*frameWidth,collarBlend);
        float depth=(.116f-.017f*abdomen+.016f*ribs+.003f*rig.breath*chest)*
                    (.5f+.5f*bulk);
        depth+=chest*front*(who.woman ? .036f : .023f)*(.652f+.348f*bump(lateral-.494f,.26f));
        depth+=.017f*back*bump(t-.702f,.218f);
        depth=mix(depth,.073f,ramp(t,.744f,.991f));
        float height=t*scale*.604f+.008f;
        height-=.041f*front*front*ramp(t,.803f,1)+.012f*back*ramp(t,.841f,1);
        height-=.007f*lateral*bump(t-.796f,.105f);
        float pinch=.004f*bump(t-.054f,.18f)*std::sin(t*55+a*4);
        float gathered=.0056f*std::sin(t*53+7*sn+rig.twist*5)*bump(t-.19f,.166f);
        float tension=.0031f*std::sin(29*t+12*lateral)*bump(t-.521f,.196f)*front;
        float centreFold=-.0077f*bump(sn,.113f)*chest*front;
        float pulling=.0053f*std::sin(9*sn-39*t+2*rig.twist)*bump(t-.556f,.245f)*lateral;
        float fold=.00237f*std::sin(15*a+4.17f*t)*ramp(t,.763f,.29f);
        float seamLift=.0021f*bump(cs,.081f);
        // Two long, uneven tension folds radiate from each shoulder. The
        // weight shifts between them when the chest twists over the pelvis.
        float line1=lateral-.414f-.951f*(t-.778f)+sn*.071f*rig.twist;
        float line2=lateral-.659f-.433f*(t-.778f)+sn*.037f;
        float creases=.0081f*bump(line1,.087f)-.0057f*bump(line1-.114f,.076f);
        creases+=.0061f*bump(line2,.076f)-.0049f*bump(line2-.082f,.057f);
        creases*=front*bump(t-.808f,.143f);
        float wrinkle=pinch+gathered+pulling+fold+seamLift+tension+centreFold+creases+relief;
        float x=(width+wrinkle)*sn;
        float y=(depth+wrinkle)*cs+.008f*front*chest;
        V localPoint={x,y,height};
        V lower=centre.point(localPoint);
        V upper=shoulder.at(x,y,height-.49f*scale);
        V world=mix(lower,upper,ramp(t,.041f,.716f));
        float seamR=.0681f*(.67f+.33f*bulk);
        V neckline=neck.at(sn*(seamR+relief),cs*(seamR+.006f+relief),
                           .091f-.050f*front*front-.012f*back+relief*.71f);
        world=mix(world,neckline,collarBlend);
        if (lateral>.391f && t>.383f) {
            float ry=std::asin(clamp(cs,-1,1))/.745f,rz=(t-.73f)/.203f;
            float distance=std::sqrt(ry*ry+rz*rz);
            float arcZ=rz/std::max(distance,.018f),arcY=ry/std::max(distance,.018f);
            const auto& opening=sockets[sn<0 ? 0 : 1];
            V insert=opening.point(arcY,arcZ,distance,relief);
            world=mix(world,insert,ramp(distance,1.399f,.971f));
        }
        float wear=.973f+.051f*std::sin(9*a-2.9f*t)+wrinkle*5.7f+creases*6.2f;
        Paint ink=tone(who.top,wear);
        return Point{world,ink,localPoint};
    };
    int rows=who.density(12,21,34);
    panel(m,Frame{},n,rows,true,{1.071f,.617f},[&](float u,float v){return surface(tau*u,v);});

    // Ribbed crew neck, a second turned-over hem and the bound side seams.
    for(int j=0;j<2;++j) {
        float low=j==0 ? .956f : .013f;
        int pieces=who.density(2,3,5);
        panel(m,Frame{},n,pieces,true,{j==0 ? .462f : .996f,.026f},[&](float u,float v) {
            Point piece=surface(u*tau,low+(j==0 ? .044f : .05f)*v,.0031f+.0018f*std::sin(pi*v));
            Paint trim=who.shape.trim==1 ? tone(who.top,.69f) : who.shape.trim==4 ? who.sash : who.top;
            piece.paint=tone(trim,1.023f-.243f*std::cos(2*pi*v));
            return piece;
        });
    }
    if(who.detail>0) for(float s : {-1.f,1.f}) {
        panel(m,Frame{},4,18,false,{.012f,.471f},[&](float u,float v) {
            float height=.036f+.824f*v;
            float theta=s*(pi*.5f+.104f*std::sin(pi*v))+.071f*(u-.5f);
            Point piece=surface(theta,height,.0032f);
            piece.paint=tone(who.top,.739f+.38f*std::sin(pi*u));
            return piece;
        });
        // Armhole binding follows the shoulder insertion. A dark gusset
        // tucks beneath each arm when the fighter raises their guard.
        int radial=who.density(8,16,26);
        panel(m,Frame{},radial,4,true,{.643f,.022f},[&](float u,float v) {
            float phase=u*tau;
            float spread=.928f+.213f*v;
            float angle=s*pi*.5f+.745f*std::sin(phase)*spread;
            float t=.73f+.203f*std::cos(phase)*spread;
            Point part=surface(angle,t,.0017f+.00381f*std::sin(v*pi));
            Paint trim=who.shape.trim==1 ? tone(who.top,.653f) : who.top;
            part.paint=tone(trim,.725f+.638f*std::sin(v*pi));
            return part;
        });
        if (who.detail>1) {
            for (float phase : {0.f,.01f}) {
                panel(m,Frame{},2,10,false,{.004f,.073f},[&](float u,float v) {
                    float a=s*mix(1.282f,1.184f,v)+.033f*(u-.5f);
                    Point raised=surface(a,.902f+.072f*v-phase,.0038f);
                    raised.paint=tone(who.top,1+.321f*std::sin(pi*u));
                    return raised;
                });
            }
        }
    }
}

void belt(Mesh& m, const Person& who, const Rig& rig, const Pose& p) {
    int n=who.density(12,20,39);
    const Frame& f=rig.pelvis;
    float r=.177f*who.shape.shoulder;
    float depth=.131f*(.663f+.337f*who.shape.bulk);
    panel(m,f,n,who.density(4,7,11),true,{1.071f,.084f},[&](float u,float v) {
        float a=tau*u;
        float rib=std::sin(12.56f*v+1.22f*std::cos(a));
        float gather=std::sin(22*a+v*1.89f);
        float lift=.00191f*rib+.00135f*gather+ramp(v,0,.134f)*.0014f;
        float turn=.017f*ramp(v,.803f,1)+.008f*ramp(v,.143f,0);
        float h=who.id==0 ? .086f : .066f;
        float z=.023f+h*v-.011f*std::sin(a+.266f)+.0039f*std::sin(3*a+v);
        float tint=.919f+.057f*rib+.023f*gather-.168f*ramp(v,.785f,1);
        V point={(r+lift-turn)*std::sin(a),(depth+lift-turn)*std::cos(a),z};
        return Point{point,tone(who.sash,tint)};
    });
    if(who.shape.trim==3) return;
    Frame knot=f.shifted(.091f,.117f,.054f).rotated(.481f,.063f,-.164f);
    loft(m,knot,tone(who.sash,.785f),who.density(6,8,12),{
         {-.033f,.021f,.014f},{-.022f,.034f,.018f},{.006f,.028f,.023f},
         {.026f,.034f,.019f},{.036f,.021f,.013f}},true,.142f);
    for (int j=0;j<2;++j) {
        float s=float(2*j-1);
        float wave=std::sin(p.time*4.17f+float(j));
        V root=knot.o;
        V mid=knot.at(.031f*s,.049f,-.045f);
        float h=who.id==0 ? .198f : .132f;
        V end=knot.at(s*(.043f+.018f*wave),.059f+.053f*rig.activity,-h*(1+.163f*s));
        V knee=rig.legs[1].b;
        end.y=std::max(end.y,mix(root.y,knee.y+.118f,.576f));
        if (p.move==Move::Down) end.z=std::max(.012f,end.z);
        panel(m,Frame{},4,who.density(5,8,13),false,{.045f,h},[&](float u,float v) {
            V center=mix(mix(root,mid,v),mix(mid,end,v),v);
            float x=(u-.5f)*.045f;
            V pt=center+knot.x*x+knot.y*(.0038f*std::sin(u*pi)+.005f*std::sin(v*8)*v);
            pt.z+=.0091f*v*v*u*s;
            float weave=.785f+.196f*std::sin(u*pi)+.074f*std::sin(v*17.6f);
            return Point{pt,tone(who.sash,weave),{x,0,-v*h}};
        });
    }
}

// The retired champion cinches the last turn of tape before a round. One
// end follows the wrist and the pinched end belongs to the opposing hand.
void bindWrist(Mesh& m, const Person& who, const Rig& rig, const Pose& p) {
    if (p.move!=Move::Intro || who.id!=0) return;
    float freeHand=p.captured ? 1-clamp(p.captureMix) : 1;
    float catchTape=ramp(p.t,.113f,.267f)*ramp(p.t,.831f,.623f)*freeHand;
    if (catchTape<.015f) return;
    const Frame& left=rig.hands[0];
    const Frame& rightHand=rig.hands[1];
    V start=left.at(.013f,-.032f,-.003f);
    V end=rightHand.at(-.033f,.023f,.075f);
    V control=mix(start,end,.52f)+V{.006f,.025f,-.029f*(1-catchTape)};
    V axis=unit(cross(end-start,V{0,1,0}),{1,0,0});
    panel(m,Frame{},5,who.density(7,10,18),false,{.038f,.196f},[&](float u,float v) {
        float t=v*catchTape;
        float width=(.038f-.014f*t)*(.429f+.571f*catchTape);
        V middle=mix(mix(start,control,t),mix(control,end,t),t);
        V corner=axis*((u-.5f)*width);
        V bend={0,.0032f*std::sin(pi*u)+.0018f*std::sin(19*t),0};
        Paint dye=tone(who.tape,.783f+.243f*std::sin(pi*u)+.036f*std::cos(t*151));
        return Point{middle+corner+bend,dye,{u*width,t*.21f,0}};
    });
}

void trouser(Mesh& m, const Person& who, const Rig& rig, int i) {
    Limb limb(rig.legs[i],rig.pelvis.x);
    float width=who.shape.bulk*.51f+.49f;
    float s=float(2*i-1);
    int radial=who.density(9,17,24),rows=who.density(16,26,39);
    auto fabric=[&](float angle,float u,float offset) {
        float q=.036f+.972f*u;
        float sn=std::sin(angle),cs=std::cos(angle);
        float knee=bump(q-limb.split,.084f);
        float calf=bump(q-.287f,.167f);
        float thigh=ramp(q,.464f,.803f);
        float crease=.0059f*std::sin(61*q+3.5f*sn-.935f*cs)*bump(q-.466f,.137f);
        crease+=.0047f*std::sin(89*q+3*cs+2.4f*sn)*bump(q-.107f,.146f);
        crease+=.00236f*std::sin(14*angle+q*5.7f)+.00193f*std::cos(38*q+3*sn);
        float base=.054f+.0241f*calf+.0162f*knee+.043f*thigh-.026f*ramp(q,.854f,1.008f);
        float lateral=base*width+.005f*bump(q-.786f,.191f);
        float depth=(base+.008f*calf+.011f*thigh)*width+.003f*knee;
        depth+=.0091f*knee*cs*clamp(dot(limb.lower-limb.upper,limb.station(q).y));
        float x=sn*(lateral+crease+offset);
        float y=cs*(depth+crease+offset)-.009f*calf+.008f*thigh;
        Frame frame=limb.station(q);
        V point=frame.at(x,y,0);
        return Point{point,tone(who.pants,.954f+crease*5.5f),{x,y,q*.891f}};
    };
    panel(m,Frame{},radial,rows,true,{.534f,.892f},[&](float u,float v){return fabric(u*tau,v,0);});
    panel(m,Frame{},radial,3,true,{.369f,.038f},[&](float u,float v){
        Point hem=fabric(u*tau,v*.041f,.0034f);
        hem.paint=tone(who.pants,.779f+.154f*std::sin(pi*v));
        return hem;
    });
    if (who.detail>0) {
        panel(m,Frame{},4,rows,false,{who.shape.trim ? .024f : .0091f,.855f},[&](float u,float v) {
            float a=s*(pi*.5f+.027f*std::sin(4*v))+(u-.5f)*(who.shape.trim ? .205f : .082f);
            Point side=fabric(a,mix(.023f,.968f,v),.0029f);
            Paint seamPaint=who.shape.trim==1 ? tone(who.top,.79f) :
                who.shape.trim==4 ? who.sash : tone(who.pants,1.239f);
            side.paint=tone(seamPaint,.84f+.139f*std::sin(pi*u));
            return side;
        });
    }
}

void shoes(Mesh& m, const Person& who, const Frame& f, int i) {
    int n=who.density(8,12,18);
    float s=float(2*i-1);
    Paint leather=who.id==1 || who.id==6 ? ivory.as(Surface::Leather) : black.as(Surface::Leather);
    Paint sole=who.id==1 || who.id==2 ? tone(ivory,.868f).as(Surface::Rubber) : rubber;
    loft(m,f,sole,n,{{-.082f,.051f,.127f,.048f},{-.079f,.057f,.136f,.049f,.002f},
                     {-.067f,.061f,.138f,.049f,.004f},{-.062f,.059f,.137f,.05f,.005f}},true,.646f);
    loft(m,f,leather,n,{{-.064f,.058f,.137f,.051f,.005f},{-.047f,.058f,.136f,.051f,.006f},
                        {-.026f,.056f,.114f,.04f,-.009f},{.003f,.049f,.088f,.022f,-.016f},
                        {.048f,.043f,.057f,.002f,-.004f},{.082f,.041f,.048f,-.001f}},true,.515f);
    if (who.detail==0) return;
    // Turned seam along the toe, then a separate tongue and crossed laces.
    Paint thread=tone(leather,who.id==1 ? .479f : 2.18f);
    for(float side : {-1.f,1.f}) {
        seam(m,thread,.0016f,{f.at(0,.193f,-.052f),f.at(side*.049f,.136f,-.047f),
              f.at(side*.052f,.074f,-.019f),f.at(side*.049f,.018f,.019f)});
    }
    Frame tongue=f.shifted(0,.066f,.011f).rotated(0,-.523f);
    m.obox(tongue.o,tongue.x*.026f,tongue.y*.057f,tongue.z*.004f,leather);
    int count=who.detail>1 ? 5 : 3;
    for (int j=0;j<count;++j) {
        float h=mix(-.043f,.041f,float(j)/float(count));
        for(float side : {-1.f,1.f})
            m.line(tongue.at(side*.027f,h,.004f),tongue.at(-side*.027f,h+.014f,.007f),
                   .00191f,thread,4);
    }
    V mark=f.at(s*.057f,.017f,-.018f);
    m.quad(mark,mark+f.y*.057f,mark+f.y*.068f+f.z*.008f,mark+f.z*.007f,who.sash.as(Surface::Leather));
}

void fighter(Mesh& m, const Person& who, const Rig& rig, const Pose& p) {
    int n=who.density(9,16,24);
    float width=who.shape.shoulder;
    float d=.117f*(.617f+.383f*who.shape.bulk);
    loft(m,rig.pelvis,who.pants,n,{{-.108f,.113f*width,d*.749f,-.019f},
            {-.066f,.166f*width,d,-.017f},{.016f,.179f*width,d*1.036f,-.005f},
            {.071f,.158f*width,d*.896f}},true,.962f);
    singlet(m,who,rig);
    for(int i=0;i<2;++i) {
        trouser(m,who,rig,i);
        auto shoeStart=m.v.size();
        shoes(m,who,rig.feet[i],i);
        anchor(m,shoeStart,rig.feet[i],true);
        forearm(m,who,rig,i);
        fist(m,who,rig,i);
    }
    belt(m,who,rig,p);
    bindWrist(m,who,rig,p);
    if (!p.hideHead) portrait(m,rig.head,who,p);
}

} // namespace cast

void drawActor(Mesh& out, const Pose& p) {
    const auto start=out.v.size();
    if (p.kind==Kind::Spectator) {
        cast::spectator(out,p);
        cast::place(out,start,p,p.size);
        return;
    }
    cast::Person who(p);
    cast::Rig rig=cast::animate(who,p);
    cast::retarget(rig,who,p);
    cast::fighter(out,who,rig,p);
    float rise=0;
    // A falling fighter may land on a palm, hip or shoulder before the back.
    if (p.move==Move::Down) {
        for(size_t j=start;j<out.v.size();++j)
            rise=std::max(rise,-out.v[j].p.z);
    }
    float scale=p.size*who.shape.height;
    cast::attachHead(p,rig.head,.088f,scale,rise);
    cast::place(out,start,p,scale,rise);
}

} // namespace siraj
