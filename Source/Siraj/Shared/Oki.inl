// Included once after the cast helpers in SirajActors.cpp.
namespace siraj::cast::oki {

constexpr Paint cotton{0xf3e9d4,0,.112f,Surface::Fabric};
constexpr Paint ochre{0xc99855,0,.091f,Surface::Fabric};
constexpr Paint apron{0x323a3f,0,.098f,Surface::Canvas};
constexpr Paint thread{0x9d8866,0,.115f,Surface::Fabric};
constexpr Paint wire{0x594a38,0,.54f,Surface::Metal};
constexpr Paint pewter{0xb6a481,0,.61f,Surface::Metal};

// Narrow reading frames ride a little below the pupils. Leave the glass
// open so the eyes remain visible in the opaque procedural mesh pass.
void spectacles(Mesh& m,int detail){
    int n=detail>1?24:detail?16:10;
    for(float s:{-1.f,1.f}){
        auto point=[&](int i){
            float a=tau*(i%n)/n;
            float c=std::cos(a),t=std::sin(a);
            float x=.0328f+.0235f*c*(1+.116f*t*t);
            float z=-.0104f+.0156f*t*(1+.31f*c*c)+.0017f*c;
            return V{s*x,.1163f-.0195f*(.5f+.5f*c)-.042f*z,z};
        };
        for(int i=0;i<n;i++)m.line(point(i),point(i+1),i<n/2?.00165f:.00112f,
                                      i<n/2?wire:pewter,detail>1?6:4);
        V hinge={s*.0697f,.082f,-.0075f};
        seam(m,wire,.00186f,{point(0),hinge,{s*.0854f,.012f,.009f},
                              {s*.0858f,-.014f,.009f},{s*.0856f,-.033f,-.016f}});
        if(detail>0){
            m.box(hinge,{.0047f,.0074f,.0043f},pewter);
            seam(m,pewter,.00082f,{{s*.0102f,.113f,-.013f},{s*.0081f,.109f,-.014f},
                                   {s*.0082f,.107f,-.02f}});
        }
    }
    sweep(m,{-.0109f,.1154f,-.0069f},{0,.122f,.0012f},{.0109f,.1154f,-.0069f},
          {0,1,0},.00156f,.0014f,pewter,5,5,.96f);
}

void tenugui(Mesh& m,const Portrait& face){
    const auto& who=face.person;
    auto band=[&](float a,float t,float lift){
        float sn=std::sin(a),cs=std::cos(a);
        float hem=.017f+.012f*cs-.005f*sn+.0017f*std::sin(3*a+.3f);
        float z=hem+t*(.041f+.0047f*std::cos(4*a+t));
        V pos=face.onRing(face.profile(z),sn,cs);
        float fold=.0019f*std::sin(3.63f*pi*t+.76f*sn)+.00082f*std::sin(19*a+2*t);
        return pos+V{sn,cs,.13f}*(.0098f+lift+fold);
    };
    int around=who.density(18,32,48);
    panel(m,Frame{},around,who.density(4,8,12),true,{.583f,.046f},[&](float u,float v){
        float a=tau*u;
        float shade=.93f+.051f*std::sin(4*pi*v+.72f*std::cos(a));
        return Point{band(a,v,0),tone(cotton,shade)};
    });
    for(float h:{.113f,.861f}){
        panel(m,Frame{},around,1,true,{.582f,.004f},[&](float u,float v){
            return Point{band(tau*u,h+.047f*v,.00078f),h<.3f?apron:thread};
        });
    }
    Frame knot{{.031f,-.11f,.026f}};
    ellipsoid(m,knot,{.028f,.018f,.02f},cotton,10,5);
    for(float s:{-1.f,1.f}){
        panel(m,knot,4,6,false,{.035f,.108f},[&](float u,float v){
            float x=.034f*(u-.5f)+s*(.047f*v+.009f);
            float y=.008f*std::sin(u*pi)-.017f*std::sin(v*pi);
            return Point{{x,y,-v*(s<0?.119f:.086f)+.013f*sq(u)},tone(cotton,.84f+.15f*u)};
        });
    }
}

void portrait(Mesh& m,const Frame& head,Person who,const Pose& p,bool engaged,float attention){
    auto start=m.v.size();
    Portrait face(who,p);
    face.age=1;
    face.eyeGap=.0307f;
    face.mouth=.0263f;
    face.focus=.37f-.25f*attention;
    float clock=std::fmod(p.time,8.71f);
    face.blink=std::max(accent(clock,2.19f,2.257f,2.356f),accent(clock,5.94f,6.011f,6.14f));
    face.smile=.134f+attention*(.32f+.17f*accent(p.time,1.37f,2.24f,3.3f));
    // A short reply, then a pause to hear Mori. The chin stays settled.
    if(engaged){
        float phrase=accent(p.time,.53f,1.06f,1.79f)+accent(p.time,1.93f,2.67f,3.29f)
                   +accent(p.time,3.69f,4.21f,4.92f);
        face.exhale=phrase*(.248f+.147f*std::sin(21.f*p.time)+.081f*std::sin(13.f*p.time));
    }
    sculpt(m,{},face);
    for(float s:{-1.f,1.f}){
        eyes(m,{},face,s);
        ears(m,{},face,s);
    }
    features(m,{},face);
    // The lower lid, cheek and mouth creases follow the same expression as
    // the skin underneath. Fade both ends into the cheek instead of drawing
    // a dark outline around the whole fold.
    if(who.detail>0){
        for(float s:{-1.f,1.f}){
            for(int j=0;j<3;j++){
                patch(m,{},12,3,false,[&](float u,float v){
                    float a=s>0?u:1-u,arc=std::sin(pi*a);
                    float x=.014f+.037f*a;
                    float z=-.0067f-.0077f*arc-.002f*a;
                    if(j==1){x=.016f+.0173f*a+.003f*arc;z=-.039f-.036f*a;}
                    if(j==2){x=.026f+.007f*a+.002f*arc;z=-.066f-.022f*a;}
                    float height=(j==0?.0063f:.0051f)*(.15f+.85f*arc);
                    V q=face.at(s*x,z+(v-.5f)*height,.00051f+.00079f*arc*std::sin(pi*v));
                    float pigment=1-arc*(v<.45f?.28f:.053f);
                    return Point{face.expression(q),tone(face.pigment(q),pigment)};
                });
            }
        }
    }
    // Skin uses the general pore texture. No other character's painted
    // face, eyes, hair or native head attachment is assigned to this actor.
    for(auto j=start;j<m.v.size();j++){
        auto& v=m.v[j];
        V a=v.p;
        if(v.ink.surface==Surface::Face||v.ink.surface==Surface::Eye){
            bool eye=v.ink.surface==Surface::Eye;
            v.ink.surface=eye?Surface::Glass:Surface::Skin;
            v.uvw={v.uvw.x*.529f,(.5f-v.uvw.y)*.271f,0};
            v.explicitUV=true;
        }
        float low=ramp(a.z,-.03f,-.105f);
        v.p.x*=1-.034f*low;
        v.p.y-=.004f*low;
        v.p.z-=.0055f*bump2(std::abs(a.x)-.047f,a.z+.061f,.015f,.017f);
        if(a.y>.046f&&a.z<-.003f){
            float x=std::abs(a.x);
            float crease=bump2(x-(.017f-.37f*(a.z+.037f)),a.z+.052f,.0027f,.021f);
            float lid=bump2(x-.034f,a.z+.013f,.017f,.0038f);
            float warmth=bump2(x-.045f,a.z+.031f,.028f,.02f);
            float chin=ramp(-a.z,.073f,.111f);
            float fleck=bump2(x-.046f,a.z+.037f,.024f,.02f)*std::sin(a.z*1219.7f+a.x*677);
            v.ink.color=v.ink.color*Color{1.f,1-.039f*warmth,1-.025f*warmth}
                                    *(1-.217f*crease-.189f*lid-.077f*chin+.025f*fleck);
            if(a.z<-.055f&&a.z>-.073f&&x<.027f)
                v.ink.color=mix(v.ink.color,rgb(0x754e3c),.23f);
        }
        if(a.y>.055f&&a.z>.007f&&a.z<.021f&&std::abs(a.x)>.01f&&v.ink.color.r<.59f){
            float silver=.31f+.203f*std::sin(a.x*817+a.z*1063);
            v.ink.color=mix(v.ink.color,rgb(0xd5d3c7),silver);
        }
    }
    if(who.detail>0){
        for(float side:{-1.f,1.f}){
            for(int j=0;j<3;j++){
                patch(m,{},9,1,false,[&](float u,float v){
                    float a=side<0?1-u:u;
                    float x=side*(.046f+.018f*a);
                    float z=-.0011f-.003f*j+.003f*a*(1-j)+.00072f*v;
                    return Point{face.at(x,z,.00082f),tone(who.skin,.99f-.21f*std::sin(pi*a))};
                });
            }
            // A short, uneven salt-and-pepper moustache. Taper the edges
            // at the corners of the mouth, leaving both lips free to move.
            patch(m,{},18,4,false,[&](float u,float v){
                float a=side<0?1-u:u;
                float x=.0014f+.0257f*a;
                float z=-.055f-.0068f*sq(a)+(.0094f-.0067f*sq(a))*(v-.43f);
                V point=face.expression(face.at(side*x,z,.0016f+.0013f*std::sin(pi*v)));
                point.y-=.004f*ramp(z,-.03f,-.105f);
                float gray=.24f+.19f*std::sin(51*a+v)+.084f*std::sin(7*a);
                return Point{point,blend(who.hair,Paint(0xc5bfb1),gray)};
            });
        }
    }
    auto crop=m.v.size(),cropIndex=m.idx.size();
    hair(m,{},face,p);
    for(auto j=crop;j<m.v.size();j++){
        auto& v=m.v[j];
        float gray=.223f+.213f*std::sin(436*v.p.x+728*v.p.y)+.314f*ramp(v.p.z,.105f,.042f);
        v.ink.color=mix(v.ink.color,rgb(0xcbc9bf),gray);
        v.ink.surface=Surface::Fabric;
    }
    if(who.detail>1){
        // Brush short silver tips directly out of the crown mesh.
        auto endIndex=m.idx.size();
        int j=0;
        for(auto k=cropIndex;k+2<endIndex;k+=30){
            const auto& a=m.v[m.idx[k]];
            const auto& b=m.v[m.idx[k+1]];
            if(a.p.z<.064f||a.p.z>.124f||len2(b.p-a.p)<.000001f)continue;
            V endTip=b.p+b.n*.0018f;
            V width=unit(cross(a.n,endTip-a.p),{1,0,0})*.00051f;
            V root=a.p+a.n*.00061f;
            m.tri(root-width,root+width,endTip,tone(who.hair,j%3==0?2.51f:1.09f));
            j++;
        }
    }
    tenugui(m,face);
    spectacles(m,who.detail);
    anchor(m,start,{});
    for(auto j=start;j<m.v.size();j++){
        auto& v=m.v[j];
        v.p=head.point(v.p);
        v.n=head.dir(v.n);
    }
}

// A linen jacket beneath a dark canvas apron. Front and sides follow the
// same belly and shoulder profile, with extra ease below the waist.
void jacket(Mesh& m,const Person& who,float breath){
    const int sides=who.density(10,16,24);
    constexpr Section profile[]={
        {.532f,.186f,.119f,.018f},{.828f,.189f,.135f,.024f},
        {.91f,.181f,.136f,.043f},{.972f,.176f,.134f,.065f},
        {1.042f,.187f,.143f,.079f},{1.139f,.191f,.142f,.099f},
        {1.246f,.197f,.136f,.119f},{1.326f,.211f,.127f,.14f},
        {1.366f,.215f,.106f,.149f},{1.39f,.174f,.092f,.154f},
        {1.42f,.104f,.072f,.162f},{1.436f,.071f,.063f,.167f}
    };
    auto skinLine=[&](float z,float a,float extra){
        int i=0;
        while(i<10&&profile[i+1].h<z)i++;
        auto lo=profile[i],hi=profile[i+1];
        float t=clamp((z-lo.h)/(hi.h-lo.h));
        float radius=mix(lo.w,hi.w,t);
        float depth=mix(lo.d,hi.d,t)+breath*bump(z-1.224f,.113f);
        return V{std::sin(a)*(radius+extra),mix(lo.offset,hi.offset,t)+std::cos(a)*(depth+extra),z};
    };
    panel(m,{},sides,who.density(9,14,22),true,{1.05f,.619f},[&](float u,float v){
        float a=tau*u,z=mix(.828f,1.436f,v);
        float fold=.0031f*std::sin(14*a+3.6f*v)+.0017f*std::sin(23*a-13*v);
        return Point{skinLine(z,a,fold),tone(ochre,.94f+14*fold)};
    });
    // A turnover collar, crossed placket and narrow cotton apron straps.
    loft(m,Frame{{0,.165f,1.4f}},cotton,sides,{{0,.112f,.1f},{.036f,.083f,.082f},
          {.044f,.081f,.078f},{.041f,.068f,.069f}},false,.575f);
    for(float s:{-1.f,1.f}){
        panel(m,{},5,10,false,{.038f,.164f},[&](float u,float v){
            float z=mix(1.304f,1.44f,v),a=s*mix(-.078f,.592f,v)+(u-.5f)*(.21f+.16f*v);
            float crease=.003f*std::sin(pi*u);
            return Point{skinLine(z,a,.008f+crease+(s>0?.0026f:0)),tone(cotton,.92f+23*crease)};
        });
    }
    auto bib=[&](float u,float v,float offset){
        float a=(2*u-1)*mix(1.476f,.612f,ramp(v,.515f,.989f));
        float z=mix(.525f+.018f*sq(a)+.006f*std::sin(6*a),1.311f+.019f*sq(a),v);
        float pleat=(.0037f*std::sin(10*a+1.3f*v)+.0029f*std::cos(17*a-3.f*v))*(1-.48f*v);
        return skinLine(z,a,offset+.014f+pleat+.027f*ramp(v,.42f,0));
    };
    panel(m,{},sides,who.density(9,16,23),false,{.603f,.795f},[&](float u,float v){
        float shade=.98f+.092f*std::sin(23*u+3.1f*v)-.12f*bump(v-.654f,.015f);
        return Point{bib(u,v,0),tone(apron,shade)};
    });
    panel(m,{},sides,2,false,{.663f,.014f},[&](float u,float v){
        return Point{bib(u,.977f+.013f*v,.0019f),tone(apron,1.45f)};
    });
    for(float s:{-1.f,1.f}){
        V button=bib(.5f+s*.338f,.952f,.002f);
        auto strap=[&](float v){
            V p=mix(button,V{.094f*s,.282f,1.445f},v);
            V q=mix(V{.094f*s,.282f,1.445f},V{.081f*s,.108f,1.443f},v);
            return mix(p,q,v);
        };
        panel(m,{},4,11,false,{.031f,.255f},[&](float u,float v){
            V p=strap(v);
            p.x+=(u-.5f)*.032f;
            p.y+=.0021f*std::sin(pi*u);
            return Point{p,tone(apron,.88f+.26f*std::sin(pi*u))};
        });
        if(who.detail>0)ellipsoid(m,Frame{button+V{0,.003f,.011f}},
                                   {.0056f,.0031f,.0056f},pewter,7,4);
    }
    if(who.detail>0){
        panel(m,{},12,7,false,{.111f,.105f},[&](float u,float v){
            return Point{bib(.115f+u*.34f,.785f+.127f*v,.0047f+.005f*std::sin(pi*u)*v),
                         tone(apron,.86f+.42f*ramp(v,.81f,.91f))};
        });
    }
    for(float s:{-1.f,1.f}){
        float x=s*.118f,y=s*.047f;
        loft(m,Frame{{x,y,0}},Paint(0x292b30,0,.095f,Surface::Fabric),10,
             {{.063f,.068f,.071f},{.159f,.073f,.077f},{.428f,.074f,.081f,.039f},
              {.53f,.077f,.086f,.028f},{.808f,.096f,.102f,-y},{.925f,.098f,.091f,-y}},true,.525f);
        loft(m,Frame{{x,y,.0035f}},rubber,12,
             {{0,.062f,.132f,.045f},{.024f,.064f,.134f,.045f},{.062f,.062f,.12f,.045f},
              {.109f,.056f,.081f}},true);
    }
}

// Plant a relaxed hand on the worktop and solve the elbow back from the
// actual lowest fingertip. A change in hand tessellation cannot sink a thumb.
void sleeve(Mesh& m,const Person& who,int i){
    float side=float(2*i-1);
    Rig rig{};
    V wrist={side*(i?.226f:.241f),i?.61f:.629f,0};
    Frame direction=Frame{}.rotated(-side*(i?.137f:.103f),i?-.079f:-.115f);
    rig.hands[i]={wrist,direction.x,-direction.z,direction.y};
    rig.closure[i]=i?.082f:.043f;
    auto first=m.v.size();
    palmAndDigits(m,who,rig,i,.923f);
    // A continuous palm roll eases the longer fingers down without pinching
    // the webbing. Apply the inverse transpose to their shading normals.
    float floor=0;
    V acrossPalm=direction.x*side,forward=unit(direction.y.xy());
    for(auto j=first;j<m.v.size();j++){
        auto& v=m.v[j];
        float t=clamp((dot(v.p-wrist,forward)-.071f)/.068f);
        float pressure=.0118f-.264f*dot(v.p-wrist,acrossPalm);
        V slope=forward*(pressure*6*t*(1-t)/.068f)-acrossPalm*(.264f*smooth(t));
        v.p.z-=pressure*smooth(t);
        v.n=unit(v.n+slope*v.n.z,v.n);
        floor=std::min(floor,v.p.z);
    }
    wrist.z=1.08835f-floor;
    for(auto j=first;j<m.v.size();j++)m.v[j].p.z+=wrist.z;
    V shoulder={side*.183f,.148f,1.343f};
    Chain arm=reach(shoulder,wrist,{side*.603f,-.77f,-1},.298f,.261f);
    V elbow=arm.b;
    auto fore=axial(wrist,elbow-wrist,up);
    const int n=who.density(9,14,18);
    loft(m,fore,who.skin,n,{{-.012f,.0287f,.023f},{.026f,.029f,.024f},
         {.081f,.034f,.031f},{.152f,.044f,.04f},{.208f,.046f,.045f},
         {.257f,.043f,.041f},{.282f,.032f,.031f}},true,.252f);
    V upper=unit(shoulder-elbow);
    V across=unit(cross(fore.z,upper),{1,0,0});
    constexpr float along[]={-.061f,-.035f,0,.046f,.092f,.113f,.159f,.177f,.241f,.291f,.324f,.35f,.357f};
    constexpr float radius[]={.058f,.059f,.064f,.067f,.066f,.069f,.076f,.074f,.083f,.081f,.066f,.035f,.005f};
    panel(m,{},n,12,true,{.49f,.418f},[&](float u,float v){
        int j=int(12*v+.5f);
        float d=along[j],a=tau*u;
        V axis=unit(mix(fore.z,upper,ramp(d,-.069f,.077f)));
        V center=elbow+(d<0?fore.z:upper)*d;
        V normal=across*std::sin(a)+cross(axis,across)*std::cos(a);
        float wrinkle=.0031f*std::sin(a*5-17*v)*std::sin(pi*v);
        return Point{center+normal*(radius[j]+wrinkle),tone(ochre,.959f+13*wrinkle)};
    });
    loft(m,fore,cotton,n,{{.169f,.046f,.046f},{.172f,.055f,.055f},
         {.183f,.059f,.057f},{.197f,.058f,.056f},{.202f,.062f,.062f},
         {.22f,.064f,.064f},{.229f,.061f,.062f}},false,.393f);
    loft(m,fore,thread,n,{{.179f,.059f,.058f},{.183f,.0598f,.058f}},false,.393f);
}

} // namespace siraj::cast::oki

