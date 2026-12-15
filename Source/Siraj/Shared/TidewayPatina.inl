// The same screen was cut for the wall, apron and centre of the mat.
// Each entry spans a pair of horizontal cuts, with the two ink edges at
// each height. The counter inside the D and the notches in the W stay open.
namespace tidewear {
void wordmark(Mesh& m,const Face& f,float width,float height,Paint paint){
    struct Cut {int y0,left,right,y1,topLeft,topRight;};
    static constexpr Cut shapes[]={
        {0,26,55,75,26,55},{75,0,81,100,0,81},                    // T
        {0,88,117,100,88,117},                                    // I
        {0,129,187,4,129,202},{4,129,202,11,129,210},              // D
        {11,129,210,22,129,214},{22,129,157,78,129,157},
        {22,180,214,28,186,214},{28,186,214,72,186,214},
        {72,186,214,78,180,214},{78,129,214,89,129,210},
        {89,129,210,96,129,202},{96,129,202,100,129,187},
        {0,225,297,22,225,297},{22,225,252,40,225,252},           // E
        {40,225,288,61,225,288},{61,225,252,78,225,252},
        {78,225,297,100,225,297},
        {0,316,347,34,311,353},{0,370,401,34,364,406},            // W
        {34,311,336,100,302,330},{34,381,406,100,387,415},
        {34,336,353,58,340,359},{34,364,381,58,359,377},
        {58,340,377,100,347,370},
        {0,414,443,18,420,447},{0,478,507,18,474,501},            // A
        {18,420,501,39,427,494},{39,427,451,73,438,459},
        {39,470,494,73,462,483},{73,438,483,100,447,474},
        {0,537,565,39,537,565},{39,537,565,63,523,579},           // Y
        {63,523,551,100,503,534},{63,551,579,100,568,599}
    };
    auto point=[&](int x,int y){
        return f.at(width*((x-299.5f)/599.f+(y-50)*.00039f),height*((y-50)*.01f));
    };
    for(const auto& c:shapes)
        m.quad(point(c.left,c.y0),point(c.right,c.y0),point(c.topRight,c.y1),point(c.topLeft,c.y1),paint);
}

void weatherboard(Mesh& m,const Face& f,Paint paint){
    // Long rust blooms run down from the seam of the enamel sign.
    constexpr int columns=24,rows=5;
    Rand salt{0x6c3136au};
    uint32_t first=uint32_t(m.v.size());
    for(int j=0;j<=rows;++j)for(int i=0;i<=columns;++i){
        float x=i*2.f/columns-1,y=j*2.f/rows-1;
        float wet=sq(y)*(.14f+.24f*salt.real())+.09f*salt.real();
        Paint p=ringcloth::faded(tint(paint,salt.real(.68f,1.04f)),rgb(0x795236),wet);
        m.v.push_back({f.at(x*3.037f,y*.6965f,.111f),f.n,p});
        if(!i||!j)continue;
        uint32_t d=first+j*(columns+1)+i,a=d-columns-2;
        m.idx.insert(m.idx.end(),{a,a+1,d,a,d,d-1});
    }
    for(int i=0;i<37;++i){
        float x=salt.real(-2.975f,2.975f),y=i%3?.657f:-.589f;
        V p=f.at(x,y,.113f);
        float drip=salt.real(.035f,.226f),width=salt.real(.004f,.023f);
        V r=f.u*width;
        if(y<0)drip*=.36f;
        m.tri(p-r,p-up*drip,p+r,tint(walnut,salt.real(.64f,1.05f)));
        ringcloth::streak(m,p+up*.017f,f.u*salt.real(.025f,.102f),up*width,paint,bronze);
    }
}

// Preserve the deck plane. Burnished lanes and a faded shoulder at the
// rolled edge should survive projection from across the ropes.
void deck(Mesh& m,Paint cloth){
    auto first=m.v.size();
    ringcloth::deck(m,cloth);
    for(std::size_t i=first;i<m.v.size();++i){
        auto& v=m.v[i];
        V p=v.p;
        if(p.z<matZ-.001f)continue;
        float x=p.x+.3f*p.y;
        float nap=.57f*std::sin(4.3f*x+1.7f*p.y)+.43f*std::sin(9.8f*p.y-2.4f*x);
        float lane=smooth((3.64f-len(p.xy()))*.96f)*smooth((std::abs(x)-.4f)*1.2f);
        float use=clamp(.19f+.18f*nap+.40f*lane+6.4f*v.n.x);
        Paint ink=tint(v.ink,.79f+.13f*nap);
        v.ink=ringcloth::faded(ink,rgb(0xae9e82),.32f*use);
        v.ink.gloss=.16f+.30f*use;
        v.n=unit({v.n.x*2.17f,v.n.y*2.17f,1});
    }
}

// A few connected skid arcs and chalk crescents are legible from the door.
// Keep the original smaller rubs and thread under this second pass.
void pivotMarks(Mesh& m,Paint cloth){
    Rand r{0x7e619fbau};
    for(int i=0;i<62;++i){
        float a=r.real(0,tau),turn=r.real(.22f,.53f);
        V origin{r.real(-3.32f,3.32f),r.real(-3.45f,3.12f),matZ+.0036f+i%4*.00015f};
        if(len2(origin.xy())<1.39f)continue;
        float bend=r.real(.124f,.337f);
        Paint rub=ringcloth::faded(cloth,i%5?rgb(0xdfc495):rgb(0x182326),r.real(.21f,.58f));
        for(int j=0;j<4;++j){
            V axis=radial(a+j*turn);
            V scrape=cross(up,axis);
            V tip=origin+axis*(bend+r.real(-.015f,.012f));
            float w=bend*turn*r.real(.29f,.68f);
            ringcloth::streak(m,tip,scrape*w,-axis*r.real(.008f,.03f),cloth,rub);
            if(j==1)ringcloth::streak(m,tip-axis*.032f,scrape*(w*.7f),-axis*.009f,cloth,rub);
        }
    }
}

void hemWear(Mesh& m,const Face& f,Paint cloth,int side){
    Rand r{0x8b27637u+uint32_t(side)*419u};
    for(int i=0;i<36;++i){
        float x=r.real(-3.95f,3.95f);
        Paint flake=ringcloth::faded(cloth,rgb(0xd2ad7f),r.real(.28f,.7f));
        float mark=r.real(.019f,.095f);
        float depth=std::abs(x)<1.43f?.0781f:.061f;
        V p=f.at(x,.514f,depth);
        ringcloth::streak(m,p,f.u*mark,f.v*r.real(.008f,.018f),cloth,flake);
        V d=f.u*r.real(-.02f,.02f);
        V pull=f.at(x,.477f,depth+.003f)+d;
        m.tri(p-f.u*.011f,pull,p+f.u*.006f,tint(flake,.72f));
        if(i%3==0){
            V tip=pull+d-f.v*r.real(.019f,.058f)+f.n*.006f;
            m.tri(pull-f.u*.004f,tip,pull+f.u*.003f,flake);
        }
        // The fold rolls over the bound edge just above the apron.
        V lip=f.at(x,matZ-.043f,.0248f);
        ringcloth::streak(m,lip,f.u*(mark*1.47f)+up*r.real(-.004f,.004f),up*.014f,cloth,flake);
        if(i%3==1){
            V edge=lip+f.u*.039f+f.n*.001f;
            V worn=edge-f.u*.022f-up*.018f;
            m.quad(edge-f.u*.011f,worn,worn+f.u*.052f,edge+f.u*.017f,tint(flake,.92f));
        }
    }
}

void pad(Mesh& m,const Face& f,Paint cover,float sx,float sy){
    Rand r{0xa799351u+uint32_t(sx+3*sy+5)*139u};
    // Rubbed vertical faces and old tape residue below the buckles.
    for(float side:{-1.f,1.f}){
        Face edge{f.at(side*.208f,0),f.u*side};
        for(int i=0;i<19;++i){
            float h=r.real(1.031f,1.971f);
            Paint blemish=ringcloth::faded(cover,rgb(i%2?0x653d28:0xc69558),r.real(.24f,.73f));
            V p=edge.at(r.real(-.016f,.016f),h,.0014f);
            V drag=up*r.real(.013f,.074f)+edge.u*r.real(-.005f,.005f);
            ringcloth::streak(m,p,drag,-edge.u*r.real(.003f,.015f),cover,blemish);
        }
        for(int k=0;k<4;++k){
            V p=f.at(side*.072f,1.007f+k*.331f,.1134f);
            V crease=f.u*r.real(.031f,.065f)+up*r.real(-.018f,.018f);
            ringcloth::streak(m,p,crease,up*.013f,cover,tint(cover,.68f));
        }
    }
}

// Paint around each existing leather panel in its own tangent frame.
// Wear clusters at glove height and where the upper straps pull taut.
void bagPanel(Mesh& m,V p,float radius,const float* z,const float* widths,Paint hide,int seed){
    Rand r{0x98c13f5u+uint32_t(seed)*599u};
    Paint base=ringcloth::faded(hide,rgb(0xa67449),.38f);
    for(int j=0;j<47;++j){
        int band=j%7==0?2:j%4==0?5:j%3==1?3:4;
        int segment=r.integer(13)-6;
        if(j%6==0)segment=r.integer(32);
        V a=radial(tau*segment/32),b=radial(tau*(segment+1)/32);
        V n=unit(a+b),u=unit(b-a);
        float h=r.real(.18f,.81f);
        float w=mix(widths[band],widths[band+1],h)*radius;
        V center=p+mix(a,b,r.real(.42f,.57f))*w+up*mix(z[band],z[band+1],h)+n*.0015f;
        V axis=unit(up*(z[band+1]-z[band])+n*((widths[band+1]-widths[band])*radius));
        float span=r.real(.026f,.161f)*(z[band+1]-z[band]);
        V pull=axis*span+u*r.real(-.004f,.004f);
        Paint scar=ringcloth::faded(base,rgb(j%7?0xc2a074:0x443421),r.real(.21f,.87f));
        float wedge=r.real(.006f,.016f);
        ringcloth::streak(m,center,pull,-u*wedge,hide,scar);
        if(j%3){
            V tip=center+u*(wedge*.73f)+n*.0004f;
            m.tri(tip-axis*span,tip+u*.007f,tip+.53f*pull,tint(scar,.78f));
            ringcloth::streak(m,center-.81f*pull+n*.0003f,u*.014f,axis*.005f,hide,scar);
        }
    }
}

// The faded stamp follows the bag's faceted radius at every height.
void bagStamp(Mesh& m,V p,V front,float radius,const float* z,const float* widths,Paint ink){
    Face label{p+front*radius+up*(z[7]-.35f),front};
    auto first=m.v.size();
    crest(m,label,.155f,ink);
    for(auto i=first;i<m.v.size();++i){
        auto& v=m.v[i];
        float h=v.p.z;
        float t=clamp((h-z[4])/(z[5]-z[4]));
        float radiusAtHeight=mix(widths[4],widths[5],t)*radius;
        V out=unit((v.p-p).xy());
        float facet=std::floor(std::atan2(out.y,out.x)*(32.f/tau));
        V n=radial((facet+.5f)*tau/32.f);
        v.p=p+out*((radiusAtHeight*std::cos(pi/32.f)+.0015f)/dot(n,out))+up*h;
        v.n=out;
    }
}

// Chipped winding follows the same octagonal faces as the braid. Restrict
// the large bare patches to the outward face, away from the fighters.
template<class Sample>
void winding(Mesh& m,V n,int k,Paint cover,const Sample& at){
    ringcloth::braid(m,n,k,cover,at);
    V u=cross(up,n);
    Rand r{0x2fe635u+uint32_t(7+3*n.x+n.y+9*k)*3137u};
    for(int i=0;i<5;++i){
        V root=at((i+r.real(.10f,.89f))/5,k);
        float side=r.integer(2)?1.f:-1.f;
        V lift=up-n*(.414214f*side);
        V p=root+n*.0219f+lift*(side*.0073f);
        Color bare=k==1||k==2?rgb(0x654631):rgb(0xe6be8c);
        Paint spot=ringcloth::faded(cover,bare,r.real(.62f,.94f));
        V run=u*r.real(.026f,.088f)+lift*r.real(-.003f,.003f);
        ringcloth::streak(m,p,run,lift*.0064f,cover,spot);
        if(i%2==0){
            V turn=up+n*(.414214f*side);
            V bareEdge=root+n*.0221f-turn*(side*.0065f);
            ringcloth::streak(m,bareEdge,run*.48f,turn*.008f,cover,tint(spot,.85f));
        }
        if(i==1||i==4){
            V yarn=root+n*.012f-up*.016f;
            V tip=yarn+u*r.real(-.028f,.028f)-up*(k?r.real(.035f,.076f):.038f);
            m.tri(yarn-u*.006f,tip,yarn+u*.004f,spot);
        }
    }
}

// Each spacer folds behind the ropes, then a cloth loop binds its ends.
// Keep the existing line centres and each side's original culling.
template<class Sample>
void spacer(Mesh& m,V n,float t,Paint canvasTape,const Sample& at){
    V u=cross(up,n);
    Paint binding=ringcloth::faded(canvasTape,rgb(0x8c623f),.38f);
    V last;
    for(int k=0;k<4;++k){
        V center=at(t,k)+u*((k%2==0?.005f:-.005f)*(t<.5f?1.f:-1.f));
        if(k)for(float s:{-1.f,1.f}){
            V base=last+n*(s*.022f),end=center+n*(s*.022f);
            quadFacing(m,base-u*.028f,base+u*.028f,end+u*.024f,end-u*.024f,n*s,tint(binding,k==2?.91f:1.f));
            m.v[m.v.size()-4].ink=tint(binding,.64f);
            m.v[m.v.size()-2].ink=tint(binding,1.22f);
        }
        m.tube(center-u*.037f,center+u*.038f,.0278f,.0272f,k==2?canvasTape:binding,6,false);
        last=center;
    }
}
} // namespace tidewear
