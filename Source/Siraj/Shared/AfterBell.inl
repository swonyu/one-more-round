// Local coordinates are metres. The kettle and shoes sit on the same
// desk and locker doors that Daigo passed during the week.
namespace morning {
constexpr Paint porcelain{0xe7d5b4,0,.51f,Material::Tile};
constexpr Paint tea{0x603519,0,.77f,Material::Glass};
constexpr Paint brass{0xc08b43,0,.64f,Material::Brass};
constexpr Paint ironPot{0x313f3c,0,.33f,Material::Metal};
constexpr Paint laces{0xe7cba9,0,.05f,Material::Fabric};

void kettle(Mesh& m){
    V p{7.486f,-5.532f,.799f};
    auto z=[&](float h){return p+up*h;};
    m.tube(z(0),z(.009f),.114f,.116f,walnut,48);
    m.tube(z(.009f),z(.021f),.07f,.096f,ironPot,48);
    m.tube(z(.021f),z(.074f),.096f,.114f,ironPot,48);
    m.tube(z(.074f),z(.121f),.114f,.098f,ironPot,48);
    m.tube(z(.121f),z(.152f),.098f,.073f,ironPot,48);
    for(int i=0;i<7;++i){
        float h=.042f+.0115f*i;
        float r=h<.074f?.096f+.018f*(h-.021f)/.053f:.114f-.016f*(h-.074f)/.047f;
        m.ring(z(h),r,.0013f,iron,48);
    }
    m.ring(z(.152f),.073f,.0031f,brass,44);
    m.tube(z(.152f),z(.163f),.074f,.026f,enamel,42);
    m.tube(z(.163f),z(.174f),.007f,.007f,iron,12);
    m.ball(z(.175f),{.014f,.014f,.009f},brass,16,8);
    V last{};
    for(int i=0;i<=22;++i){
        float a=pi*i/22;
        V q=z(.112f+.165f*std::sin(a))+east*(.095f*std::cos(a));
        if(i)m.line(last,q,(i>=8&&i<=15)?.008f:.004f,i>=8&&i<=15?walnut:iron,8);
        last=q;
    }
    V spout=unit(V{-.38f,1,0});
    m.tube(z(.068f)+spout*.081f,z(.111f)+spout*.133f,.032f,.019f,enamel,16);
    m.tube(z(.111f)+spout*.133f,z(.166f)+spout*.162f,.019f,.016f,ironPot,16);
    m.tube(z(.166f)+spout*.162f,z(.167f)+spout*.163f,.013f,.013f,black,16);
    for(int i=0;i<2;++i){
        V q=i?V{7.228f,-5.387f,.799f}:V{7.306f,-5.545f,.799f};
        Paint painted=i?oxide:enamel;
        m.tube(q,q+up*.006f,.059f,.062f,walnut,28);
        m.tube(q+up*.006f,q+up*.02f,.025f,.036f,porcelain,22);
        m.tube(q+up*.02f,q+up*.083f,.036f,.042f,painted,28,false);
        m.tube(q+up*.076f,q+up*.082f,.04f,.041f,porcelain,24,false);
        m.tube(q+up*.076f,q+up*.077f,.04f,.04f,tea,24);
        m.ring(q+up*.083f,.041f,.002f,porcelain,26);
        m.ring(q+up*.06f,.040f,.0009f,porcelain,26);
    }
}

// Ren's first high tops. The left lace has no aglet and one ankle
// carries a strip of canvas where he wrote his name.
void hiTop(Mesh& m,const Face& f,float side){
    constexpr Paint oxblood{0x922426,0,.28f,Material::Leather};
    constexpr Paint toe{0xbd3026,0,.24f,Material::Leather};
    constexpr Paint rubber{0x4b332c,0,.12f,Material::Rubber};
    constexpr int n=26;
    auto loop=[&](float a,int row){
        struct Slice{float w,d,h,forward;};
        constexpr Slice rows[]={
            {.038f,.087f,0,.016f},{.0395f,.088f,.008f,.016f},{.0405f,.088f,.012f,.016f},
            {.0395f,.087f,.019f,.016f},{.039f,.084f,.031f,.016f},{.038f,.079f,.043f,.014f},
            {.034f,.053f,.059f,-.014f},{.0335f,.041f,.071f,-.026f},
            {.034f,.039f,.11f,-.027f},{.035f,.04f,.117f,-.027f},
            {.029f,.034f,.119f,-.027f},{.028f,.033f,.085f,-.027f}};
        auto d=rows[row];float ca=std::cos(a),sa=std::sin(a);
        float x=sa*d.w*(1+.115f*ca)+.0041f*side*ca;
        return f.at(x,d.h,d.forward+ca*d.d);
    };
    for(int j=0;j<n;j++){
        float a=tau*j/n,b=tau*(j+1)/n;
        for(int r=0;r<11;r++){
            Paint p=r==0?rubber:r<3?laces:r==9?oxblood:r==10?black:r<5?toe:oxblood;
            V A=loop(a,r),B=loop(b,r),C=loop(b,r+1),D=loop(a,r+1);
            V out=(A+B)*.5f-f.at(0,(A.z+B.z)*.5f-f.origin.z,-.024f);
            if(dot(cross(B-A,C-A),out)*(r==10?-1.f:1.f)<0)m.quad(A,D,C,B,p);
            else m.quad(A,B,C,D,p);
        }
        m.tri(loop(a,11),loop(b,11),f.at(0,.068f,-.026f),black);
        for(int row:{2,4,8})m.line(loop(a,row),loop(b,row),.00083f,row==4?bronze:laces,4);
    }
    for(int i=0;i<5;i++){
        float t=float(i)*.25f;
        auto point=[&](float s,float u){
            return f.at(.0145f*s+.0029f*side,.053f+.047f*u,.062f-.052f*std::sqrt(u));
        };
        for(float s:{-1.f,1.f}){
            V p=point(s,t);m.ball(p,{.0031f,.003f,.0031f},gold,7,4);
            if(i<4)m.line(p,point(-s,t+.25f),.00153f,laces,5);
        }
    }
    for(float s:{-1.f,1.f}){
        V a=f.at(.0029f*side,.094f,.016f);
        V b=f.at(s*.025f,.097f,.023f);
        V c=f.at(s*.028f,.088f,.027f);
        m.line(a,b,.0012f,laces,6);m.line(b,c,.0012f,laces,6);m.line(c,a,.0012f,laces,6);
        cable(m,a,f.at(s*.019f,.045f,s<0?.081f:.073f),.012f,.0013f,laces,7);
    }
    if(side>0){
        f.patch(m,.002f,.108f,.015f,.04f,.014f,laces);
        text(m,f.offset(.002f,.108f,.016f),"REN",.024f,.008f,walnut,1.2f);
    }
}
void shoes(Mesh& m,bool champion){
    Face f{{4.378f,-8.082f,1.158f},north};
    f.box(m,0,-.019f,-.009f,.955f,.038f,.296f,walnut,.006f);
    for(float s:{-1.f,1.f}){
        f.box(m,.392f*s,-.101f,-.097f,.022f,.176f,.027f,iron,.003f);
        m.line(f.at(.392f*s,-.172f,-.093f),f.at(.392f*s,-.033f,.093f),.007f,bronze,8);
    }
    for(float side:{-1.f,1.f}){
        V d=unit(north+east*(.17f*side+.091f));
        hiTop(m,Face{f.at(.276f+side*.047f,.001f,.005f),d},side);
    }
    if(!champion)return;
    constexpr Paint leather{0x381e1a,0,.27f,Material::Leather};
    Face b=f.offset(-.109f,.111f,.006f);
    b.box(m,0,0,0,.564f,.115f,.019f,leather,.009f);
    for(float s:{-1.f,1.f}){
        b.box(m,.16f*s,0,.011f,.086f,.089f,.005f,brass,.002f);
        b.disc(m,.16f*s,0,.016f,.035f,enamel,30);
        for(int i=0;i<3;++i){
            b.disc(m,s*(.224f+.021f*i),0,.011f,.005f,brass,10);
            b.disc(m,s*(.224f+.021f*i),0,.012f,.002f,black,8);
        }
        b.box(m,.172f*s,-.084f,-.04f,.019f,.056f,.048f,walnut,.003f);
        b.box(m,.172f*s,-.046f,-.03f,.022f,.053f,.017f,walnut,.003f);
        b.box(m,.172f*s,-.071f,-.01f,.023f,.022f,.094f,walnut,.003f);
    }
    b.disc(m,0,0,.021f,.105f,leather,48);
    b.disc(m,0,0,.026f,.098f,gold,48);
    b.disc(m,0,0,.027f,.084f,brass,48);
    b.disc(m,0,0,.029f,.071f,enamel,48);
    m.ring(b.at(0,0,.03f),.078f,.0023f,gold,42,north);
    for(int i=0;i<30;++i){
        float a=tau*i/30;
        m.ball(b.at(std::cos(a)*.091f,std::sin(a)*.091f,.028f),{.0028f,.0026f,.0028f},gold,6,4);
    }
    text(m,b.offset(0,.023f,.033f),"PORT",.068f,.016f,gold,1.44f);
    text(m,b.offset(0,-.004f,.033f),"CROWN",.104f,.02f,gold,1.53f);
    text(m,b.offset(0,-.031f,.033f),"KANDA",.071f,.012f,cream);
}

void bell(Mesh& m,V center){
    Face f{center,-north};
    f.box(m,0,0,-.031f,.47f,.58f,.053f,walnut,.01f);
    f.box(m,0,0,.002f,.407f,.521f,.018f,enamel,.006f);
    for(float s:{-1.f,1.f})for(float d:{-1.f,1.f})
        bolt(m,f.at(.176f*s,.23f*d,.012f),f.n,.012f,brass);
    m.tube(f.at(0,0,.001f),f.at(0,0,.056f),.096f,.107f,iron,32);
    m.tube(f.at(0,0,.056f),f.at(0,0,.084f),.177f,.165f,brass,64);
    m.tube(f.at(0,0,.084f),f.at(0,0,.108f),.165f,.129f,gold,64);
    m.tube(f.at(0,0,.108f),f.at(0,0,.12f),.129f,.053f,brass,56);
    m.ring(f.at(0,0,.109f),.129f,.003f,gold,64,f.n);
    m.ring(f.at(0,0,.118f),.071f,.0019f,bronze,54,f.n);
    bolt(m,f.at(0,0,.12f),f.n,.023f,iron);
    f.box(m,0,-.211f,.029f,.133f,.033f,.06f,iron,.006f);
    m.line(f.at(.01f,-.208f,.059f),f.at(.24f,-.136f,.068f),.009f,steel,9);
    m.ball(f.at(.218f,-.142f,.068f),{.032f,.029f,.032f},bronze,15,9);
    V pull=f.at(.24f,-.136f,.071f);
    for(int j=0;j<32;++j){
        V a=pull+V{.006f*std::sin(j*.51f),.019f*std::sin(j*.16f),-.024f*j};
        V b=pull+V{.006f*std::sin((j+1)*.51f),.019f*std::sin((j+1)*.16f),-.024f*(j+1)};
        m.tube(a,b,.0043f,.0048f,(j>25)?scarlet:laces,6);
    }
    m.ring(pull+V{-.003f,-.018f,-.808f},.046f,.007f,scarlet,23,-north);
    text(m,f.offset(0,.209f,.015f),"TIDEWAY",.237f,.031f,cream,1.43f);
}
void carton(Mesh& m,V foot,float a,float size,bool opened=false){
    Paint kraft{0xb48354,0,.07f,Material::Fabric};
    const Paint tape{0xd5bc87,0,.28f,Material::Canvas};
    Face f{foot,-fwd(a)};
    f.box(m,0,.188f*size,0,.558f*size,.376f*size,.39f*size,kraft,.005f);
    f.box(m,0,.38f*size,0,.078f*size,.006f,.39f*size,tape);
    f.patch(m,0,.335f*size,.196f*size,.079f*size,.081f*size,tape);
    f.patch(m,-.098f*size,.189f*size,.197f*size,.207f*size,.093f*size,porcelain);
    text(m,f.offset(-.097f*size,.189f*size,.199f*size),opened?"PADS":"BOOKS",.134f*size,.04f*size,iron,1.31f);
    for(int i=0;i<5;++i)
        f.patch(m,(.184f+.012f*i)*size,.071f*size,.198f*size,i%2?.006f:.01f,.049f,walnut);
    if(!opened)return;
    f.patch(m,0,.386f*size,.004f,.51f*size,.009f,black);
    m.obox(foot+up*.388f*size,f.u*(.263f*size),f.n*(.192f*size),up*.003f,walnut);
    for(float s:{-1.f,1.f}){
        m.obox(f.at(0,.452f*size,s*.248f*size),f.u*.276f*size,
            (s*f.n*.054f+up*.073f)*size,(f.n*.003f-s*up*.002f),kraft);
        m.ball(f.at(s*.109f,.396f*size,.017f),{.092f,.095f,.087f},s<0?scarlet:deepBlue,14,8,a);
    }
}
void upstairsRoom(Hall& h){
    Mesh& m=h.fixed;
    constexpr Paint plaster{0xd6bb8e,0,.061f,Material::Concrete};
    Rand rng{392};
    m.box({0,-.9f,-.075f},{9.76f,7.66f,.115f},walnut);
    for(int j=-17;j<=17;++j){
        float y=j*.205f-1.02f;
        float offset=(j%3)*.937f;
        for(int i=-2;i<3;++i){
            float left=std::max(-4.85f,offset+i*3.04f-1.52f);
            float rightEdge=std::min(4.85f,offset+i*3.04f+1.52f);
            if(rightEdge<left+.02f)continue;
            m.box({(left+rightEdge)*.5f,y,-.009f},{rightEdge-left-.003f,.202f,.018f},tint(oak,rng.real(.76f,1.16f)));
        }
    }
    m.box({0,-.91f,3.549f},{9.7f,7.42f,.14f},plaster);
    m.box({0,-4.611f,1.75f},{9.78f,.15f,3.5f},plaster);
    m.box({0,2.64f,1.75f},{9.72f,.16f,3.5f},plaster);
    for(float x:{-4.72f,4.72f}){
        Face f{{x,-.94f,0},x<0?east:-east};
        f.box(m,0,.405f,0,7.34f,.81f,.158f,plaster);
        f.box(m,0,3.127f,0,7.34f,.78f,.158f,plaster);
        f.box(m,0,.813f,.022f,7.42f,.068f,.261f,walnut);
        f.box(m,0,2.713f,.016f,7.42f,.078f,.216f,walnut);
        f.box(m,0,1.73f,0,7.44f,.035f,.169f,walnut);
        for(int i=-4;i<=4;++i){
            f.box(m,i*.893f,1.75f,.013f,.077f,3.5f,.178f,walnut,.005f);
            if(i<4)f.box(m,(i+.5f)*.893f,1.78f,0,.022f,1.916f,.103f,walnut,.002f);
        }
        for(float z:{.904f,2.443f})f.box(m,0,z,.013f,7.31f,.023f,.061f,walnut);
        // Old canvas cafe shades leave warm open bands across the room.
        for(int i=-3;i<=3;i+=2){
            f.box(m,.89f*i,2.52f,.111f,1.746f,.34f,.013f,tint(canvas,rng.real(.91f,1.13f)));
            for(int j=-3;j<=3;++j)f.patch(m,.89f*i+j*.239f,2.52f,.12f,.107f,.34f,oxide);
            f.box(m,.89f*i,2.353f,.131f,1.774f,.023f,.042f,walnut);
        }
    }
    for(int i=-3;i<=3;++i)m.box({i*1.472f,-.94f,3.381f},{.12f,7.23f,.219f},walnut);
    Face wall{{0,2.546f,0},-north};
    wall.box(m,0,.135f,0,9.66f,.26f,.067f,walnut);
    for(int i=-3;i<=3;++i)
        wall.box(m,i*1.47f,1.738f,.045f,.133f,3.5f,.131f,walnut);
    wall.box(m,.753f,1.721f,.124f,1.356f,.785f,.067f,tint(oak,.84f),.016f);
    bell(m,wall.at(.753f,1.73f,.208f));
    wall.box(m,-2.33f,1.318f,.032f,1.169f,2.6f,.124f,walnut);
    wall.box(m,-2.33f,1.28f,.113f,1.018f,2.455f,.06f,tint(enamel,.74f));
    wall.box(m,-2.33f,1.76f,.149f,.726f,.663f,.023f,glass);
    wall.box(m,-2.77f,1.09f,.178f,.055f,.18f,.044f,gold,.007f);
    sign(m,wall.offset(-2.33f,2.811f,.091f),1.147f,.24f,"BAKERY",oak,walnut);
    for(int j=0;j<4;++j){
        float y=1.825f;
        Paint mat=j%2?enamel:tint(deepBlue,.77f);
        V center{2.69f-.04f*(j%2),y,.057f+j*.115f};
        roundedBox(m,center,{1.82f,1.019f,.112f},.026f,mat.as(Material::Canvas));
        m.box(center+V{.06f,-.507f,.002f},{.27f,.009f,.05f},cream);
        text(m,Face{center+V{.06f,-.514f,.002f},-north},"TIDEWAY",.202f,.034f,enamel);
    }
    carton(m,{-1.10f,1.94f},-.09f,1.07f);
    carton(m,{-1.07f,1.96f,.409f},.08f,.91f,true);
    carton(m,{-.375f,1.834f},.19f,1.16f,true);
    carton(m,{3.044f,.59f},-.26f,1.14f);
    light(h,{-.873f,-1.1f,2.929f},amber,6.8f,2.99f);
    light(h,{1.613f,1.418f,2.865f},white,5.63f,2.77f);
    skyline(m,false);
}

void viaduct(Hall& h){
    Mesh& m=h.fixed;Rand rng{83219};
    const Paint paving{0x686661,0,.36f,Material::Concrete};
    const Paint chalk{0xe9dfcb,.077f,.028f,Material::Concrete};
    m.box({0,0,-.116f},{51,53,.192f},paving);
    for(int y=-6;y<=6;++y)for(int x=-6;x<=6;++x){
        V p{x*2.35f,y*2.28f,-.013f};
        m.box(p,{2.346f,2.276f,.026f},tint(paving,rng.real(.93f,1.08f)));
        for(float s:{-1.f,1.f}){
            V plug=p+V{1.121f*s,1.073f,.0135f};
            m.tube(plug,plug+up*.001f,.015f,.017f,iron,7);
        }
    }
    // Chalk laid in passes instead of a perfectly uniform glowing circle.
    for(int layer=0;layer<3;++layer){
        V last{};
        for(int i=0;i<=210;++i){
            float a=tau*i/210+.027f*layer;
            float r=2.232f+.014f*layer+.023f*std::sin(a*4)+.041f*std::sin(a*2.13f)+rng.real(-.009f,.009f);
            V p=radial(a)*r+up*(.0019f+layer*.0007f);
            if(i&&(layer==1||rng.real()>.079f)){
                V d=unit((last-p).xy(),north);
                V w=cross(up,d)*rng.real(.008f,.015f);
                panel(m,(last+p)*.5f,(last-p)*.521f,w,tint(chalk,rng.real(.74f,1.05f)));
                if(rng.real()<.66f){
                    V p2=p+w*rng.real(-4.f,4.f);
                    panel(m,p2,d*.005f,w*.24f,chalk);
                }
            }
            last=p;
        }
    }
    for(float s:{-1.f,1.f})for(int i=0;i<4;++i){
        V base{s*3.73f,-9.f+i*6.f,0};
        roundedBox(m,base+up*.26f,{1.166f,1.073f,.518f},.034f,concrete);
        girder(m,base+up*.22f,base+up*5.513f,north,.517f,.471f,enamel);
        m.box(base+up*5.233f,{1.756f,.662f,.41f},iron);
        for(float d:{-1.f,1.f}){
            m.box(base+V{.221f*d,0,2.644f},{.018f,.516f,4.31f},tint(enamel,.917f));
            for(int j=0;j<12;++j)bolt(m,base+V{.243f*d,.191f,.64f+j*.332f},east*d,.019f);
        }
        for(int j=0;j<4;++j)m.box(base+up*(.626f+j*.202f),{.497f,.546f,.089f},j%2?iron:gold);
        if(i>0)girder(m,base+up*4.77f,base-north*6.f+up*4.77f,east,.508f,.68f,iron);
    }
    for(int i=-7;i<=7;++i)
        girder(m,{-4.9f,i*1.46f,5.14f},{4.9f,i*1.46f,5.14f},north,.23f,.317f,iron);
    m.box({0,0,5.47f},{10.64f,25.f,.317f},concrete);
    for(float s:{-1.f,1.f}){
        m.box({s*2.78f,0,4.75f},{.13f,23,.093f},steel);
        for(int i=-3;i<=3;++i){
            m.box({s*2.78f,i*3.2f,4.667f},{.23f,1.36f,.118f},enamel);
            m.box({s*2.78f,i*3.2f,4.604f},{.136f,1.213f,.025f},i%3==0?amber:cream);
        }
        handrail(m,{s*5.31f,-9.04f},{s*5.31f,8.71f},1.26f,13,steel,true);
    }
    handrail(m,{-5.31f,5.88f},{5.31f,5.88f},1.24f,8,iron,true);
    // A second line is at street level beyond the fence.
    for(float y:{8.65f,10.19f}){
        m.box({0,y,.106f},{50,.064f,.129f},steel);
        for(int i=-16;i<=16;++i)m.box({i*1.07f,y,.038f},{.274f,1.51f,.068f},walnut);
    }
    m.box({0,13.2f,.382f},{50,3.02f,.792f},concrete);
    for(int i=-5;i<=5;++i){
        V v{i*3.71f,13.72f,.75f};
        m.tube(v,v+up*3.482f,.091f,.099f,enamel,8);
        m.box(v+up*3.563f,{3.71f,4.74f,.191f},aluminum);
        m.box(v+up*3.403f-north*2.14f,{2.817f,.152f,.038f},white);
    }
    for(float s:{-1.f,1.f}){
        Face pier{{s*3.73f,2.67f,2.764f},-north};
        sign(m,pier,1.872f,.392f,"BAYSIDE",enamel,porcelain);
        pier.box(m,0,-.306f,0,1.877f,.182f,.041f,porcelain);
        text(m,pier.offset(0,-.304f,.024f),"STATION",.733f,.088f,enamel);
        for(int j=0;j<3;++j)cable(m,{s*3.6f,3,3.59f+j*.065f},{s*3.6f,9,3.66f+j*.065f},.27f,.016f,black);
    }
    for(int i=0;i<4;++i){
        V p{-2.636f+i*.29f,2.311f,.006f};
        if(i<2)holdall(m,Face{p,-north},i?enamel:oxide);
        else drink(m,p,i==2?steel:deepBlue);
    }
    m.tube({1.40f,-1.594f,.011f},{1.53f,-1.571f,.011f},.012f,.011f,chalk,12);
    light(h,{-2.476f,.713f,4.32f},amber,7.19f,2.64f);
    light(h,{2.918f,-.734f,4.562f},ice,7.91f,2.63f);
    light(h,{.53f,-3.11f,2.86f},white,6.75f,1.87f);
    skyline(m,false);
}
void arrival(Mesh& m,float t){
    float x=std::fmod(t*9.8f,158.0f)-54.f;
    if(x>94)return;
    for(int i=0;i<4;++i){
        float pos=x-i*15.73f;
        if(pos<-30.f||pos>30.f)continue;
        Face f{{pos,9.46f,.19f},-north};
        f.box(m,0,1.938f,0,15.608f,2.754f,2.648f,steel,.067f);
        f.box(m,0,3.364f,0,15.433f,.214f,2.472f,iron,.049f);
        f.box(m,0,1.046f,1.329f,15.483f,.207f,.018f,enamel);
        f.box(m,0,1.197f,1.329f,15.485f,.049f,.02f,oxide);
        for(float side:{-1.f,1.f}){
            f.box(m,side*5.73f,.321f,0,2.161f,.53f,1.816f,black);
            for(float w:{-1.f,1.f})f.disc(m,side*5.73f+w*.563f,.263f,1.026f,.263f,iron,10);
        }
        for(int j=-5;j<=5;++j){
            const bool door=j%4==0;
            float u=j*1.337f;
            if(door)f.box(m,u,1.801f,1.346f,1.248f,2.371f,.032f,aluminum);
            f.box(m,u,2.14f,1.374f,door?.933f:1.203f,1.104f,.014f,iron);
            f.patch(m,u,2.144f,1.388f,door?.852f:1.112f,1.016f,j%3?glass:Paint{0x967453,.214f,.451f,Material::Glass});
            f.box(m,u,door?1.801f:2.14f,1.394f,.039f,door?2.371f:1.084f,.04f,aluminum);
        }
    }
}
} // namespace morning
