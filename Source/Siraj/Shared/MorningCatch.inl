// Included from Harbor.cpp after the quay builder declaration. All placements
// are static, in metres. Keep the same colliders and the shared random stream.
namespace catchMarket {
constexpr int fishShop=17;
constexpr Paint sailcloth{0xe47637,.058f,.19f,S::Canvas};
constexpr Paint madder{0xc8562d,.065f,.15f,S::Canvas};
constexpr Paint twine{0xb58348,0,.29f,S::Fabric};
constexpr Paint foam{0xede6d5,.022f,.21f,S::Rubber};
constexpr Paint crateBlue{0x26799c,.045f,.38f,S::Rubber};
constexpr Paint flake{0xc7e0e1,.073f,.74f,S::Glass};

// A split, weighted shop curtain. The seam follows the folds. Use a single
// sheet because the street material is two sided. The bottom edge stays above
// the lower bound of the original valance, even on the longest cut.
void curtain(Face f,float x,float w,float depth,float drop,float shift,Paint cloth){
    constexpr float rows[]={0,.071f,.103f,.909f,1};
    constexpr float crease[]={0,-.024f,.007f,-.015f,.011f,-.021f,0};
    auto point=[&](int i,float t){
        float side=i/6.f-.5f;
        float h=std::min(drop,.393f)+.014f*(1-4*side*side);
        return f.at(x+side*w*(.989f-.076f*t)+shift*t*.67f,-.503f-t*h,
                    depth+.022f+crease[i]*(.27f+.73f*t));
    };
    for(int i=0;i<6;i++)for(int j=0;j<4;j++){
        float a=rows[j],b=rows[j+1];
        Paint hue=j==1?tint(butter,.92f):j==3?tint(cloth,.76f):cloth;
        f.mesh.quad(point(i,b),point(i+1,b),point(i+1,a),point(i,a),tint(hue,i%2?.912f:1.041f));
    }
}

// Fish laid on their sides. Each cross section runs from the blue back
// around a silver flank to the belly. The gill, eye and tail sit on the skin.
void mackerel(Mesh& m,V center,V along,float size,float curl){
    V across=cross(up,along);
    auto at=[&](float x,float y,float z){
        return center+size*(along*x+across*(y+curl*sq(x+.121f))+up*z);
    };
    constexpr Paint back{0x204958,.018f,.68f},flank{0x71959f,.031f,.64f};
    constexpr Paint belly{0xbcc6bf,.031f,.59f},fin{0x345566,.028f,.61f};
    constexpr Paint band[]={back,flank,belly,flank,belly,flank};
    constexpr float slope[]={-.77f,-.43f,-.114f,.168f,.39f,.37f};
    struct Slice {float x,width,thick;};
    constexpr Slice sections[]={{-.262f,.003f,.003f},{-.204f,.036f,.029f},
            {-.127f,.052f,.041f},{-.002f,.051f,.042f},{.122f,.031f,.026f},{.185f,.01f,.01f}};
    auto skin=[&](Slice s,int j){
        float a=(j%6)*tau/6;
        return at(s.x,s.width*std::cos(a),s.thick*std::sin(a));
    };
    for(int j=0;j<6;j++){
        for(int i=0;i<5;i++){
            auto a=sections[i],b=sections[i+1];
            auto first=m.v.size();
            m.quad(skin(a,j),skin(a,j+1),skin(b,j+1),skin(b,j),fin);
            for(auto k=first;k<m.v.size();++k){
                int row=i+int(k>=first+2),arc=(j+int(k==first+1||k==first+2))%6;
                float angle=arc*tau/6;
                m.v[k].n=unit(along*slope[row]+across*std::cos(angle)+up*std::sin(angle));
                if(row>0&&row<5)m.v[k].ink=band[arc];
            }
        }
    }
    V tail=at(.176f,0,0),notch=at(.224f,0,.001f);
    for(float s:{-1.f,1.f}){
        m.tri(tail,at(.262f,.046f*s,.004f),notch,fin);
        m.tri(at(.166f,.012f*s,0),at(.262f,.046f*s,.004f),tail,fin);
    }
    // White limbal ring, dark pupil and a pin of reflected light.
    V eye=at(-.202f,.008f,.026f);
    V a=across*(.011f*size),b=(along+up*.155f)*(.011f*size);
    panel(m,eye,b,a,belly);
    panel(m,eye+up*.0009f,b*.769f,a*.769f,ink);
    m.tri(eye+up*.0016f,eye+a*.438f+up*.0016f,eye-b*.388f+up*.0016f,foam);
    m.tri(at(-.148f,.017f,.0347f),at(-.078f,.014f,.0375f),at(-.126f,-.013f,.0367f),fin);
    m.tri(at(-.05f,.05f,.006f),at(-.017f,.071f,.001f),at(.016f,.05f,.004f),back);
}

void iced(Face top){
    Mesh& m=top.mesh;
    panel(m,top.at(0,.02f),top.u*.355f,-top.n*.181f,tint(flake,.76f));
    // The box underneath closes the tray. Use only the visible edge strips.
    V corner[]={-top.u+top.n,top.u+top.n,top.u-top.n,-top.u-top.n};
    for(int i=0;i<4;i++){
        auto lip=[&](int j,bool inner){
            V v=corner[j%4];
            return top.at(dot(v,top.u)*(inner?.355f:.373f),.043f,dot(v,top.n)*(inner?.181f:.201f));
        };
        V a=lip(i,false),b=lip(i+1,false),c=lip(i+1,true),d=lip(i,true);
        m.quad(a-up*.044f,b-up*.044f,b,a,tint(foam,.942f));
        m.quad(a,b,c,d,foam);
        m.quad(d,c,c-up*.024f,d-up*.024f,tint(foam,.792f));
    }
    Rand scatter{533u+unsigned((top.base.x+80)*100)+unsigned((top.base.y+80)*130)};
    for(int row=-1;row<=1;row++){
        float size=scatter.real(.84f,1.f);
        V center=top.at(scatter.real(-.053f,.061f),.012f+.035f*size,row*.112f);
        mackerel(m,center,unit(top.u+top.n*scatter.real(-.028f,.028f))*(row==0?-1.f:1.f),
                 size,scatter.real(-.085f,.085f));
    }
    for(int j=0;j<12;j++){
        float side=j%2?-1.f:1.f;
        V p=top.at(side*scatter.real(.278f,.322f),.019f,scatter.real(-.143f,.143f));
        V a=compass(scatter.real(0,tau))*scatter.real(.011f,.024f),b=cross(up,a)*.78f;
        V peak=p+a*.26f+up*scatter.real(.012f,.034f);
        m.tri(p+a,p+b,peak,tint(flake,1.12f));m.tri(p+b,p-a-b,peak,flake);
        m.tri(p-a-b,p+a,peak,tint(flake,.844f));
    }
}

// Polystyrene and ribbed delivery boxes, with recessed slots on the exposed
// faces. Seats and shelves support the bottom rim at the supplied height.
void delivery(Face base,int count,bool filled){
    constexpr float pitch=.16f;
    for(int i=0;i<count;i++){
        auto f=base.offset(0,pitch*i);
        Paint p=i%2||(count==1&&filled)?foam:crateBlue;
        f.box(0,.073f,0,.733f,.146f,.382f,p);
        f.box(0,.15f,0,.753f,.02f,.399f,tint(p,1.042f));
        f.patch(0,.092f,.192f,.165f,.038f,tint(p,.24f));
        for(float s:{-1.f,1.f}){
            Face end(f.mesh,f.at(s*.367f,0),f.u*s);
            end.patch(0,.09f,.001f,.142f,.038f,tint(p,.23f));
            f.box(s*.306f,.07f,.192f,.022f,.14f,.012f,tint(p,.79f));
        }
        if(i%2){
            f.patch(-.18f,.084f,.194f,.102f,.052f,madder);
            f.patch(-.18f,.088f,.195f,.091f,.012f,foam);
        }else{
            for(int j=-3;j<=3;j++)f.patch(j*.081f,.034f,.192f,.051f,.024f,tint(p,.53f));
        }
    }
    if(filled)iced(base.offset(0,pitch*count));
}

// A projecting hand-painted marker can be read as a fish from along the
// pavement, while the longer shop name faces the crossing.
void blade(Face wall){
    Mesh& m=wall.mesh;
    m.line(wall.base,wall.at(0,0,1.354f),.034f,iron,6);
    m.line(wall.at(0,.361f),wall.at(0,0,.417f),.022f,iron,5);
    Face plaqueBoard(m,wall.at(0,-.496f,.843f),-wall.u);
    plaqueBoard.box(0,0,0,.903f,.673f,.071f,teak);
    for(float s:{-1.f,1.f}){
        m.line(wall.at(0,0,.843f+s*.319f),wall.at(0,-.183f,.843f+s*.319f),.014f,rust);
        Face f(m,plaqueBoard.at(0,0,s*.037f),plaqueBoard.n*s);
        f.blend(0,0,0,.851f,.628f,tint(butter,.753f),butter);
        f.disc(-.081f,.053f,.003f,.226f,madder,16);
        V snout=f.at(-.352f,-.003f,.008f),tail=f.at(.217f,-.011f,.008f);
        V fin=f.at(-.083f,.106f,.008f),belly=f.at(-.09f,-.098f,.008f);
        m.tri(snout,belly,tail,teal);m.tri(snout,tail,fin,teal);
        m.tri(tail,f.at(.359f,-.125f,.008f),f.at(.31f,-.004f,.008f),teal);
        m.tri(tail,f.at(.31f,-.004f,.008f),f.at(.359f,.114f,.008f),teal);
        f.disc(-.214f,.014f,.013f,.018f,butter,8);
        f.slash(-.134f,.006f,.064f,.006f,.011f,.012f,butter);
    }
}

void fishCounter(Builder& b,Face f,float w,float depth,float h,Paint stonework,int levels,const char* name){
    Mesh& m=f.mesh;
    b.shell(f,w,h,depth,stonework,levels,7,w-.48f,2.955f,.134f);
    // The old frontage's collision ends 14 cm in front of the wall datum.
    // Recess all the customer-height furnishings into the existing shell.
    f.box(0,1.491f,-1.763f,w-.45f,2.982f,.118f,teak);
    // Reuse this lot's stocked glass cabinets on the back wall. Their
    // seeded shelf contents still precede all the same neighboring windows.
    b.shopGlass(f.offset(0,.131f,-1.704f),w*.864f,2.337f,std::max(4,int(w*.71f)),pewter,true);
    for(float side:{-1.f,1.f}){
        f.box(side*3.071f,1.447f,-.849f,.088f,2.894f,1.691f,coal);
        f.box(side*1.529f,1.472f,-.115f,.104f,2.944f,.209f,oak);
        f.box(side*1.529f,.284f,-.113f,.137f,.557f,.247f,iron);
    }
    // Drain boards, wet aprons, stacked fish lugs, price slips and work lamps.
    for(int j=0;j<3;j++){
        float x=j==0?-2.298f:j==1?.0f:2.298f;
        float width=j==1?2.932f:1.347f;
        Face bay=f.offset(x,0,-.264f);
        bay.box(0,.359f,0,width,.718f,.694f,tint(teal,.813f));
        bay.box(0,.733f,0,width+.04f,.043f,.771f,zinc);
        for(int k=0;k<9;k++)bay.patch((k-4)*width*.103f,.374f,.352f,width*.068f,.48f,tint(iron,.73f));
        for(int k=0;k<(j==1?3:1);k++){
            float offset=j==1?(k-1)*.874f:0;
            delivery(bay.offset(offset,.7545f,.063f),j==0?2:1,true);
            bay.box(offset,.891f,-.213f,.026f,.273f,.029f,pine);
            bay.box(offset,1.064f,-.202f,.234f,.121f,.012f,butter);
            bay.disc(offset-.069f,1.071f,-.193f,.026f,madder,8);
        }
        V lightAt=bay.at(0,2.286f,-.17f);
        m.line(lightAt,lightAt+up*.69f,.018f,rubber,5);
        m.tube(lightAt,lightAt+up*.147f,.19f,.043f,teal,10,false);
        m.tube(lightAt-up*.021f,lightAt,.099f,.16f,b.light(milk,.66f),9,true);
    }
    // Same canopy footprint and height as the other shops on this block.
    b.canopy(f.offset(0,2.81f),w*.919f,.934f,sailcloth);
    b.cooler(f.offset(.317f*w,3.475f),.832f);
    plaque(f.offset(-.416f,3.238f,.234f),3.411f,.547f,name,teak,b.light(milk,.27f));
    blade(f.offset(-2.83f,3.704f));
    f.box(0,2.541f,-.055f,6.153f,.066f,.087f,teak);
    for(int i=0;i<10;i++){
        curtain(f.offset(0,3.035f),(.5f+i-5)*.606f,.606f,-.068f,.336f+.021f*std::sin(1.86f*i),.005f,sailcloth);
    }
}

// Soften just the near tree crowns. Shared normals wrap around each bough.
// The smaller folded leaves grow out of the edge, with different lengths,
// slopes and vein highlights. The original random stream still drives them.
void leafMass(Mesh& m,V center,V base,V peak,V a,V b,Paint underside,Paint top){
    auto start=m.v.size();
    m.tri(base,b,a,underside);
    m.tri(peak,a,b,top);
    for(auto i=start;i<m.v.size();++i){
        auto& v=m.v[i];
        v.n=unit(v.n+unit(v.p-center)*1.9f);
        if(i!=start&&i!=start+3)v.ink.color=mix(underside.color,top.color,.413f);
    }
    // Tuck darker leaves under the rim to break up the broad underside.
    V edge=mix(a,b,.374f),stem=mix(base,edge,.54f),axis=unit((edge-center).xy());
    V tip=edge+axis*.117f-up*.217f,blade=cross(up,axis)*.076f;
    V fold=mix(stem,tip,.451f)-up*.086f;
    m.tri(stem,fold+blade,tip,tint(underside,1.313f));
    m.tri(stem,tip,fold-blade,tint(top,.616f));
}

void sprig(Mesh& m,V center,V a,V b,V candidate,V width,V drift,int index,Paint color){
    float variation=clamp(len(candidate-a)/len(b-a));
    V start=mix(a,b,(index+.134f+.693f*variation)/3);
    V radial=unit((start-center).xy());
    V tangent=cross(up,radial);
    float stride=len(width),size=.066f+stride*.82f;
    V tip=start+radial*(size+len(drift.xy())*.42f)+tangent*((variation-.5f)*size)
                +up*(drift.z*.52f-.071f);
    V fold=mix(start,tip,.455f)+up*.019f;
    V blade=tangent*(.031f+.189f*stride)+up*(.069f*drift.z);
    m.tri(start,tip,fold+blade,tint(color,1.077f));
    m.tri(start,fold-blade,tip,tint(color,.77f));
    V side=tangent*(index==1?-1.f:1.f);
    m.tri(start,mix(start,tip,.58f),start+side*size*.77f+radial*size*.49f-up*.062f,tint(color,.88f));
}

void benchCatch(Face bench){
    delivery(bench.offset(.682f,.498f,.056f),2,true);
    // A wet line hanging on the brass wall hook beside the bench. The two
    // short ends come off different turns. Both remain behind the sill.
    Face hook=bench.offset(1.588f,.753f,-.511f);
    Mesh& m=hook.mesh;
    hook.box(0,0,.012f,.096f,.137f,.025f,iron);
    m.line(hook.base,hook.at(0,0,.122f),.018f,gold,6);
    m.line(hook.at(0,0,.12f),hook.at(0,.044f,.12f),.015f,gold,5);
    for(int loop=0;loop<3;loop++){
        float x=(loop-1)*.013f,depth=.042f+loop*.027f;
        auto knot=[&](int j){
            float a=tau*(j%14)/14;
            return hook.at(x+(.197f+loop*.014f)*std::sin(a),(.27f+loop*.019f)*(std::cos(a)-1)+.027f,depth);
        };
        for(int j=0;j<14;j++)m.line(knot(j),knot(j+1),.012f,tint(twine,.74f+loop*.117f),4);
        if(loop!=1){
            V p=knot(loop==0?4:10);
            V end=p+up*(-.259f-.03f*loop)+hook.u*(loop==0?.048f:-.017f);
            m.line(p,end,.012f,twine);
            m.line(end,end-up*.038f,.014f,teal);
        }
    }
}

void serviceWires(Mesh& m){
    // Attach the lower service drops to the existing distribution poles and
    // conduit boxes, below the high tension lines and above the traffic lamps.
    V pole{-36.212f,-4.231f,5.735f};
    V junction{-45.549f,6.132f,5.49f};
    V shop{-32.281f,6.133f,3.649f};
    for(V mount:{junction,shop}){
        m.box(mount,{.194f,.183f,.31f},pewter);
        m.box(mount+south*.099f,{.145f,.038f,.193f},iron);
        m.tube(mount+up*.144f,mount+up*.236f,.046f,.041f,butter,5,true);
    }
    cable(m,pole,junction,.747f,.028f,ink,10);
    cable(m,pole+up*.24f,junction+up*.208f,.681f,.014f,iron,10);
    cable(m,pole,shop+up*.199f,.633f,.021f,ink,8);
    cable(m,junction,{-52.9f,-4.231f,6.889f},.937f,.019f,iron,8);
    cable(m,{-52.9f,-4.231f,5.201f},{-61.162f,6.18f,5.14f},.527f,.028f,ink,7);
    for(int i=0;i<3;i++){
        V p=pole+up*(.291f*i);
        m.tube(p,p+up*.055f,.125f,.125f,iron,6,true);
        m.line(p,p+east*.185f,.029f,pewter,5);
    }
    // The black and amber sleeve conforms to the seven sides of the pole.
    V base{-25.739f,-4.231f};
    auto sleeve=[&](int i,float z){
        return base+compass((i%7)*tau/7)*(.135f-.055f*z/8.387f)+up*z;
    };
    for(int i=0;i<7;i++){
        m.quad(sleeve(i,.643f),sleeve(i+1,.643f),sleeve(i+1,1.273f),sleeve(i,1.273f),ink);
        for(int j=0;j<3;j++){
            float z=.673f+.192f*j;
            V out=compass((i+.5f)*tau/7)*.002f;
            m.quad(sleeve(i,z)+out,sleeve(i+1,z+.084f)+out,
                   sleeve(i+1,z+.171f)+out,sleeve(i,z+.087f)+out,tint(gold,.975f));
        }
    }
}

// View west from Tideway. Put both crane rails on the strip of concrete
// between the opposite quay and its existing line of stacked containers.
void gantry(Builder& b){
    Mesh& m=b.m;
    constexpr Paint oxide{0xb54f36,.078f,.29f,S::Metal};
    constexpr Paint bright{0xe2cab0,.069f,.35f,S::Metal};
    constexpr Paint girder{0x773e32,.047f,.26f,S::Metal};
    constexpr V ground{-79.296f,.662f,.0085f};
    for(float s:{-1.f,1.f}){
        V rail=ground+east*(s*1.171f);
        m.box(rail+up*.087f,{.214f,13.512f,.175f},iron);
        for(float side:{-1.f,1.f}){
            V foot=rail+north*(side*4.31f),head=rail+north*(side*3.177f)+up*8.123f;
            m.box(foot+up*.449f,{.794f,1.411f,.561f},girder);
            beam(m,foot+up*.632f,head,.364f,.438f,oxide);
            beam(m,foot+up*1.173f,head-north*(side*2.841f),.171f,.223f,girder);
            if(s>0)beam(m,head,head-east*2.342f,.393f,.396f,oxide);
            if(side>0)beam(m,head,head+up*1.021f,.34f,.382f,oxide);
        }
        V rear=rail+south*6.184f+up*7.467f;
        V nose=rail+north*9.265f+up*10.159f;
        V crown=rail+south*1.536f+up*14.786f;
        beam(m,rear,nose,.221f,.353f,oxide);
        beam(m,rear+up*.792f,nose+up*.792f,.155f,.219f,oxide);
        for(int i=0;i<16;i++){
            V a=mix(rear,nose,i/16.f),c=mix(rear,nose,(i+1)/16.f);
            beam(m,a+up*(i%2?.791f:0),c+up*(i%2?0:.791f),.085f,.094f,oxide);
        }
        beam(m,rail+south*2.614f+up*8.18f,crown,.262f,.312f,oxide);
        beam(m,rail+north*1.744f+up*8.847f,crown,.212f,.246f,oxide);
        for(float factor:{.012f,.631f,.978f})
            m.line(crown,mix(rear,nose,factor)+up*.791f,.045f,iron,4);
        m.line(crown,crown+up*.214f,.07f,oxide,5);
        m.box(crown+up*.231f,{.161f,.154f,.168f},b.light(signal,.179f));
        V hoist=mix(rear,nose,.798f);
        m.box(hoist,{.318f,.617f,.517f},iron);
        for(float t:{-1.f,1.f})
            m.line(hoist+north*(t*.202f),hoist+north*(t*.202f)-up*3.174f,.034f,ink,4);
        m.box(hoist-up*3.139f,{.219f,.536f,.324f},gold);
    }
    m.box(ground+south*1.536f+up*14.711f,{2.612f,.473f,.371f},bright);
    m.box(ground+up*8.187f,{3.252f,7.136f,.377f},girder);
    V cabin=ground+east*2.076f+north*1.863f+up*9.212f;
    for(float s:{-1.f,1.f}){
        V bracket=cabin+north*(s*.823f)-up*.938f;
        m.box(bracket,{1.652f,.132f,.18f},girder);
        beam(m,bracket+east*.584f,bracket+west*1.012f-up*.255f,.116f,.114f,oxide);
    }
    m.box(cabin,{1.444f,2.018f,1.736f},bright);
    m.box(cabin+east*.737f+up*.198f,{.054f,1.814f,.753f},darkGlass);
    for(int i=-1;i<=1;i++)m.box(cabin+east*.782f+north*(i*.506f)+up*.194f,{.052f,.049f,.771f},bright);
    m.box(cabin+up*.933f,{1.669f,2.342f,.141f},oxide);
    m.box(ground+south*5.389f+up*7.557f,{2.579f,1.597f,1.133f},bright);
}

void runoff(Builder& b){
    // A grated cross drain and a narrow trail of wash water. Use the same
    // asphalt response as the existing authored puddles and stay below paint.
    b.channel({-26.41f,.0f,-.008f},north*3.403f,.184f,63);
    for(int i=-3;i<=3;i++)
        panel(b.m,{-26.41f,.972f*i,-.0059f},east*.11f,north*.024f,tint(iron,.69f));
    b.puddle({-25.797f,-1.863f,-.012103f},north*1.12f,west*.395f);
    b.puddle({-24.833f,-2.189f,-.012217f},east*.846f,north*.529f);
    b.puddle({-26.885f,1.081f,-.012105f},north*1.436f,west*.458f);
    b.puddle({-25.811f,2.947f,-.012177f},east*1.418f,north*.281f);
    b.puddle({-23.913f,1.277f,-.012231f},north*.374f,west*1.011f);
}
} // namespace catchMarket
