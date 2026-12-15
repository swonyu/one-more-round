// Included once by District.cpp. Local +Y faces the counter. All dimensions
// are metres. The three jobs use the existing bench, shop floor and bar seat.
namespace siraj::fishers {

constexpr Paint sole{0x1f252a,0,.14f,Surface::Rubber}, brass{0xc99656,0,.52f,Surface::Brass};
constexpr Paint china{0xe8e2cc,0,.46f}, cream{0xf2e4c6,0,.11f,Surface::Fabric};
constexpr Paint trim{0xe58738,0,.23f,Surface::Canvas}, dark{0x312d2c,0,.084f};
constexpr V axisX{1,0},axisY{0,1};
enum Job {Clerk, Porter, Stevedore};
struct Uniform {
    Paint skin,hair,shirt,trousers,apron;
    float shoulder,jaw,cheek;
};
constexpr Uniform staff[]={
    {{0xb67750,0,.114f,Surface::Skin},{0x292526,0,.12f,Surface::Fabric},
     {0x344555,0,.128f,Surface::Fabric},{0x656359,0,.124f,Surface::Fabric},
     {0xbf5e2c,0,.157f,Surface::Canvas},.198f,.069f,.086f},
    {{0xcc906b,0,.107f,Surface::Skin},{0x242127,0,.11f,Surface::Fabric},
     {0xe5d6b8,0,.128f,Surface::Fabric},{0x435258,0,.104f,Surface::Fabric},
     {0x166371,0,.287f,Surface::Rubber},.174f,.053f,.077f},
    {{0xb98467,0,.122f,Surface::Skin},{0x55504a,0,.089f,Surface::Fabric},
     {0x824234,0,.11f,Surface::Canvas},{0x303b47,0,.094f,Surface::Fabric},
     {0x2a3842,0,.159f,Surface::Canvas},.211f,.065f,.081f}
};
Paint dye(Paint p,float k){
    p.color={clamp(k*p.color.r),clamp(k*p.color.g),clamp(k*p.color.b)};
    return p;
}
struct PoseFrame {
    V o,x=axisX,y=axisY,z=up;
    V at(float a,float b,float c)const{return o+x*a+y*b+z*c;}
};
PoseFrame lean(V p,float turn,float pitch){
    V x=right(turn),y=fwd(turn)*std::cos(pitch)-up*std::sin(pitch);
    return {p,x,y,cross(x,y)};
}
PoseFrame along(V a,V b,V lateral=axisX){
    V z=unit(b-a,up);
    V y=unit(cross(z,lateral),axisY);
    return {a,cross(y,z),y,z};
}
V bend(V a,V b,V pole,float upper,float lower){
    V aim=unit(b-a,-up);
    float d=clamp(len(b-a),std::abs(upper-lower)+.003f,upper+lower-.002f);
    float line=(sq(upper)-sq(lower)+sq(d))/(2*d);
    return a+aim*line+unit(pole-aim*dot(pole,aim))*std::sqrt(std::max(0.f,sq(upper)-sq(line)));
}
struct Ring {
    float h,w,d,y=0,pitch=0,shade=1;
};
// Indexed cross-sections. Keep the UV origin on the item of clothing even
// as the elbow rotates and as the porter steps from one foot to the other.
void form(Mesh& m,PoseFrame f,Paint p,int n,std::initializer_list<Ring> rows){
    auto start=uint32_t(m.v.size());
    auto rings=rows.begin();
    int count=int(rows.size());
    for(int k=0;k<n;k++){
        float a=tau*k/n,sn=std::sin(a),cs=std::cos(a);
        for(int j=0;j<count;j++){
            const auto& b=rings[j];
            const auto& l=rings[std::max(0,j-1)];
            const auto& h=rings[std::min(count-1,j+1)];
            V pos{cs*b.w,sn*b.d+b.y,b.h+sn*b.pitch};
            V tangent{-sn*b.w,cs*b.d,cs*b.pitch};
            V dz{cs*(h.w-l.w),sn*(h.d-l.d)+h.y-l.y,h.h-l.h+sn*(h.pitch-l.pitch)};
            V normal=unit(cross(tangent,dz)*1000,{cs,sn,0});
            m.v.push_back({f.at(pos.x,pos.y,pos.z),f.x*normal.x+f.y*normal.y+f.z*normal.z,
                           dye(p,b.shade),pos,true});
        }
    }
    for(int k=0;k<n;k++){
        uint32_t a=start+count*k,b=start+count*((k+1)%n);
        for(int j=1;j<count;j++,a++,b++)m.idx.insert(m.idx.end(),{a,b,b+1,a,b+1,a+1});
    }
}
void dotBall(Mesh& m,V p,V radius,Paint paint,bool near){
    m.ball(p,radius,paint,near?8:6,near?5:3);
}

struct Worker {
    Mesh& m;
    Job job;
    const Uniform& u;
    float t;
    bool dusk,near;
    int n;
    Worker(Mesh& mesh,Job id,float clock,bool late,bool close):
        m(mesh),job(id),u(staff[id]),t(clock),dusk(late),near(close),n(close?12:8){}
    void portrait(PoseFrame face);
    void smock(PoseFrame torso);
    void leg(float s,V hip,V knee,V ankle,float angle);
    void arm(float side,PoseFrame body,V grip,V wristToPalm,Paint glove,V support={});
    void docket();
    void delivery();
    void lunch(V lens,V focus);
};

void Worker::portrait(PoseFrame f){
    const bool clerk=job==Clerk,young=job==Porter;
    const float jaw=u.jaw,w=u.cheek;
    const Paint beard=dye(u.hair,clerk?1.53f:.76f);
    auto point=[&](float x,float y,float z){return f.at(x,y,z);};
    // The courier has a broad, bearded jaw and a broken eyebrow. The porter
    // has a pointed chin and a high knot. The older docker has silver temples.
    form(m,f,u.skin,near?24:12,{
        {-.121f,.024f,.029f,.045f,0,.77f},{-.108f,jaw*.84f,.064f,.026f,-.006f,.85f},
        {-.084f,jaw,.083f,.013f,-.004f,.9f},{-.06f,w*.927f,.094f,.005f,0,.94f},
        {-.035f,w,.1f,-.001f,0,1.04f},{-.014f,w,.099f,-.003f,0,.96f},
        {.001f,w*.986f,.096f,-.004f,0,.82f},{.017f,w,.104f,-.004f,0,1.02f},
        {.045f,w*.987f,.102f,-.006f},{.078f,.069f,.083f,-.013f},{.099f,.027f,.033f,-.01f}});
    if(clerk){
        form(m,f,beard,n,{{-.123f,.022f,.029f,.044f},{-.111f,.065f,.069f,.026f},
              {-.088f,.071f,.081f,.011f},{-.069f,.078f,.088f,.002f}});
    }
    float nose=clerk?.124f:young?.112f:.12f;
    V tip=point(0,nose,-.033f),bridge=point(0,.102f,.006f);
    for(float s:{-1.f,1.f}){
        V corner=point(s*.014f,.099f,-.039f);
        V side=point(s*.011f,.098f,-.013f);
        m.tri(bridge,tip,side,dye(u.skin,s>0?.96f:1.044f));
        m.tri(side,tip,corner,dye(u.skin,s>0?.94f:1.033f));
        m.tri(corner,tip,point(0,.098f,-.046f),dye(u.skin,.7f));
        V ear=point(s*w,-.011f,-.021f);
        dotBall(m,ear,{.012f,.017f,.027f},dye(u.skin,.92f),near);
        if(near){
            m.line(ear+f.x*(s*.01f),ear+f.x*(s*.011f)-f.z*.012f,.005f,dye(u.skin,.61f),5);
            if(young)dotBall(m,ear-f.z*.023f,{.004f,.004f,.005f},brass,false);
        }
        float eye=young?.029f:.032f;
        V inner=point(s*(eye-.014f),.094f,-.001f);
        V outer=point(s*(eye+.015f),.079f,young?.002f:-.004f);
        V mid=point(s*eye,.089f,-.001f);
        float blink=1-smooth((.103f-std::abs(std::remainder(t-1.27f,4.23f)))/.085f);
        V lid=mid+f.z*(.0042f*blink);
        m.tri(inner,lid,outer,dark);
        m.tri(inner,outer,mid-f.z*(.0031f*blink+.0008f),dye(u.hair,.61f));
        if(near&&blink>.14f){
            V p=mid+f.y*.0018f;
            V slant=f.x-f.y*(.523f*s);
            m.tri(inner+f.y*.0013f,p-slant*(s*.004f),p-slant*(s*.004f)+f.z*(.0024f*blink),
                  dye(cream,.77f));
            m.tri(outer+f.y*.0013f,p+slant*(s*.004f),p+slant*(s*.004f)+f.z*(.0026f*blink),
                  dye(cream,.8f));
        }
        V brow=point((eye+.003f)*s,.095f,young?.011f:.015f);
        m.tri(point(s*.011f,.102f,young?.013f:.01f),brow+f.z*.003f,brow-f.z*.004f,beard);
        m.tri(brow-f.z*.004f,brow+f.z*.003f,point(s*.057f,.074f,.012f),beard);
        if(near){
            if(job==Stevedore){
                for(float z:{-.009f,-.015f}){
                    m.tri(point(s*.043f,.086f,z),point(s*.062f,.066f,z+.005f),
                          point(s*.044f,.086f,z-.0017f),dye(u.skin,.66f));
                }
            }
            if(clerk&&s>0)m.line(brow,brow+f.z*.004f+f.x*.002f,.0014f,u.skin,4);
            if(blink>.65f)m.tri(mid+f.y*.001f,mid+f.x*.0019f+f.y*.001f,mid+f.y*.001f+f.z*.002f,cream);
            m.tri(corner,point(.006f*s,.109f,-.041f),point(.011f*s,.103f,-.042f),beard);
        }
        V lip=point(0,.102f,-.064f);
        V end=point(s*(young?.022f:.025f),.096f,-.063f+(young?.003f:-.001f));
        m.tri(lip,end,lip+f.z*.003f,dye(u.skin,.41f));
        m.tri(lip,lip-f.z*.004f,end,dye(u.skin,.69f));
        if(clerk)m.tri(point(0,.103f,-.056f),point(.023f*s,.097f,-.061f),
                       point(.006f*s,.103f,-.052f),beard);
    }
    form(m,f,u.hair,n,{{-.031f,w*1.047f,.104f,-.009f,.074f},
        {.037f,w*1.09f,.11f,-.011f,.02f},{.083f,.074f,.086f,-.014f},{.116f,.019f,.024f,-.016f}});
    if(young){
        V root=point(0,-.109f,.072f);
        dotBall(m,root,{.066f,.059f,.055f},dye(u.hair,1.12f),near);
        form(m,f,cream,n,{{.014f,.091f,.119f,-.009f,.025f},{.019f,.091f,.12f,-.009f,.025f, .85f},
             {.044f,.092f,.118f,-.012f,.024f},{.05f,.091f,.117f,-.012f,.024f,.87f}});
        for(float s:{-1.f,1.f}){
            m.tri(root,root+f.x*(s*.037f),root+f.x*(s*.074f)-f.z*.139f,cream);
            m.tri(point(s*.071f,.045f,.049f),point(s*.082f,.019f,.042f),
                  point(s*.08f,.025f,-.046f),u.hair);
        }
    }else if(clerk){
        const Paint knit{0xc25830,0,.092f,Surface::Fabric};
        form(m,f,knit,n,{{.008f,.096f,.122f,-.009f,.019f},{.057f,.093f,.119f,-.009f},
              {.108f,.07f,.098f,-.013f},{.139f,.034f,.058f,-.023f},{.145f,.003f,.006f,-.026f}});
        form(m,f,dye(knit,.89f),n,{{.005f,.095f,.124f,-.009f,.019f},
              {.011f,.1f,.126f,-.009f,.019f},{.039f,.1f,.125f,-.01f,.016f},{.042f,.097f,.123f,-.01f,.016f}});
        m.obox(point(.042f,.106f,.037f),(f.x-f.y*.58f)*.015f,(f.y+f.x*.58f)*.004f,f.z*.012f,cream);
    }else{
        const Paint cap{0x3b4a53,0,.084f,Surface::Canvas};
        form(m,f,cap,n,{{.013f,.096f,.117f,-.009f,.018f},{.034f,.097f,.119f,-.009f,.018f},
             {.086f,.084f,.105f,-.009f},{.116f,.052f,.073f,-.012f},{.127f,.004f,.004f,-.018f}});
        // A bent peak, low over the forehead.
        auto edge=[&](float x,bool outer){
            return point(.087f*x,(outer?.169f:.105f)-.06f*x*x,.036f-.021f*x*x-(outer?.012f:0));
        };
        for(int j=-4;j<4;j++){
            float a=j*.25f,b=a+.25f;
            m.quad(edge(a,false),edge(b,false),edge(b,true),edge(a,true),cap);
        }
        if(near)dotBall(m,point(0,-.018f,.126f),{.009f,.009f,.005f},cap,false);
    }
}

void Worker::smock(PoseFrame f){
    float w=u.shoulder;
    form(m,f,u.shirt,n,{{-.023f,w-.008f,.126f},{.02f,w+.004f,.136f,.004f,0,.92f},
        {.048f,w-.006f,.129f,.001f,-.009f},{.117f,w-.024f,.118f,0,.015f,.86f},
        {.154f,w-.021f,.125f},{.302f,w,.135f,0,.011f},
        {.382f,w+.007f,.126f},{.437f,w+.011f,.113f},{.461f,w-.02f,.092f},
        {.49f,.109f,.078f},{.504f,.065f,.06f}});
    form(m,f,dye(u.shirt,.71f),n,{{.46f,.125f,.105f},{.478f,.11f,.098f},
        {.504f,.085f,.081f,0,-.012f},{.501f,.069f,.074f,0,-.011f}});
    if(job!=Porter){
        float seat=job==Clerk?.4984f:.7114f;
        PoseFrame low{{0,job==Clerk?-.011f:-.036f,seat}};
        form(m,low,u.trousers,n,{{0,.127f,.092f},{.014f,.162f,.126f},
            {.047f,.181f,.14f},{.092f,.186f,.146f},{.147f,.173f,.132f,.013f},
            {.193f,.146f,.107f,.047f}});
    }
    if(job==Clerk){
        // The delivery rider wears an orange work vest over an indigo smock.
        form(m,f,u.apron,n,{{-.031f,.202f,.143f},{.018f,.214f,.151f},{.053f,.202f,.145f},
             {.106f,.189f,.133f},{.147f,.187f,.14f},{.221f,.198f,.151f},{.304f,.21f,.15f},
             {.352f,.212f,.145f},{.417f,.224f,.132f},{.448f,.217f,.119f},{.472f,.159f,.105f},
             {.48f,.117f,.089f}});
        form(m,f,cream,n,{{.232f,.207f,.156f},{.263f,.211f,.155f}});
        // Zip and badge follow the front panels instead of crossing the
        // vest on a flat card. Stitch directly along the centre seam.
        if(near){
            constexpr float zip[][2]={{.021f,.154f},{.053f,.148f},{.106f,.136f},
                {.147f,.143f},{.221f,.154f},{.27f,.16f},{.317f,.152f},{.413f,.136f}};
            for(int i=1;i<8;i++)
                m.line(f.at(0,zip[i-1][1],zip[i-1][0]),f.at(0,zip[i][1],zip[i][0]),.003f,sole,5);
            for(int i=0;i<2;i++){
                V tab=f.at(-.092f,.136f,.343f-i*.014f);
                m.obox(tab,(f.x+f.y*.19f)*.038f,(f.y-f.x*.19f)*.0027f,
                       f.z*.0058f,i==0?cream:dye(u.apron,.65f));
            }
        }
    }else if(job==Porter){
        // An oilskin apron with short pleats over the thigh.
        auto bib=[&](int k,int j,float extra=0){
            constexpr float z[]={-.293f,-.281f,-.107f,.032f,.101f,.134f,.342f,.398f,.41f};
            constexpr float w2[]={.222f,.222f,.205f,.19f,.196f,.187f,.119f,.116f,.117f};
            constexpr float y[]={.181f,.18f,.18f,.147f,.14f,.141f,.151f,.145f,.141f};
            float a=k*.25f;
            return f.at(a*w2[j],y[j]-.056f*a*a+.006f*std::cos(12*a+j*.51f)+extra,z[j]-.009f*a*a);
        };
        for(int k=-4;k<4;k++)for(int j=0;j<8;j++){
            m.quad(bib(k,j),bib(k,j+1),bib(k+1,j+1),bib(k+1,j),
                   dye(u.apron,j==0||j==7?1.36f:j==4?.74f:1.f));
        }
        for(float s:{-1.f,1.f}){
            V p=bib(int(s*3),8,.003f);
            V q=f.at(s*.101f,.067f,.497f),r=f.at(s*.099f,-.034f,.498f);
            V band=f.x*.015f;
            m.quad(p-band,q-band,q+band,p+band,u.apron);
            m.quad(q-band,r-band,r+band,q+band,u.apron);
            if(near)dotBall(m,p-f.z*.009f+f.y*.006f,{.006f,.004f,.006f},brass,false);
        }
        form(m,f,dye(u.apron,.87f),n,{{.11f,.184f,.137f},{.139f,.18f,.138f}});
    }else{
        // Padded harbour jacket with the faded night shift visibility band.
        form(m,f,u.apron,n,{{.008f,.22f,.146f},{.053f,.211f,.144f},{.203f,.208f,.145f},
              {.25f,.218f,.151f,0,.012f},{.284f,.217f,.146f,0,.01f,.76f},{.345f,.228f,.149f},
              {.409f,.221f,.137f},{.448f,.218f,.129f},{.485f,.136f,.096f}});
        form(m,f,trim,n,{{.323f,.229f,.153f},{.343f,.232f,.152f}});
        form(m,f,cream,n,{{.347f,.232f,.153f},{.362f,.231f,.152f}});
        form(m,f,u.shirt,n,{{.426f,.189f,.128f,-.026f},{.475f,.151f,.119f,-.029f},
               {.523f,.111f,.095f,-.026f,-.033f},{.519f,.091f,.079f,-.018f,-.033f}});
    }
}

void Worker::leg(float s,V hip,V knee,V ankle,float angle){
    V side=right(angle);
    auto boot=lean(ankle-up*.083f,angle,0);
    const Paint gum=job==Porter?Paint{0xd4ceaf,0,.39f,Surface::Rubber}:Paint{0x273337,0,.332f,Surface::Rubber};
    float soleLength=job==Porter?.127f:.139f;
    form(m,boot,sole,n,{{0,.057f,soleLength-.006f,.047f},{.012f,.063f,soleLength,.047f},
          {.025f,.064f,soleLength,.047f},{.029f,.062f,soleLength-.003f,.047f}});
    form(m,boot,gum,n,{{.027f,.062f,soleLength-.003f,.047f},{.056f,.061f,soleLength-.007f,.044f},
          {.078f,.057f,.103f,.029f,-.012f},{.104f,.054f,.072f,.002f,-.007f},{.152f,.052f,.058f}});
    auto shin=along(ankle,knee,side);
    float h=len(knee-ankle);
    form(m,shin,gum,n,{{-.018f,.054f,.064f},{.051f,.056f,.059f},{.087f,.06f,.061f},
        {.114f,.057f,.059f,.003f,.009f,.78f},{.161f,.071f,.068f},{.231f,.076f,.078f},
        {.237f,.08f,.082f},{.249f,.08f,.082f},{.248f,.065f,.067f}});
    form(m,shin,job==Porter?u.apron:brass,n,{{.229f,.08f,.081f},{.234f,.081f,.082f}});
    auto lowerLeg=m.v.size();
    form(m,shin,u.trousers,n,{{.221f,.063f,.07f},{.258f,.07f,.074f},
        {.273f,.079f,.081f,.004f,.009f},{.302f,.072f,.073f,0,-.012f,.78f},
        {h-.039f,.079f,.079f,.005f},{h+.013f,.081f,.078f},
        {h+.058f,.058f,.055f},{h+.072f,.027f,.027f}});
    // The back of each calf flattens against the front slat.
    if(job==Clerk)for(auto i=lowerLeg;i<m.v.size();i++){
        auto& p=m.v[i].p;
        p.y=std::max(p.y,.271f);
    }
    auto thigh=along(knee,hip,side);
    h=len(hip-knee);
    auto first=m.v.size();
    form(m,thigh,u.trousers,n,{{-.066f,.032f,.035f},{-.043f,.064f,.068f},{-.003f,.078f,.079f},
        {.043f,.079f,.078f,.003f,.011f},{.073f,.082f,.083f,-.004f,-.008f,.84f},
        {.124f,.087f,.088f},{h*.68f,.094f,.101f},{h,.099f,.107f},{h+.047f,.079f,.073f}});
    if(job!=Porter){
        // Cloth compresses along the seat, stopping precisely on the timber
        // or the stool pad. Keep a round profile beyond the lip.
        for(auto i=first;i<m.v.size();i++){
            auto& v=m.v[i];
            float edge=job==Clerk?.31f:.286f;
            float seat=job==Clerk?.4984f:.7114f;
            if(v.p.y<edge)v.p.z=std::max(seat,v.p.z);
        }
    }
    if(near){
        V tab=shin.at(.076f*s,0,.213f);
        m.obox(tab,shin.x*.004f,shin.y*.016f,shin.z*.011f,job==Porter?u.apron:trim);
    }
}

void Worker::arm(float s,PoseFrame body,V grip,V wristToPalm,Paint glove,V support){
    const bool young=job==Porter;
    V shoulder=body.at(s*(u.shoulder-.013f),.008f,.41f);
    V d=unit(wristToPalm),wrist=grip-d*.085f;
    V pole=young?V{s*.64f,-.79f,-1}:job==Clerk?V{s*.817f,.089f,-1.09f}:V{s*1.27f,-.57f,.157f};
    V elbow=support.z>0?support:bend(shoulder,wrist,pole,young?.277f:.306f,young?.245f:.259f);
    const auto sleeve=along(elbow,shoulder);
    float length=len(shoulder-elbow);
    form(m,sleeve,u.shirt,n,{{-.049f,.038f,.043f},{-.024f,.066f,.069f},{.026f,.074f,.073f},
        {.062f,.071f,.07f,0,.011f,.82f},{.084f,.079f,.078f,0,-.004f},{.13f,.074f,.077f},
        {length*.713f,.083f,.086f},{length-.011f,.084f,.087f},{length+.033f,.065f,.069f},
        {length+.055f,.026f,.034f},{length+.059f,.005f,.006f}});
    auto fore=along(wrist,elbow);
    length=len(wrist-elbow);
    Paint cuff=young?glove:dye(u.shirt,.71f);
    form(m,fore,young?glove:u.shirt,n,{{-.014f,.032f,.029f},{.039f,.037f,.036f},
         {.081f,.046f,.045f},{.146f,.059f,.053f},{.178f,.061f,.059f,.002f,.011f,.85f},
         {length-.018f,.064f,.067f},{length+.028f,.05f,.052f}});
    float hem=young?.131f:.026f;
    float inner=young?.046f:.029f;
    form(m,fore,cuff,n,{{hem-.011f,inner,inner},{hem-.012f,.052f,.05f},
         {hem+.014f,.056f,.054f},{hem+.023f,.055f,.053f},{hem+.021f,inner,inner}});
    V lateral=young?up*s:unit(cross(up,d),axisX);
    PoseFrame hand=along(wrist,grip,lateral);
    form(m,hand,glove,n,{{-.021f,.023f,.02f},{.018f,.029f,.022f},{.067f,.042f,.026f},
          {.088f,.042f,.027f},{.099f,.036f,.021f},{.108f,.023f,.014f}});
    V thumb=hand.at(-s*.035f,.014f,.063f);
    m.tube(hand.at(-s*.013f,.004f,.032f),thumb,.016f,.013f,glove,6,false);
    m.tube(thumb,hand.at(-s*.029f,.015f,.096f),.013f,.01f,glove,6,true);
    for(int k=0;k<4;k++){
        float x=(k-1.5f)*.018f;
        V a=hand.at(s*x,-.003f,.081f);
        V b=hand.at(s*x,-.012f,k<2?.119f:.116f-.008f*(k-2));
        V end=b-hand.y*.026f-d*.009f;
        m.tube(a,b,.011f,.009f,glove,near?6:4,false);
        m.tube(b,end,.009f,.007f,dye(glove,.94f),near?6:4,true);
    }
}

// The courier compares a quantity on the docket to the delivery beside him.
// His left thumb pins the paper and the pencil tip stays on the actual page.
void Worker::docket(){
    float check=smooth((std::sin(.862f*t-1.4f)-.23f)/.67f);
    float glance=(1-check)*smooth((std::cos(.571f*t-.497f)-.733f)/.244f);
    float pencil=1-check-glance;
    V hip{0,-.009f,.599f};
    float nod=.037f*std::sin(2.34f*t);
    PoseFrame trunk=lean(hip,-.092f-.21f*check+.181f*glance,.331f+.064f*pencil+nod*.47f);
    for(float s:{-1.f,1.f}){
        V boot{s*.219f,.267f+.012f*s,.079f};
        leg(s,hip+axisX*(s*.097f),{s*.238f,.36f+.002f*s,.574f},boot,s*.726f);
    }
    smock(trunk);
    V neck=trunk.at(0,0,.441f);
    V eyes=trunk.at(0,.049f,.638f);
    m.tube(neck,eyes,.074f,.058f,u.skin,n,true);
    portrait(lean(eyes,-.19f-1.02f*check+.969f*glance,.756f-.158f*check-.663f*glance+nod));
    PoseFrame board=lean({-.006f,.315f,.799f},-.068f,-.554f+.094f*check);
    m.obox(board.o,board.x*.108f,board.y*.129f,board.z*.007f,{0x734227,0,.16f,Surface::Wood});
    m.obox(board.at(0,0,.008f),board.x*.099f,board.y*.12f,board.z*.002f,cream);
    m.obox(board.at(0,.108f,.014f),board.x*.041f,board.y*.01f,board.z*.004f,brass);
    m.obox(board.at(-.034f,.076f,.011f),board.x*.048f,board.y*.009f,board.z*.0005f,trim);
    if(near){
        for(int k=0;k<7;k++){
            float y=.049f-.022f*k;
            m.obox(board.at(-.036f,y,.011f),board.x*(.02f+.009f*(k%3)),board.y*.0016f,board.z*.0004f,dark);
            m.obox(board.at(.052f,y,.011f),board.x*.013f,board.y*.0017f,board.z*.0004f,dark);
        }
    }
    V tip=board.at(.026f+.018f*std::sin(5.11f*t),-.018f-.053f*std::sin(1.49f*t)+.004f*std::sin(24*t),
                   .012f+.051f*(1-pencil)+.007f*sq(std::sin(9.3f*t)));
    V shaft=unit(board.x*.853f+board.z*.72f-board.y*.34f);
    m.tube(tip,tip+shaft*.014f,.0014f,.004f,sole,5,false);
    m.tube(tip+shaft*.014f,tip+shaft*.168f,.004f,.004f,trim,6,true);
    arm(-1,trunk,board.at(-.113f,.021f,.003f),{.34f,1,.062f},u.skin);
    arm(1,trunk,tip+shaft*.042f,{-.91f,.26f,.113f},u.skin);
}

// Four pairs of lateral steps. At least one boot is planted throughout each
// transfer. The tray follows the arms on the carry, then lowers for inspection.
void Worker::delivery(){
    float clock=std::fmod(t,dusk?19.2f:15.6f);
    float half=dusk?9.6f:7.8f;
    float sign=clock<half?1.f:-1.f;
    float phase=std::fmod(clock,half);
    float step=clamp((phase-1.73f)/.435f,0,8);
    float carry=smooth((phase-.73f)/.981f)*(1-smooth((phase-5.27f)/1.03f));
    float glance=smooth((phase-5.65f)/1.03f)*(1-smooth((phase-(half-.87f))/.82f));
    V feet[2]{};
    for(int i=0;i<2;i++){
        float s=float(2*i-1);
        float offset=s==sign?0:1;
        float total=0,lift=0;
        for(int k=0;k<4;k++){
            float w=clamp(step-2*k-offset);
            total+=smooth(w);
            lift+=sq(std::sin(pi*w));
        }
        feet[i]={s*.128f+sign*(-.624f+.312f*total),s*.041f+.026f*lift,.0865f+.046f*lift};
    }
    float sway=-.041f*sign*std::sin(pi*step);
    V hip{.5f*(feet[0].x+feet[1].x)+sway,-.007f,
        .878f+.009f*std::cos(pi*step)-.011f*sq(std::sin(pi*.5f*step))};
    for(int i=0;i<2;i++){
        float s=float(2*i-1);
        V root=hip+axisX*(.091f*s),ankle=feet[i];
        V knee=bend(root,ankle,{.173f*s,1,0},.414f,.405f);
        leg(s,root,knee,ankle,s*.142f);
    }
    float turn=sign*(.116f*carry+.041f*std::sin(step*pi));
    PoseFrame trunk=lean(hip,turn,.201f-.116f*carry+.021f*std::sin(2.14f*t));
    smock(trunk);
    V eyes=trunk.at(0,.041f,.642f);
    m.tube(trunk.at(0,0,.438f),eyes,.067f,.052f,u.skin,n,true);
    portrait(lean(eyes,turn+sign*(.553f*carry-.381f*glance),.561f-.29f*carry-.48f*glance));
    // A shallow blue return lug with a glazed ice bed and an orange lot tag.
    PoseFrame box=lean({hip.x+.044f*turn,.327f+.021f*carry,hip.z+.142f+.149f*carry},turn*.35f,0);
    Paint blue{0x307595,0,.321f,Surface::Rubber};
    m.obox(box.o,box.x*.259f,box.y*.132f,up*.064f,blue);
    m.obox(box.o+up*.066f,box.x*.264f,box.y*.139f,up*.009f,dye(blue,1.27f));
    m.obox(box.o+up*.076f,box.x*.245f,box.y*.122f,up*.002f,{0xcef0ee,0,.573f});
    for(int j=-4;j<=4;j++)m.obox(box.at(.051f*j,.133f,-.003f),box.x*.004f,box.y*.005f,up*.058f,
                                 dye(blue,.71f));
    m.obox(box.at(.13f,.14f,.014f),box.x*.063f,box.y*.002f,up*.033f,trim);
    m.obox(box.at(.13f,.143f,.014f),box.x*.048f,box.y*.001f,up*.008f,cream);
    if(near)for(int j=-3;j<=3;j++){
        V center=box.at(.065f*j,.051f*std::sin(j*7.16f),.084f);
        m.box(center,{.051f,.046f,.024f},{0xb3d3da,0,.62f,Surface::Glass},j*.42f);
    }
    for(float s:{-1.f,1.f}){
        V handle=box.at(s*.263f,0,.014f);
        m.obox(handle,box.x*.004f,box.y*.052f,up*.014f,sole);
        arm(s,trunk,handle+box.x*(s*.033f),box.y-up*.05f,
            {0x39958a,0,.361f,Surface::Rubber});
    }
}

// A dock hand on the west stool lifts a porcelain spoon to his mouth. Both
// boot soles rest on the stool's metal ring. Lean over the bowl for a sip.
void Worker::lunch(V lens,V focus){
    float beat=std::fmod(t+.21f,dusk?6.79f:5.31f);
    float sip=smooth((beat-.83f)/1.44f)*(1-smooth((beat-2.86f)/1.57f));
    V line=lens-focus;
    V headZone{0,.37f,1.373f};
    V closest=focus+line*clamp(dot(headZone-focus,line)/std::max(.001f,len2(line)));
    // The shoulder camera can pass over this low stool. Ease forward over
    // the broth rather than making the diner vanish as the lens passes.
    float close=1-smooth((len(closest-headZone)-.42f)/.51f);
    sip*=1-close;
    V hip{0,-.041f+.049f*close,.809f};
    for(float s:{-1.f,1.f}){
        V root=hip+axisX*(s*.094f);
        leg(s,root,{s*.184f,.335f,.77f},{s*.173f,.125f,.3352f},s*.338f);
    }
    float bendAmount=mix(.44f+.156f*sip+.028f*std::sin(2.591f*t),.645f,close);
    PoseFrame trunk=lean(hip,-.041f,bendAmount);
    smock(trunk);
    V eyes=trunk.at(0,.076f+.11f*close,.644f)+V{0,.081f,.034f}*close;
    m.tube(trunk.at(0,.061f*close,.497f),eyes,.079f,.055f,u.skin,n,true);
    PoseFrame face=lean(eyes,-.074f+.07f*std::sin(1.05f*t),mix(.628f-.23f*sip,.058f,close));
    portrait(face);
    V bowl{-.071f,.823f,1.088f};
    m.tube(bowl,bowl+up*.022f,.044f,.058f,china,n,true);
    m.tube(bowl+up*.022f,bowl+up*.104f,.058f,.108f,china,n,false);
    m.ring(bowl+up*.104f,.104f,.009f,u.shirt,n);
    m.tube(bowl+up*.086f,bowl+up*.089f,.098f,.099f,{0x714228,0,.32f},n,true);
    if(near)for(int i=-2;i<=2;i++){
        m.ring(bowl+V{i*.023f,.019f*std::cos(7.43f*i),.091f},.008f,.004f,{0x88a044},7);
    }
    V full=bowl+V{.018f+.024f*std::cos(5.47f*t),-.018f+.018f*std::sin(4.07f*t),.094f};
    V lip=face.at(0,.114f,-.074f);
    V spoon=mix(full,lip,sip)+up*(.038f*std::sin(pi*sip));
    // Brace the elbow and solve back from the spoon. The hand follows a
    // rounded arc above the worktop and the handle keeps its full length.
    V support{.258f,.449f+.044f*sip,1.192f};
    V wrist=bend(support,spoon,{.74f,.812f,.82f},.259f,.239f);
    V axis=unit(wrist-spoon);
    V handle=spoon+axis*.185f;
    m.ball(spoon,{.021f,.032f,.009f},china,8,4,-.585f);
    m.tube(spoon,handle,.006f,.011f,china,6,true);
    V palm=unit(mix(-axis,unit(wrist-support),.204f));
    arm(1,trunk,wrist+palm*.085f,palm,u.skin,support);
    arm(-1,trunk,{-.197f,.772f,1.183f},{.15f,1,-.047f},u.skin,{-.263f,.441f,1.171f});
}

void draw(Mesh& m,const View& camera,V walker,float t,bool dusk,float aspect){
    struct Stand {V origin;Job job;float radius;};
    // Bench seat .498 m, bar pad .709 m. Position the courier on the free
    // end of the bench and the diner above the foot rail of the west stool.
    const V seat=landmark(Place::Noodles).door+V{-2.646f,.177f,0};
    const Stand spots[]={{{-23.78f,-5.889f,0},Clerk,.89f},
                         {{-31.382f,-7.613f,0},Porter,1.41f},{seat,Stevedore,.871f}};
    V forward=unit(camera.target-camera.eye);
    float slope=std::tan(camera.fov*pi/360);
    float cone=std::cos(std::atan(slope*std::sqrt(1+sq(aspect))));
    for(const auto& stand:spots){
        V delta=stand.origin+V{0,.19f,.86f}-camera.eye;
        float depth=len(delta);
        if(dot(delta,forward)+stand.radius*1.5f<depth*cone)continue;
        // Both ends of the street can see these seats. Keep the silhouettes
        // all the way down the road. Only tiny fittings drop out at distance.
        if(stand.job==Porter&&camera.eye.y<-6.52f)continue;
        auto first=m.v.size();
        Worker worker(m,stand.job,t,dusk,depth<6.35f);
        if(stand.job==Clerk)worker.docket();
        else if(stand.job==Porter)worker.delivery();
        else worker.lunch(camera.eye-stand.origin,walker-stand.origin+up*1.32f);
        for(auto i=first;i<m.v.size();i++){
            auto& v=m.v[i];
            if(!v.mapped){v.uvw=v.p;v.mapped=true;}
            v.p+=stand.origin;
        }
    }
}
} // namespace siraj::fishers