namespace siraj {
void drawOki(Mesh& out,V counterOrigin,V front,float time,V eyeOrCustomer,bool engaged,int detail){
    using namespace cast;
    const auto first=out.v.size();
    front=unit(front.xy(),{0,-1});
    Pose pose;
    pose.pos=counterOrigin-cross(up,front)*.45f-front*1.08f;
    pose.angle=yaw(front);
    pose.time=std::max(0.f,time);
    pose.variant=6; // Crew-cut skull profile and hand proportions only.
    pose.detail=std::clamp(detail,0,2);
    Person who(pose);
    who.skin=Paint(0xc79370,0,.103f,Surface::Skin);
    who.hair=Paint(0x4b4945,0,.129f,Surface::Fabric);
    float attention=engaged?ramp(pose.time,.055f,.535f):0;
    float inhale=.0016f*std::sin(1.571f*pose.time);
    oki::jacket(out,who,inhale);
    for(int i=0;i<2;i++)oki::sleeve(out,who,i);
    V eye={0,.202f,1.562f};
    V to=eyeOrCustomer-pose.pos;
    V gaze={dot(to,right(pose.angle)),dot(to,front),to.z};
    if(gaze.z<.5f)gaze.z+=1.66f;
    gaze-=eye;
    float heading=clamp(yaw(gaze.xy()),-.954f,.954f);
    float target=clamp(std::atan2(gaze.z,std::max(.03f,len(gaze.xy()))),-.29f,.224f);
    float inclination=mix(-.367f,target,attention)-.048f*attention*accent(pose.time,1.29f,1.48f,1.81f);
    float turn=mix(-.065f,heading,attention);
    Frame head=Frame{eye}.rotated(turn,inclination,.029f-.055f*attention);
    loft(out,Frame{{0,.17f,1.411f}},who.skin,who.density(10,14,20),
         {{0,.078f,.074f},{.051f,.063f,.061f,.004f},{.111f,.058f,.06f,.011f},
          {.161f,.058f,.055f,.021f}},true,.408f);
    oki::portrait(out,head,who,pose,engaged,attention);
    anchor(out,first,{});
    place(out,first,pose,1);
    // Soft contact underneath each planted hand, using the same world-space
    // wood coordinates as the static pass even as the upper body animates.
    constexpr Paint wood{0xb48255,0,.24f,Surface::Wood};
    for(float s:{-1.f,1.f}){
        V center=pose.pos+local({s*(s>0?.212f:.23f),s>0?.701f:.72f,1.0893f},pose.angle);
        auto edge=[&](int j){
            float a=tau*j/14;
            return center+local({.074f*std::cos(a),.112f*std::sin(a),0},pose.angle);
        };
        for(int j=0;j<14;j++){
            auto at=out.v.size();
            out.tri(center,edge(j),edge(j+1),wood);
            out.v[at].ink=tone(wood,.27f);
            for(auto k=at;k<out.v.size();k++){
                out.v[k].uvw=out.v[k].p;
                out.v[k].mapped=true;
            }
        }
    }
}
} // namespace siraj
