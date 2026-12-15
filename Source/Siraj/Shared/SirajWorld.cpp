#include "SirajWorld.h"
#include "SirajActors.h"
#include <cstring>

namespace siraj {
namespace tideway {

using Material = Surface;
constexpr V east{1,0},north{0,1};
constexpr Paint iron{0x33393e,0,.41f,Material::Metal};
constexpr Paint steel{0x798187,0,.51f,Material::Metal};
constexpr Paint aluminum{0xa7abb1,0,.63f,Material::Metal};
constexpr Paint bronze{0x95603b,0,.42f,Material::Brass};
constexpr Paint gold{0xe5ad5c,0,.68f,Material::Brass};
constexpr Paint enamel{0x174346,0,.29f,Material::Metal};
constexpr Paint oxide{0x9d392c,0,.24f,Material::Metal};
constexpr Paint charcoal{0x22262b,0,.12f,Material::Rubber};
constexpr Paint black{0x18191b,0,.12f,Material::Rubber};
constexpr Paint oak{0xb77b48,0,.27f,Material::Wood};
constexpr Paint walnut{0x623923,0,.23f,Material::Wood};
constexpr Paint canvas{0xe0d1ae,0,.17f,Material::Canvas};
constexpr Paint scarlet{0xaf352c,0,.26f,Material::Leather};
constexpr Paint deepBlue{0x264171,0,.27f,Material::Leather};
constexpr Paint cream{0xe6dac0,0,.11f,Material::Fabric};
constexpr Paint tape{0xd1b562,0,.21f,Material::Rubber};
constexpr Paint glass{0x345063,0,.69f,Material::Glass};
constexpr Paint concrete{0x757572,0,.29f,Material::Concrete};
constexpr Paint amber{0xffbc70,1.75f,.12f,Material::Light};
constexpr Paint white{0xfff7d9,2.25f,.12f,Material::Light};
constexpr Paint ice{0xafe0ff,1.71f,.12f,Material::Light};
constexpr Paint red{0xff4534,1.74f,.12f,Material::Light};
constexpr Paint aqua{0x3ce5ed,1.64f,.12f,Material::Light};

V radial(float t){return {std::cos(t),std::sin(t)};}
Paint tint(Paint p,float factor){
    Color c=p.color*factor;
    p.color={clamp(c.r),clamp(c.g),clamp(c.b)};
    return p;
}
void light(Hall& hall,V p,Paint color,float radius,float power){
    hall.lights.push_back({p,color.color,radius,power});
}

void panel(Mesh& m,V center,V x,V y,Paint p){
    m.quad(center-x-y,center+x-y,center+x+y,center-x+y,p);
}
void quadFacing(Mesh& m,V a,V b,V c,V d,V direction,Paint p){
    if(dot(cross(b-a,d-a),direction)<0)m.quad(d,c,b,a,p);
    else m.quad(a,b,c,d,p);
}
void bar(Mesh& m,V a,V b,float width,float depth,Paint p,V axis=up){
    V along=(b-a)*.5f;
    V side=unit(cross(along,axis),east);
    m.obox((a+b)*.5f,along,side*(width*.5f),unit(cross(side,along),north)*(depth*.5f),p);
}

// Broad bevels on the vinyl, narrower bevels on the painted and machined edges.
// x, y and z are half axes, so a pad can share the orientation of its corner.
void cushion(Mesh& m,V c,V x,V y,V z,float radius,Paint p){
    V axes[3]={x,y,z};
    float r=std::min(radius,.83f*std::min({len(x),len(y),len(z)}));
    V lip[3]={unit(x)*r,unit(y)*r,unit(z)*r};
    V body[3]={x-lip[0],y-lip[1],z-lip[2]};
    for(int i=0;i<3;i++){
        int j=(i+1)%3,k=(i+2)%3;
        for(float s:{-1.f,1.f}){
            V center=c+axes[i]*s;
            V a=body[j],b=body[k];
            quadFacing(m,center-a-b,center+a-b,center+a+b,center-a+b,axes[i]*s,p);
            for(float t:{-1.f,1.f}){
                V base=c+body[i]*s+body[j]*t;
                V d0=base+lip[i]*s,d1=base+lip[j]*t;
                quadFacing(m,d0-b,d0+b,d1+b,d1-b,lip[i]*s+lip[j]*t,p);
            }
        }
    }
    for(float sx:{-1.f,1.f})for(float sy:{-1.f,1.f})for(float sz:{-1.f,1.f}){
        V d=body[0]*sx+body[1]*sy+body[2]*sz;
        V a=c+d+lip[0]*sx,b=c+d+lip[1]*sy,e=c+d+lip[2]*sz;
        if(dot(cross(b-a,e-a),d)<0)m.tri(a,e,b,p);
        else m.tri(a,b,e,p);
    }
}

void roundedBox(Mesh& m,V c,V full,float r,Paint p){
    cushion(m,c,east*(full.x*.5f),north*(full.y*.5f),up*(full.z*.5f),r,p);
}

// Local x runs to the viewer's right. On the floor v points north. Positive
// depth always points out of the mounting surface and toward its viewer.
struct Face {
    V origin,n,u,v;
    Face(V c,V normal):origin(c),n(unit(normal)),u(unit(cross(up,n),east)),v(cross(n,u)){}
    Face(V c,V normal,V horizontal):origin(c),n(unit(normal)),u(unit(horizontal)),v(cross(n,u)){}
    V at(float x,float y,float d=0)const{return origin+u*x+v*y+n*d;}
    Face offset(float x,float y,float d=0)const{return {at(x,y,d),n,u};}
    void patch(Mesh& m,float x,float y,float d,float w,float h,Paint p)const{
        panel(m,at(x,y,d),u*(w*.5f),v*(h*.5f),p);
    }
    void box(Mesh& m,float x,float y,float d,float w,float h,float thickness,Paint p,float r=0)const{
        if(r>0)cushion(m,at(x,y,d),u*(w*.5f),v*(h*.5f),n*(thickness*.5f),r,p);
        else m.obox(at(x,y,d),u*(w*.5f),v*(h*.5f),n*(thickness*.5f),p);
    }
    void disc(Mesh& m,float x,float y,float d,float radius,Paint paint,int sides=24)const{
        V c=at(x,y,d),old=c+u*radius;
        for(int j=1;j<=sides;j++){
            float a=tau*j/sides;
            V next=c+(u*std::cos(a)+v*std::sin(a))*radius;
            m.tri(c,old,next,paint);old=next;
        }
    }
};

void cable(Mesh& m,V a,V b,float sag,float gauge,Paint p,int count=12){
    V old=a;
    for(int i=1;i<=count;i++){
        float t=float(i)/count;
        V q=mix(a,b,t)-up*(4*t*(1-t)*sag);
        m.line(old,q,gauge,p,6);
        old=q;
    }
}

// Condensed sign painter's alphabet. Consecutive pen positions use a 0–6,
// 0–9 grid. White space separates strokes, allowing the same lettering to be
// cut into a fight placard, screened on canvas or suspended behind a scoreboard.
const char* glyph(char code){
    static const char* alphabet[]={
        "001829495860 1454", // A
        "00095968665505 5564615000", // B
        "6859190801105061", // C
        "00094968614000", // D
        "69090060 0545", // E
        "690900 0545", // F
        "68591908011050616434", // G
        "0009 6069 0565", // H
        "0060 3039 0969", // I
        "1969 5951401001", // J
        "0009 690460", // K
        "090060", // L
        "0009356960", // M
        "00096069", // N
        "105061685919080110", // O
        "00095968665505", // P
        "105061685919080110 3360", // Q
        "00095968665505 3560", // R
        "685919080615546361501001", // S
        "0969 3930", // T
        "090110506169", // U
        "093069", // V
        "0910345069", // W
        "0960 0069", // X
        "093569 3530", // Y
        "09690060", // Z
        "105061685919080110 0168", // 0
        "183930 1050", // 1
        "081959686655040060", // 2
        "08195968665525 556461501001", // 3
        "590464 5950", // 4
        "690905556461501001", // 5
        "6859190801105061645505", // 6
        "096920", // 7
        "155566685919080615 1504011050616455", // 8
        "0110506168591908061565", // 9
    };
    if(code>='A'&&code<='Z')return alphabet[code-'A'];
    if(code>='0'&&code<='9')return alphabet[26+code-'0'];
    if(code=='-')return "1555";
    if(code=='/')return "0069";
    return "";
}

void text(Mesh& m,const Face& f,const char* title,float width,float height,Paint paint,
          float weight=1.17f,float italic=0){
    int count=int(std::strlen(title));
    if(!count)return;
    float step=width/(count*9-3),dy=height/9.f,radius=weight*.5f*std::min(step,dy);
    for(int i=0;i<count;i++){
        auto point=[&](const char* a){
            return f.at(step*(i*9+(a[0]-'0'))-width*.5f+italic*dy*(a[1]-'4'),
                        dy*((a[1]-'0')-4.5f));
        };
        const char* path=glyph(title[i]);
        while(*path){
            if(*path==' '){path++;continue;}
            V a=point(path);path+=2;
            while(*path && *path!=' '){
                V b=point(path);path+=2;
                V dir=unit(b-a,f.u),w=cross(dir,f.n)*radius;
                V p=a-dir*radius,q=b+dir*radius;
                if(len2(a-b)>.00000001f)m.quad(p+w,q+w,q-w,p-w,paint);
                a=b;
            }
        }
    }
}

void sign(Mesh& m,const Face& f,float width,float height,const char* title,Paint plate,Paint letters){
    f.box(m,0,0,0,width,height,.052f,plate,.015f);
    for(float side:{-1.f,1.f}){
        f.patch(m,0,side*(height*.5f-.033f),.027f,width-.064f,.012f,letters);
        f.patch(m,side*(width*.5f-.039f),0,.027f,.012f,height-.075f,letters);
    }
    float span=std::min(width*.83f,height*.59f*float(std::strlen(title)));
    text(m,f.offset(0,0,.029f),title,span,height*.54f,letters,1.37f,.052f);
}

// The three staggered bars form the tide crest repeated on the corner pads,
// wall plaque and mat. Deliberate gaps keep its shape at a distance.
void crest(Mesh& m,const Face& f,float size,Paint p){
    int samples=size<.1f?7:13;
    for(int j=-1;j<=1;j++){
        V prev=f.at(-size*.48f,size*(.22f*j-.065f));
        for(int i=1;i<=samples;i++){
            float t=float(i)/samples;
            V next=f.at(size*(.96f*t-.48f),size*(.22f*j-.065f*std::cos(t*pi*3)));
            V h=f.v*(.069f*size);
            m.quad(prev-h,next-h,next+h,prev+h,p);
            prev=next;
        }
    }
}

void portCrownLogo(Mesh& m,const Face& f,Paint ink,float scale){
    auto point=[&](float x,float y){return f.at(x*scale,y*scale);};
    V a=point(-.43f,-.24f),b=point(.43f,-.24f);
    m.quad(a,b,point(.47f,-.03f),point(-.47f,-.03f),ink);
    m.tri(point(-.47f,-.035f),point(-.14f,-.035f),point(-.57f,.283f),ink);
    m.tri(point(-.262f,-.035f),point(.262f,-.035f),point(0,.43f),ink);
    m.tri(point(.14f,-.035f),point(.47f,-.035f),point(.57f,.283f),ink);
    f.patch(m,0,-.346f*scale,0,.829f*scale,.078f*scale,ink);
}

struct Kit {
    Paint mat,stencil,apron,corner,rope;
    const char* brand;
    Venue owner;
};

Kit kit(Venue venue){
    switch(venue){
    case Venue::Gym:
        return {{0x365c59,0,.22f,Material::Canvas},{0xc4b897,0,.13f,Material::Canvas},
                {0x365c57,0,.19f,Material::Fabric},{0xd7be95,0,.18f,Material::Fabric},
                {0xc6b18e,0,.17f,Material::Canvas},"TIDEWAY",venue};
    case Venue::Garage:
        return {{0x69696a,0,.18f,Material::Canvas},{0xc1a165,0,.18f,Material::Canvas},
                {0x28272a,0,.14f,Material::Fabric},charcoal,canvas,"PIER 9",venue};
    case Venue::Rooftop:
        return {{0x3f5466,0,.69f,Material::Canvas},{0x89b2ba,0,.57f,Material::Canvas},
                {0x1f2c44,0,.57f,Material::Fabric},charcoal,cream,"HIGHLINE",venue};
    default:
        return {{0x344576,0,.2f,Material::Canvas},{0xc1ab75,0,.2f,Material::Canvas},
                {0x141626,0,.27f,Material::Fabric},cream,cream,"PORT CROWN",venue};
    }
}

#include "RingCanvas.inl"
#include "TidewayPatina.inl"

void emblem(Mesh& m,const Face& f,Venue owner,float size,Paint dye){
    if(owner==Venue::Gym)crest(m,f,size,dye);
    else if(owner==Venue::Arena)portCrownLogo(m,f,dye,size*.85f);
    else if(owner==Venue::Garage){
        for(int j=-1;j<=1;j++){
            panel(m,f.at(j*.278f*size,0),f.u*(size*.083f),f.v*(size*.31f)-f.u*(size*.092f),dye);
        }
    }else{
        for(int j=-1;j<=1;j++){
            float lift=j==0?.44f:.243f;
            panel(m,f.at(j*.293f*size,(lift-.41f)*size),f.u*(size*.081f),f.v*(size*lift),dye);
        }
    }
}

void laurels(Mesh& m,const Face& f,Paint dye){
    for(float side:{-1.f,1.f}){
        V last=f.at(.351f*side,-1.589f);
        for(int j=0;j<22;j++){
            float t=j/21.f;
            float a=mix(-1.296f,.939f,t);
            V dir=f.u*(std::cos(a)*side)+f.v*std::sin(a);
            V tangent=f.v*std::cos(a)-f.u*(std::sin(a)*side);
            V root=f.origin+dir*(1.609f+.035f*t);
            V w=dir*.011f;
            m.quad(last-w,root-w,root+w,last+w,dye);
            for(float s:{-1.f,1.f}){
                V end=root+dir*(.133f*s)+tangent*(.147f+.04f*t);
                V waist=(root+end)*.5f,vein=dir*.028f-tangent*(s*.031f);
                m.quad(root,waist-vein,end,waist+vein,dye);
            }
            last=root;
        }
    }
}

void centerPrint(Mesh& m,const Face& f,const Kit& colors){
    Paint dye=colors.stencil;
    if(colors.owner==Venue::Gym){
        m.ring(f.origin,1.532f,.03f,dye,128);
        m.ring(f.origin,1.448f,.014f,dye,128);
        crest(m,f.offset(0,.55f),.88f,dye);
        tidewear::wordmark(m,f.offset(0,-.082f),2.28f,.451f,dye);
        text(m,f.offset(0,-.59f),"YOKOHAMA",1.86f,.213f,dye,1.59f,.129f);
    }else if(colors.owner==Venue::Garage){
        // Local promoters hand-stencilled the first mat from parking paint.
        Paint warning{0xa75943,0,.16f,Material::Canvas};
        text(m,f.offset(0,.041f),colors.brand,2.267f,.613f,dye,2.08f,.173f);
        for(float s:{-1.f,1.f}){
            f.patch(m,0,s*.548f,0,3.96f,.071f,dye);
            f.patch(m,0,s*.653f,0,3.96f,.022f,tint(dye,.84f));
            for(int j=0;j<3;j++){
                V c=f.at(s*(1.387f+j*.213f),.024f);
                panel(m,c,f.u*.059f,f.v*.352f+f.u*(s*.101f),warning);
            }
        }
    }else if(colors.owner==Venue::Rooftop){
        // The sign's slanted lettering and the bridge cables outside share
        // the same angle. The two inks pick up the banks of colored lights.
        Paint redInk{0xac617c,0,.56f,Material::Canvas};
        text(m,f.offset(0,-.079f),colors.brand,2.854f,.461f,dye,1.96f,.18f);
        for(int j=0;j<3;j++){
            f.patch(m,-.117f*j,-.481f-j*.119f,0,3.259f-.572f*j,.052f-j*.009f,j?redInk:dye);
        }
        f.patch(m,.038f,.338f,0,3.279f,.046f,dye);
        for(float s:{-1.f,1.f}){
            f.patch(m,s*.619f,.727f,0,.057f,.749f,dye);
            for(int j=0;j<6;j++){
                V a=f.at(s*.619f,.994f-.069f*j,.00019f);
                V b=f.at(s*(1.507f-.143f*j),.357f,.00019f);
                V d=f.u*.014f;
                m.quad(a-d,b-d,b+d,a+d,redInk);
                if(j<4){
                    b=f.at(s*(.051f+.147f*j),.357f);
                    m.quad(a-d,b-d,b+d,a+d,dye);
                }
            }
        }
    }else{
        m.ring(f.origin,1.836f,.019f,dye,128);
        m.ring(f.origin,1.427f,.021f,tint(dye,.86f),128);
        laurels(m,f,dye);
        portCrownLogo(m,f.offset(0,.648f),dye,.756f);
        text(m,f.offset(0,-.046f),colors.brand,2.446f,.351f,dye,1.947f,.082f);
        text(m,f.offset(0,-.573f),"BAY ARENA",1.544f,.189f,dye,1.61f);
        for(int i=-1;i<=1;i++){
            V c=f.at(.229f*i,-.984f);
            float span=i==0?.113f:.068f;
            for(int j=0;j<5;j++){
                float a=tau*j/5;
                V tip=f.v*std::cos(a)+f.u*std::sin(a);
                V h=cross(tip,up)*(.288f*span),d=tip*(.369f*span);
                m.quad(c,c+d+h,c+tip*span,c+d-h,dye);
            }
        }
    }
}

void matPrinting(Mesh& m,const Kit& colors){
    Face f{{0,0,matZ+.00155f},up};
    Paint dye=colors.stencil;
    centerPrint(m,f,colors);
    for(V n:{north,east,-north,-east}){
        V u=cross(up,n);
        V c=f.origin+n*3.51f;
        if(colors.owner==Venue::Garage){
            for(int j=-9;j<=9;j++){
                V p=c+u*(j*.363f);
                panel(m,p,u*.116f,n*.092f+u*.069f,tint(dye,.97f));
            }
        }else if(colors.owner==Venue::Rooftop){
            Paint accent=n.x+n.y>0?dye:Paint{0xac617c,0,.56f,Material::Canvas};
            panel(m,c,u*3.48f,n*.013f,accent);
            for(float s:{-1.f,1.f}){
                panel(m,c+u*(s*2.533f)-n*.096f,u*.871f,n*.023f,accent);
            }
        }else{
            panel(m,c,u*3.48f,n*.021f,dye);
            panel(m,c+n*.119f,u*3.607f,n*.009f,tint(dye,.87f));
            if(colors.owner==Venue::Arena){
                Face cornerMark{c+u*3.119f-n*.391f,up,unit(n-u)};
                emblem(m,cornerMark,colors.owner,.445f,dye);
            }else for(int j=0;j<4;j++){
                V p=c+u*(2.68f+j*.179f)-n*.17f;
                panel(m,p,u*.046f,u*.087f-n*.103f,dye);
            }
        }
        if(colors.owner==Venue::Gym){ringcloth::hem(m,n,u,c,colors.mat);continue;}
        panel(m,c+n*.465f,u*3.93f,n*.011f,tint(colors.mat,.68f));
        for(int k=-57;k<=57;k++){
            V seam=c+n*.485f+u*(k*.068f);
            panel(m,seam,u*.014f,n*.0028f,dye);
        }
    }
    if(colors.owner==Venue::Gym){
        ringcloth::scuffs(m,colors.mat);
        tidewear::pivotMarks(m,colors.mat);
        return;
    }
    // Thin arc-shaped scuffs and flecks of lifted screen print are biased to the
    // turning circles. Fresh tournament canvas has far fewer marks.
    Rand random{0x9b831a2+uint32_t(colors.owner)*281};
    int count=colors.owner==Venue::Arena?140:840;
    for(int i=0;i<count;i++){
        float a=random.real(0,tau),r=random.real(.09f,3.82f);
        if(i%3==0)r=random.real(1.06f,1.91f);
        V dir=radial(a),tangent=cross(up,dir);
        V p=dir*r+up*(matZ+.0026f+(i%5)*.00014f);
        float w=random.real(.001f,.012f),length=random.real(.005f,.152f);
        float slope=random.real(-.49f,.49f);
        V u=(tangent+dir*slope)*length;
        Paint ink=tint(colors.mat,random.real(.84f,1.11f));
        V tip=p+u-dir*(length*length*1.07f);
        m.quad(p-u,p-dir*w,tip,p+dir*w,ink);
    }
}

void apron(Mesh& m,V n,Kit colors,int cornerIndex){
    auto first=m.v.size();
    Face f{n*4.112f,n};
    auto at=[&](int j,float t){
        float x=4.065f*(j/48.f-1);
        float fold=std::sin(x*14.2f+cornerIndex*.5f)*.013f+std::cos(x*24.4f+1.1f)*.008f;
        float z=.052f+.46f*t+.009f*(1-t)*std::cos(x*3.1f);
        float depth=.033f+fold*(1-t)+.012f*std::sin(pi*t);
        if(colors.owner==Venue::Gym){
            // The stretched centre takes the ink directly without a rigid plaque.
            float loose=smooth((std::abs(x)-1.299f)*4.9f);
            depth=mix(.073f+.0038f*std::sin(x*8.f-t*5.f),depth,loose);
        }
        return f.at(x,z,depth);
    };
    for(int j=0;j<96;j++){
        for(int k=0;k<3;k++){
            float y0=k/3.f,y1=(k+1)/3.f;
            m.quad(at(j,y0),at(j+1,y0),at(j+1,y1),at(j,y1),colors.apron);
        }
        if(j%6==0){
            V snap=at(j,1);
            m.tube(snap,snap+n*.014f,.016f,.016f,aluminum,8,true);
        }
    }
    f.box(m,0,.51f,.037f,8.16f,.049f,.043f,colors.apron,.009f);
    if(colors.owner==Venue::Gym){
        tidewear::wordmark(m,f.offset(0,.27f,.08f),1.92f,.217f,colors.stencil);
    }else{
        f.box(m,0,.279f,.069f,2.72f,.345f,.016f,tint(colors.apron,.83f));
        text(m,f.offset(0,.27f,.08f),colors.brand,1.94f,.194f,colors.stencil,1.55f,.107f);
    }
    for(float sign:{-1.f,1.f}){
        emblem(m,f.offset(sign*1.161f,.27f,.08f),colors.owner,.25f,colors.stencil);
        for(int j=0;j<4;j++){
            float x=sign*(1.59f+j*.661f);
            f.box(m,x,.248f,.059f,.058f,.44f,.022f,black);
            f.box(m,x,.305f,.073f,.072f,.069f,.018f,steel);
            f.box(m,x,.305f,.084f,.042f,.031f,.012f,charcoal);
        }
    }
    if(colors.owner==Venue::Gym){
        ringcloth::skirt(m,f,first,cornerIndex,at);
        tidewear::hemWear(m,f,colors.apron,cornerIndex);
    }
}

void corner(Mesh& m,float sx,float sy,Kit colors){
    V post{sx*4.014f,sy*4.014f};
    V inward=unit(-post),side=cross(up,inward);
    Paint cover=(sx==sy?(sx>0?deepBlue:scarlet):colors.corner).as(Material::Leather);
    m.tube(post+up*.015f,post+up*2.112f,.083f,.083f,iron,18,true);
    m.tube(post+up*2.109f,post+up*2.149f,.092f,.092f,steel,18,true);
    m.tube(post+up*.628f,post+up*.708f,.131f,.131f,steel,16,true);
    Face cornerFace{post+inward*.26f,inward};
    cornerFace.box(m,0,1.506f,0,.416f,1.25f,.224f,cover,.07f);
    if(colors.owner==Venue::Gym)tidewear::pad(m,cornerFace,cover,sx,sy);
    for(float s:{-1.f,1.f}){
        V a=cornerFace.at(s*.169f,.956f,.076f);
        m.line(a,a+up*1.1f,.006f,tint(cover,.61f),5);
        for(int k=0;k<3;k++){
            V eyelet=post+inward*.123f+side*(s*.18f)+up*(1.051f+k*.45f);
            m.line(eyelet,eyelet+inward*.195f,.016f,charcoal,5);
            m.tube(eyelet,post+up*(1.051f+k*.45f),.025f,.025f,iron,5,false);
        }
    }
    cornerFace.box(m,0,1.768f,.115f,.241f,.21f,.008f,cream);
    emblem(m,cornerFace.offset(0,1.768f,.121f),colors.owner,.178f,iron);
    cornerFace.patch(m,0,1.132f,.114f,.221f,.035f,tint(cover,.69f));
    for(int j=0;j<4;j++){
        V a=post+up*(1.007f+j*.331f);
        m.tube(a-up*.036f,a+up*.036f,.089f,.089f,steel,12,false);
        for(V axis:{east*(-sx),north*(-sy)}){
            V hook=a+axis*.226f;
            m.line(a,hook,.024f,iron,8);
            m.tube(hook,hook+axis*.24f,.043f,.043f,cover,8,true);
        }
    }
}

void ring(Hall& hall){
    Mesh& m=hall.fixed;
    Kit colors=kit(hall.venue);
    hall.solid({0,0,matZ*.5f},{8.31f,8.31f,matZ});
    roundedBox(m,{0,0,.267f},{8.18f,8.18f,.47f},.026f,iron);
    if(colors.owner==Venue::Gym)tidewear::deck(m,colors.mat);
    else roundedBox(m,{0,0,matZ-.053f},{8.27f,8.27f,.106f},.032f,colors.mat);
    matPrinting(m,colors);
    int side=0;
    for(V n:{north,east,-north,-east})apron(m,n,colors,side++);
    for(float sx:{-1.f,1.f})for(float sy:{-1.f,1.f})corner(m,sx,sy,colors);
    for(int i=0;i<3;i++){
        float h=(3-i)*.19f;
        V p{1.88f,4.31f+i*.304f,h*.5f};
        roundedBox(m,p,{1.02f,.3f,h},.012f,iron);
        roundedBox(m,p+up*(h*.5f),{1.064f,.311f,.022f},.005f,charcoal);
        m.box(p+up*(h*.5f)+north*.154f,{1.04f,.003f,.016f},tape);
    }
    hall.solid({1.88f,4.621f,.29f},{1.08f,.94f,.58f});
}

void ropes(Mesh& m,Venue venue,V eye,bool match){
    Kit colors=kit(venue);
    for(V n:{north,east,-north,-east}){
        // At ringside the foreground set is removed, including its spacers.
        // Walking around the gym keeps all four sets visible.
        if(match && dot(eye,n)>ringHalf-.31f)continue;
        V tangent=cross(up,n);
        auto at=[&](float t,int k){
            float sag=(.049f-.006f*k)*4*t*(1-t);
            return n*4.014f+tangent*(7.17f*(t-.5f))+up*(1.007f+.331f*k-sag);
        };
        for(int k=0;k<4;k++){
            Paint p=k==3?scarlet:k==0?deepBlue:colors.rope;
            if(venue==Venue::Gym){tidewear::winding(m,n,k,p,at);continue;}
            if(venue==Venue::Arena)p=k==0||k==2?charcoal:cream;
            if(venue==Venue::Garage)p=k==1||k==2?tint(canvas,.82f):charcoal;
            for(int j=0;j<12;j++){
                V a=at(j/12.f,k),b=at((j+1)/12.f,k);
                m.line(a,b,.021f,p,10);
                if(j%3==1)m.line(a,mix(a,b,.139f),.0229f,tint(p,.78f),10);
            }
        }
        for(float t:{.273f,.727f}){
            if(venue==Venue::Gym){tidewear::spacer(m,n,t,colors.rope,at);continue;}
            V a=at(t,0)-up*.037f,b=at(t,3)+up*.037f;
            bar(m,a,b,.044f,.052f,colors.rope,n);
            for(int j=0;j<4;j++){
                V p=at(t,j);
                m.obox(p,tangent*.036f,n*.028f,up*.031f,colors.rope);
                m.line(p-n*.029f-up*.014f,p-n*.029f+up*.014f,.01f,iron,5);
            }
        }
    }
}

void bolt(Mesh& m,V p,V n,float r,Paint finish=steel){
    m.tube(p,p+n*(r*.45f),r,r*.91f,finish,6,true);
}

void girder(Mesh& m,V a,V b,V across,float width,float height,Paint finish){
    V center=(a+b)*.5f,half=(b-a)*.5f;
    V u=unit(across),v=unit(cross(u,half));
    m.obox(center,half,u*(width*.084f),v*(height*.5f),finish);
    for(float side:{-1.f,1.f}){
        m.obox(center+v*(height*side*.453f),half,u*(width*.5f),v*(height*.047f),finish);
    }
}

void handrail(Mesh& m,V a,V b,float height,int bays,Paint paint,bool mesh=false){
    for(int i=0;i<=bays;i++){
        V p=mix(a,b,i/float(bays));
        m.tube(p,p+up*height,.033f,.033f,paint,8,false);
        m.tube(p,p+up*.089f,.067f,.057f,steel,8,true);
    }
    for(float k:{.17f,.54f,1.f}){
        m.line(a+up*(height*k),b+up*(height*k),k==1?.041f:.021f,paint,8);
    }
    if(mesh){
        V u=unit(b-a),n=unit(cross(up,u));
        float span=len(b-a),h=height*.81f;
        for(float s:{1.f,-1.f}){
            for(float x=-h;x<span;x+=.116f){
                float x0=std::max(0.f,x),x1=std::min(span,x+h);
                if(x1-x0<.001f)continue;
                float z0=(s>0?x0-x:h-x0+x)+.177f*height;
                float z1=(s>0?x1-x:h-x1+x)+.177f*height;
                V p=a+u*x0+up*z0+n*(.003f*s),q=a+u*x1+up*z1+n*(.003f*s);
                V w=(up-u*s)*.0029f;
                m.quad(p-w,p+w,q+w,q-w,paint);
            }
        }
    }
}

void lampShade(Hall& hall,V bulb,float length,float scale,Paint color,float power){
    Mesh& m=hall.fixed;
    V mount=bulb+up*length;
    m.line(mount,bulb,.011f*scale,charcoal,6);
    m.tube(mount-up*.12f,mount,.092f,.103f,iron,10,true);
    m.tube(bulb+up*(.14f*scale),bulb+up*(.42f*scale),.089f*scale,.072f*scale,steel,12,true);
    m.tube(bulb,bulb+up*(.22f*scale),.318f*scale,.111f*scale,enamel,24,false);
    m.tube(bulb+up*(.01f*scale),bulb+up*(.034f*scale),.325f*scale,.326f*scale,steel,24,false);
    m.tube(bulb,bulb+up*(.018f*scale),.294f*scale,.294f*scale,cream,24,true);
    m.ball(bulb-up*.013f,{.114f*scale,.114f*scale,.074f*scale},color,12,5);
    if(power>0)light(hall,bulb-up*.13f,color,7.15f*scale,power);
}

void fluorescent(Hall& hall,V p,V along,float width,Paint color,float power){
    Mesh& m=hall.fixed;
    V u=unit(along),n=cross(up,u);
    cushion(m,p+up*.111f,u*(width*.52f),n*.17f,up*.052f,.023f,iron);
    m.obox(p+up*.047f,u*(width*.5f),n*.156f,up*.024f,cream);
    for(float side:{-1.f,1.f}){
        V c=p+n*(.072f*side);
        m.tube(c-u*(width*.49f),c+u*(width*.49f),.027f,.027f,color,10,false);
        m.obox(p+u*(width*.487f*side),u*.042f,n*.167f,up*.057f,steel);
    }
    if(power>0)light(hall,p-up*.097f,color,6.67f,power);
}

void wallsOfGlass(Mesh& m,const Face& f,float span,float base,float top,int bays,bool openSky){
    float h=top-base,w=span/bays;
    int rows=std::max(3,int(h/.92f));
    f.box(m,0,base-.09f,.06f,span,.18f,.43f,concrete,.013f);
    f.box(m,0,top+.12f,-.077f,span,.24f,.34f,iron);
    for(int j=0;j<=bays;j++){
        float x=-span*.5f+w*j;
        f.box(m,x,(base+top)*.5f,-.075f,.21f,h,.37f,concrete);
        f.box(m,x,(base+top)*.5f,.118f,.254f,h,.049f,enamel);
        for(float z:{base+.24f,top-.24f}){
            f.box(m,x,z,.149f,.29f,.267f,.045f,iron);
            for(float t:{-1.f,1.f})bolt(m,f.at(x+t*.078f,z,.174f),f.n,.026f);
        }
    }
    for(int i=0;i<bays;i++){
        float x=-span*.5f+w*(i+.5f),inner=w-.21f,cell=inner/5;
        for(int j=0;j<=rows;j++){
            f.box(m,x,base+h*j/rows,.015f,inner,.061f,.099f,iron);
        }
        for(int k=0;k<=5;k++){
            f.box(m,x+(k-2.5f)*cell,(base+top)*.5f,.01f,.043f,h,.089f,iron);
        }
        for(int row=0;row<rows;row++)for(int k=0;k<5;k++){
            int index=i*7+k*3+row*13;
            float x0=x+(k-2)*cell,z=base+h*(row+.5f)/rows;
            if(!openSky || (row==0 && index%5==0)){
                Paint pane=tint(glass,.88f+(index%5)*.069f);
                f.patch(m,x0,z,-.017f,cell,h/rows,pane);
            }
            if(row==1 && k==(i*3)%5){
                V hinge=f.at(x0,z+h*.5f/rows,.034f);
                V lower=hinge-f.v*(h*.88f/rows)+f.n*.31f;
                V axis=f.u*(cell*.46f);
                m.line(hinge+axis,lower+axis,.022f,steel,5);
                m.line(hinge-axis,lower-axis,.022f,steel,5);
                m.line(lower-axis,lower+axis,.019f,steel,5);
                m.line(lower+axis,f.at(x0+cell*.46f,z,.014f),.013f,steel,5);
            }
        }
    }
}

void gymFloor(Mesh& m){
    panel(m,{0,0,-.007f},east*8.15f,north*9.05f,walnut);
    Rand random{181104};
    constexpr float board=.16666667f;
    for(int i=0;i<108;i++){
        float y=-9+board*(i+.5f);
        float x=-8.02f;
        while(x<8){
            float span=random.real(1.41f,2.89f);
            if(x< -8)span=random.real(.43f,2.69f);
            if(8-x<span+.41f)span=8-x;
            V center{x+span*.5f,y};
            Paint floor=tint(Paint{0x906748,0,.36f,Material::Wood},random.real(.88f,1.09f));
            panel(m,center,east*(span*.5f-.0017f),north*(board*.5f-.0014f),floor);
            if(std::abs(y)>4 || std::abs(x)>4){
                for(float side:{-1.f,1.f}){
                    V head=center+V{span*.5f-.069f,side*.047f,.0009f};
                    panel(m,head,east*.0037f,north*.0037f,iron);
                }
            }
            x+=span;
        }
    }
    // Rubber underlay on each training lane sits flush enough to walk across.
    for(float side:{-1.f,1.f}){
        for(int i=0;i<3;i++)for(int j=0;j<12;j++){
            if(side>0 && j<4)continue;
            V p{side*(4.97f+i*1.03f),-5.4f+j*1.035f,.008f};
            Paint tile=tint(Paint{0x393e3e,0,.13f,Material::Rubber},.97f+.021f*((i+j*3)%4));
            panel(m,p,east*.513f,north*.515f,tile);
        }
        panel(m,{side*4.55f,side>0?2.365f:.286f,.012f},east*.018f,north*(side>0?4.01f:6.11f),tape);
    }
}

void gymWalls(Hall& hall){
    Mesh& m=hall.fixed;
    constexpr Paint brick{0x98573d,0,.16f,Material::Brick};
    constexpr Paint plaster{0xb6ad93,0,.19f,Material::Concrete};
    for(V n:{-north,east,-east,north}){
        bool longWall=n.x!=0;
        float span=longWall?18:16,wall=longWall?8:9;
        Face f{-n*wall,n};
        V boxSize=longWall?V{.32f,span+.32f,9.2f}:V{span+.32f,.32f,9.2f};
        hall.solid(f.at(0,4.58f,-.16f),boxSize);
        float base=n.x>.5f?3.17f:4.77f;
        f.box(m,0,base*.5f,-.15f,span,base,.3f,brick);
        f.box(m,0,.75f,.011f,span,1.5f,.051f,plaster);
        f.box(m,0,.575f,.048f,span,1.15f,.042f,tint(enamel,1.09f));
        f.box(m,0,1.177f,.057f,span,.054f,.06f,oxide);
        f.box(m,0,.081f,.066f,span,.162f,.081f,walnut);
        wallsOfGlass(m,f,span,base,8.83f,4,n.x>-.5f);
        if(!longWall){
            m.tri(f.at(-8.24f,9.05f),f.at(8.24f,9.05f),f.at(0,10.76f),plaster);
        }
        for(int i=-1;i<=1;i++){
            float x=i*span*.25f;
            if(n.y>.5f && i==0)continue;
            if(n.y<0 && i==0)continue;
            f.box(m,x,base*.5f,.064f,.25f,base,.16f,concrete);
            f.box(m,x,base*.5f,.156f,.159f,base,.043f,iron);
            for(float z:{.14f,1.26f,base-.311f})bolt(m,f.at(x,z,.177f),n,.033f);
        }
        for(int k=0;k<2;k++){
            V a=f.at(-span*.5f,base-.31f-.093f*k,.196f);
            m.line(a,a+f.u*span,.033f,steel,7);
        }
        for(int k=-4;k<=4;k++)f.box(m,k*span*.106f,base-.362f,.207f,.061f,.21f,.068f,iron);
        for(int i=-1;i<=1;i+=2){
            V c=f.at(i*span*.451f,0,.22f);
            m.tube(c,c+up*(base-.31f),.061f,.061f,steel,10,false);
            for(float z:{.41f,1.84f,base-.52f}){
                m.tube(c+up*z,c+up*(z+.089f),.073f,.073f,iron,10,true);
            }
        }
    }
}

void gymRoof(Hall& hall){
    Mesh& m=hall.fixed;
    for(float side:{-1.f,1.f}){
        V ridge{0,0,10.72f},edge{side*8.33f,0,9.02f};
        V dir=edge-ridge;
        panel(m,(ridge+edge)*.5f,north*9.21f,dir*.5f,{0x535556,0,.25f,Material::Metal});
        for(int i=1;i<=26;i++){
            V c=ridge+dir*(i/26.f)-up*.032f;
            m.box(c,{.059f,18.43f,.064f},tint(steel,.7f));
        }
        for(float t:{.14f,.39f,.64f,.91f}){
            V c=ridge+dir*t-up*.15f;
            girder(m,c-north*9.17f,c+north*9.17f,east,.148f,.208f,enamel);
        }
    }
    for(int j=-2;j<=2;j++){
        float y=4.39f*j;
        V beam{0,y,8.83f};
        girder(m,beam-east*8.2f,beam+east*8.2f,north,.174f,.25f,iron);
        for(float side:{-1.f,1.f}){
            girder(m,{0,y,10.32f},{7.86f*side,y,8.89f},north,.14f,.19f,iron);
            for(int i=0;i<6;i++){
                float x0=i*1.29f,x1=(i+1)*1.29f;
                float z0=8.91f+(i%2?1.36f-x0*.18f:0),z1=8.91f+(i%2?0:1.36f-x1*.18f);
                bar(m,{side*x0,y,z0},{side*x1,y,z1},.088f,.073f,iron,north);
                if(i==0 && side>0)continue;
                V plate{side*x0,y-.11f,z0};
                m.box(plate,{.23f,.024f,.22f},steel);
                bolt(m,plate-north*.012f,-north,.028f);
            }
        }
        V anchor{0,y,8.743f};
        if(j<2){
            cable(m,anchor,anchor+north*4.39f,.49f,.017f,black);
            cable(m,anchor+east*5,anchor+east*5+north*4.39f,.41f,.021f,black);
        }
        if(std::abs(j)<2){
            for(float side:{-1.f,1.f}){
                V bulb{side*3.63f,y,6.41f};
                lampShade(hall,bulb,2.38f,1.2f,white,1.57f);
            }
        }
    }
}

void gallery(Hall& hall){
    Mesh& m=hall.fixed;
    for(V normal:{-north,-east}){
        bool rear=normal.y<0;
        float length=rear?15.65f:15.81f,z=rear?4.22f:3.79f;
        Face f{rear?V{0,8.92f,0}:V{7.94f,-.56f,0},normal};
        f.box(m,0,z,.71f,length,.154f,1.42f,walnut);
        f.box(m,0,z+.082f,.71f,length,.038f,1.42f,steel);
        girder(m,f.at(-length*.5f,z-.13f,1.36f),f.at(length*.5f,z-.13f,1.36f),f.n,.147f,.24f,enamel);
        handrail(m,f.at(-length*.5f,z+.094f,1.34f),f.at(length*.5f,z+.094f,1.34f),
                 1.04f,14,iron,true);
        for(int i=-4;i<=4;i++){
            if(rear && std::abs(i)<2)continue;
            float x=i*1.843f;
            girder(m,f.at(x,z-.167f,.066f),f.at(x,z-.167f,1.39f),f.u,.116f,.16f,iron);
            bar(m,f.at(x,z-1.19f,.167f),f.at(x,z-.2f,1.32f),.094f,.12f,iron,f.u);
            f.box(m,x,z-1.07f,.161f,.22f,.41f,.072f,steel);
            bolt(m,f.at(x,z-1.21f,.201f),f.n,.033f);
        }
        if(rear){
            for(float side:{-1.f,1.f}){
                fluorescent(hall,f.at(4.23f*side,z-.32f,.73f),f.u,1.58f,white,1.62f);
            }
        }else{
            for(float side:{-1.f,1.f}){
                fluorescent(hall,f.at(4.12f*side,z-.33f,.79f),f.u,1.34f,amber,1.44f);
            }
        }
    }
    // A welded ladder to the old timekeeper's gallery.
    V foot{6.91f,7.52f};
    for(float x:{-.344f,.344f}){
        m.line(foot+east*x,foot+east*x+up*5.37f,.039f,steel,8);
    }
    for(int k=0;k<14;k++){
        V p=foot+up*(.235f+k*.291f);
        m.line(p-east*.345f,p+east*.345f,.023f,steel,7);
    }
    hall.solid(foot+up*2.21f,{.8f,.19f,4.42f});
}

void tidewayWall(Hall& hall){
    Mesh& m=hall.fixed;
    Face f{{0,8.8f,3.128f},-north};
    f.box(m,0,0,0,6.32f,1.64f,.127f,walnut,.038f);
    f.box(m,0,0,.074f,6.25f,1.573f,.065f,cream.as(Material::Metal),.019f);
    f.patch(m,0,0,.109f,6.16f,1.48f,enamel);
    tidewear::weatherboard(m,f,tint(enamel,.88f));
    for(float s:{-1.f,1.f}){
        for(float t:{-1.f,1.f})bolt(m,f.at(s*3.006f,t*.66f,.114f),f.n,.029f,bronze);
        crest(m,f.offset(s*2.562f,.147f,.119f),.555f,oxide);
        crest(m,f.offset(s*2.56f,.178f,.122f),.555f,cream);
        f.patch(m,s*2.251f,-.419f,.116f,1.012f,.046f,oxide);
        f.patch(m,s*2.251f,-.479f,.116f,1.012f,.012f,cream);
    }
    tidewear::wordmark(m,f.offset(.029f,.157f,.115f),4.17f,.718f,tint(oxide,.77f));
    tidewear::wordmark(m,f.offset(0,.19f,.119f),4.17f,.718f,cream);
    text(m,f.offset(0,-.423f,.119f),"YOKOHAMA FIGHT GYM",3.12f,.157f,canvas,1.67f);
    Rand wear{39284};
    for(int i=0;i<148;i++){
        float x=wear.real(-2.97f,2.97f),y=wear.real(-.67f,.62f);
        float w=wear.real(.006f,.055f);
        V p=f.at(x,y,.121f);
        m.tri(p,p+f.u*w+f.v*.003f,p+f.v*(w*.47f),i%2?enamel:walnut);
    }
    for(float side:{-1.f,1.f}){
        V bracket=f.at(side*2.12f,.88f,.21f);
        m.line(bracket+north*.461f,bracket-north*.32f,.032f,iron,6);
        f.box(m,side*2.735f,0,-.128f,.224f,1.05f,.141f,iron);
        m.tube(bracket-north*.32f-up*.027f,bracket-north*.32f+up*.091f,.166f,.087f,iron,14,true);
        m.tube(bracket-north*.32f-up*.036f,bracket-north*.32f-up*.021f,.129f,.129f,white,14,true);
        light(hall,bracket-north*.36f-up*.19f,amber,2.51f,.99f);
    }
}

void pennant(Mesh& m,const Face& f,float width,float height,Paint dye,const char* year){
    dye=dye.as(Material::Fabric);
    float half=width*.5f;
    Paint thread{0xd4ac69,0,.18f,Material::Fabric};
    m.tube(f.at(-half-.15f,0),f.at(half+.15f,0),.033f,.033f,bronze,9,true);
    for(float side:{-1.f,1.f}){
        V end=f.at(side*(half+.14f),0);
        m.ball(end,{.049f,.049f,.049f},gold,8,4);
        m.line(end-f.u*(side*.28f),end-f.u*(side*.28f)+up*.238f-f.n*.202f,.012f,bronze,5);
    }
    auto edge=[&](int i,float t){
        float x=i/18.f;
        float length=height*(1-.145f*std::abs(2*x-1));
        float fold=.032f*std::sin(x*31.416f+t*2.35f)*(.41f+t*.58f);
        return f.at(width*(x-.5f),-t*length,fold);
    };
    for(int i=0;i<18;i++){
        for(int k=0;k<8;k++){
            float a=k/8.f,b=(k+1)/8.f;
            m.quad(edge(i,a),edge(i,b),edge(i+1,b),edge(i+1,a),dye);
            if(k==7){
                V d=f.n*.009f;
                m.quad(edge(i,.978f)+d,edge(i,1)+d,edge(i+1,1)+d,edge(i+1,.978f)+d,thread);
            }
        }
        V p=edge(i,1);
        for(int j=0;j<3;j++){
            V t=mix(p,edge(i+1,1),j/3.f);
            m.line(t,t-up*(.041f+(j%2)*.013f),.0053f,thread,4);
        }
    }
    for(float side:{-1.f,1.f}){
        f.patch(m,side*(half-.047f),-height*.434f,.038f,.023f,height*.808f,thread);
    }
    f.patch(m,0,-height*.094f,.039f,width*.82f,.022f,thread);
    text(m,f.offset(0,-height*.18f,.042f),"PORT CUP",width*.741f,height*.061f,cream,1.42f);
    V medallion=f.at(0,-height*.38f,.042f);
    m.ring(medallion,width*.244f,.023f,thread,40,f.n);
    m.ring(medallion,width*.213f,.009f,thread,40,f.n);
    crest(m,f.offset(0,-height*.38f,.046f),width*.31f,thread);
    text(m,f.offset(0,-height*.569f,.042f),"CHAMPIONS",width*.761f,height*.058f,cream,1.47f);
    text(m,f.offset(0,-height*.711f,.042f),year,width*.639f,height*.107f,thread,1.87f);
    f.patch(m,0,-height*.812f,.039f,width*.56f,.023f,thread);
}

// Old two-colour screen prints. Draw the profile by its contour so that
// it still reads when the ring blocks the bottom half of the paper.
void fightBill(Mesh& m,const Face& wall,float width,float height,const char* event,int variant){
    static constexpr uint32_t ground[]={0xe0c99e,0xceb383,0xe1ceae,0xdec99e,0xe1cfb0};
    static constexpr uint32_t accent[]={0x91392b,0x225355,0x9d4028,0x3c5962,0x984230};
    static constexpr float lean[]={-.031f,.018f,-.009f,.044f,-.022f};
    int style=variant%5;
    Face f{wall.origin,wall.n,unit(wall.u+wall.v*lean[style])};
    Paint stock{ground[style],0,.13f,Material::Fabric};
    Paint ink{0x242325,0,.13f,Material::Fabric},second{accent[style],0,.11f,Material::Fabric};
    f.box(m,0,0,0,width,height,.008f,stock);
    auto panelAt=[&](float x,float y,float z,float w,float h,Paint p){
        f.patch(m,x*width,y*height,z,w*width,h*height,p);
    };
    auto radialPrint=[&](float x,float y,float radius,Paint p){
        f.disc(m,x*width,y*height,.006f,radius*width,p,24);
    };
    auto portrait=[&](float x,float scale,float side,Paint pigment,Paint highlight){
        bool crop=style==0||(style==1&&side<0);
        float tilt=crop?.04f:style==3?.21f:-.068f;
        auto pt=[&](float u,float v,float z=.0075f){
            float weight=smooth((v+.14f)*10.f);
            float shift=tilt*(v+.041f)*weight;
            return f.at((x+side*(u+shift)*scale)*width,(v+.024f-u*tilt*weight*.66f)*height,z);
        };
        // Shoulder, collar, neck, chin, upper lip, nose, brow and cut of the hair.
        struct Row {float h,back,front;};
        constexpr Row rows[]={
            {-.266f,-.344f,.246f},{-.188f,-.305f,.192f},{-.103f,-.114f,.054f},
            {-.047f,-.101f,.063f},{-.039f,-.117f,.146f},{.009f,-.159f,.161f},
            {.035f,-.177f,.149f},{.046f,-.182f,.202f},{.104f,-.189f,.145f},
            {.144f,-.184f,.151f},{.208f,-.131f,.108f},{.229f,-.066f,.027f}
        };
        for(int j=1;j<12;++j){
            const auto &a=rows[j-1],&b=rows[j];
            quadFacing(m,pt(a.back,a.h),pt(a.front,a.h),pt(b.front,b.h),pt(b.back,b.h),f.n,pigment);
        }
        float layer=.0076f;
        auto block=[&](float x0,float y0,float x1,float y1,float x2,float y2,float x3,float y3,Paint p){
            layer+=.0002f;
            quadFacing(m,pt(x0,y0,layer),pt(x1,y1,layer),pt(x2,y2,layer),pt(x3,y3,layer),f.n,p);
        };
        Paint shade=ringcloth::faded(pigment,highlight.color,.44f);
        if(crop){
            block(-.18f,.15f,-.13f,.239f,.083f,.223f,.142f,.153f,pigment);
            block(-.115f,.165f,-.056f,.186f,.118f,.162f,-.017f,.17f,shade);
        }else{
            block(-.14f,.121f,-.187f,.215f,-.097f,.196f,.061f,.146f,pigment);
            block(-.092f,.202f,.143f,.24f,.108f,.185f,.01f,.157f,pigment);
        }
        block(-.059f,.068f,-.023f,.087f,-.011f,.015f,-.049f,.029f,shade);
        block(.026f,.149f,.145f,.139f,.129f,.109f,.054f,.123f,shade);
        block(.057f,.054f,.118f,.077f,.184f,.049f,.112f,.037f,shade);
        block(.114f,.031f,.155f,.029f,.149f,.017f,.102f,.018f,highlight);
        block(-.104f,-.059f,-.074f,-.136f,.058f,-.107f,.041f,-.095f,shade);
        block(-.306f,-.227f,-.106f,-.151f,-.102f,-.128f,-.211f,-.158f,highlight);
        if(style==0||style==3){
            V mitten=pt(.282f,-.022f,.010f);
            f.disc(m,dot(mitten-f.origin,f.u),dot(mitten-f.origin,f.v),.010f,.103f*width,pigment,13);
            block(.193f,-.027f,.369f,-.068f,.284f,-.222f,.114f,-.217f,pigment);
            block(.161f,-.086f,.317f,-.13f,.308f,-.147f,.148f,-.106f,highlight);
        }
    };
    if(style==0 || style==3){
        radialPrint(style?.094f:-.069f,.036f,.353f,second);
        portrait(style?-.032f:.044f,1.f,style?-1.f:1.f,ink,stock);
    }else if(style==1){
        panelAt(0,0,.005f,.913f,.543f,second);
        radialPrint(.036f,.048f,.287f,tint(stock,.93f));
        portrait(-.192f,.73f,1,ink,stock);
        portrait(.199f,.76f,-1,ink,stock);
    }else if(style==2){
        panelAt(0,.016f,.005f,.913f,.523f,ink);
        for(int j=0;j<4;++j)panelAt(0,-.149f+j*.106f,.006f,.904f,.062f,second);
        portrait(-.079f,1.08f,1,stock,ink);
    }else{
        panelAt(-.19f,.012f,.005f,.52f,.524f,second);
        radialPrint(.12f,.067f,.272f,tint(second,.74f));
        portrait(.054f,.9f,1,ink,stock);
    }

    bool inverse=style==0||style==2||style==4;
    if(inverse)panelAt(0,.37f,.006f,.912f,.177f,style==4?second:ink);
    text(m,f.offset(0,height*.372f,.009f),event,width*.741f,height*.096f,inverse?stock:ink,2.04f,.128f);
    panelAt(0,-.277f,.009f,.895f,.021f,second);
    tidewear::wordmark(m,f.offset(0,-.362f*height,.009f),.721f*width,.082f*height,ink);
    panelAt(0,-.434f,.009f,.687f,.008f,ink);
    for(float s:{-1.f,1.f}){
        V p=f.at(s*width*.393f,height*.468f,.011f);
        panel(m,p,(f.u+f.v*(s*.17f))*(width*.083f),f.v*(height*.016f),tint(tape,.86f));
        V edge=f.at(s*.499f*width,-.497f*height,.0046f);
        V fold=edge-f.u*(s*width*(s>0?.089f:.034f));
        V tip=edge+f.v*(s>0?.049f:.019f)*height;
        if(s>0)m.tri(fold,edge,tip,tint(stock,.60f));else m.tri(edge,fold,tip,tint(stock,.60f));
    }
}

void clockFace(Mesh& m,const Face& f,float radius){
    m.tube(f.at(0,0,-.071f),f.at(0,0,.031f),radius,radius,iron,32,true);
    f.disc(m,0,0,.036f,radius*.931f,cream,40);
    for(int i=0;i<60;i++){
        V n=f.u*std::sin(i*pi/30)+f.v*std::cos(i*pi/30);
        float h=radius*(i%5?.039f:.081f);
        V p=f.at(0,0,.038f)+n*(.88f*radius-h);
        panel(m,p,n*h,cross(f.n,n)*(i%5?.0026f:.0063f),charcoal);
    }
    for(int i=0;i<3;i++){
        V d=f.u*std::sin(2.36f*i+2.81f)+f.v*std::cos(2.36f*i+2.81f);
        V p=f.at(0,0,.042f+.002f*i);
        m.line(p-d*radius*.081f,p+d*radius*(i==0?.48f:.756f),i==2?.0032f:.0064f,i==2?oxide:iron,5);
    }
    f.disc(m,0,0,.056f,.017f,bronze,12);
}

void wallArt(Hall& hall){
    Mesh& m=hall.fixed;
    tidewayWall(hall);
    const char* years[]={"2001","2006","2012","2017"};
    for(int j=0;j<4;j++){
        float x=(j<2?-1.f:1.f)*(j==0||j==3?5.737f:4.13f);
        pennant(m,Face{{x,7.381f,5.128f},-north},1.194f,2.62f,j%2?oxide:enamel,years[j]);
    }
    roundedBox(m,{0,8.943f,1.517f},{5.827f,.11f,1.018f},.018f,walnut);
    for(int i=0;i<5;i++){
        Face f{{(i-2)*1.18f,8.882f,1.517f},-north};
        const char* event=i%3==0?"PIER 9":i%3==1?"HIGHLINE":"PORT CUP";
        float y=i==1?.018f:i==4?-.016f:0.f;
        fightBill(m,f.offset(0,y),i%2?.661f:.69f,i%3?.923f:.891f,event,i);
    }
    clockFace(m,Face{{-3.5f,8.777f,2.018f},-north},.269f);
}

void drink(Mesh& m,V p,Paint brand){
    m.tube(p,p+up*.024f,.038f,.043f,black,12,true);
    m.tube(p+up*.024f,p+up*.162f,.043f,.042f,brand,12,false);
    m.tube(p+up*.162f,p+up*.191f,.042f,.026f,brand,12,false);
    m.tube(p+up*.191f,p+up*.211f,.026f,.025f,iron,12,true);
    m.tube(p+up*.211f,p+up*.228f,.013f,.009f,cream,9,true);
    for(float z:{.069f,.077f,.086f})m.tube(p+up*z,p+up*(z+.004f),.0435f,.0435f,cream,12,false);
}

void smoothLeather(Mesh& m,V center,V radii,Paint p,float heading){
    std::size_t start=m.v.size();
    m.ball(center,radii,p,12,8,heading);
    V x=right(heading),y=fwd(heading);
    for(std::size_t i=start;i<m.v.size();i++){
        auto& vert=m.v[i];
        V d=vert.p-center;
        vert.n=unit(x*(dot(d,x)/sq(radii.x))+y*(dot(d,y)/sq(radii.y))+up*(d.z/sq(radii.z)));
    }
}

void glove(Mesh& m,const Face& f,float handedness,Paint leather){
    // Short split cuff, thumb, thumb welting and a round padded knuckle.
    auto bulb=[&](float x,float y,float d,V radii,Paint p){
        smoothLeather(m,f.at(x,y,d),radii,p,yaw(f.n));
    };
    f.box(m,0,.101f,0,.139f,.129f,.102f,tint(leather,.84f),.024f);
    f.box(m,0,.113f,.014f,.15f,.057f,.117f,black,.01f);
    f.patch(m,0,.112f,.075f,.076f,.036f,cream);
    crest(m,f.offset(0,.115f,.077f),.042f,iron);
    bulb(0,.023f,0,{.084f,.071f,.083f},leather);
    bulb(handedness*.067f,-.006f,.053f,{.037f,.044f,.068f},tint(leather,.895f));
    bulb(-handedness*.009f,-.052f,.009f,{.091f,.092f,.092f},leather);
    for(int i=0;i<7;i++){
        float a=pi*(i/7.f-.5f),b=pi*((i+1)/7.f-.5f);
        V p=f.at(.076f*std::sin(a),-.051f+.022f*std::cos(a),.071f*std::cos(a)+.034f);
        V q=f.at(.076f*std::sin(b),-.051f+.022f*std::cos(b),.071f*std::cos(b)+.034f);
        m.line(p,q,.0013f,tint(leather,.57f),5);
    }
}

void chain(Mesh& m,V a,V b,int links,float radius){
    V axis=unit(b-a);
    V u=unit(cross(axis,up),east),v=cross(axis,u);
    for(int i=0;i<links;i++){
        V mid=mix(a,b,(i+.5f)/links),r=(i%2?u:v)*radius;
        V w=(b-a)*(.69f/links);
        V prev=mid+r;
        for(int j=1;j<=8;j++){
            float theta=tau*j/8;
            V next=mid+r*std::cos(theta)+w*std::sin(theta);
            m.line(prev,next,.004f,steel,4);prev=next;
        }
    }
}

void sandbag(Hall& hall,V p,float bottom,float top,float radius,Paint leather){
    Mesh& m=hall.fixed;
    hall.solid(p+up*((bottom+top)*.5f),{2*radius,2*radius,top-bottom});
    leather=leather.as(Material::Leather);
    const int seed=int(-p.y*100);
    float z[]={bottom,bottom+.036f,bottom+.167f,mix(bottom,top,.41f),
               mix(bottom,top,.64f),top-.209f,top-.048f,top};
    float widths[]={.85f,.981f,1,.978f,.957f,1.012f,.994f,.882f};
    for(int j=0;j<7;j++){
        std::size_t start=m.v.size();
        m.tube(p+up*z[j],p+up*z[j+1],radius*widths[j],radius*widths[j+1],
               j==0||j==6?charcoal:leather,32,false);
        for(std::size_t i=start;i<m.v.size();i++){
            auto& vertex=m.v[i];
            V radialNormal=unit((vertex.p-p).xy())+up*vertex.n.z;
            vertex.n=unit(mix(vertex.n,radialNormal,.84f));
            if(j>0&&j<6){
                float h=vertex.p.z;
                float rub=smooth((h-.84f)*2.1f)*smooth((top-.11f-h)*3.2f);
                float grain=.53f+.31f*std::sin(6*h+11*radialNormal.y+seed)+.16f*std::cos(23*radialNormal.y-h);
                float worn=rub*(.09f+.56f*grain*grain);
                vertex.ink=ringcloth::faded(leather,rgb(0x98744d),worn);
                vertex.ink.gloss=.26f+.37f*worn;
            }
        }
    }
    for(float h:{bottom,top}){
        m.tube(p+up*(h-.005f),p+up*(h+.005f),radius*.872f,radius*.872f,charcoal,24,true);
    }
    for(float h:{bottom+.081f,top-.139f}){
        m.tube(p+up*h,p+up*(h+.057f),radius*1.021f,radius*1.021f,black,24,false);
        m.tube(p+up*(h+.018f),p+up*(h+.032f),radius*1.026f,radius*1.026f,tint(leather,.73f),24,false);
    }
    for(int i=0;i<6;i++){
        V d=radial((i+.5f)*tau/6);
        for(int j=0;j<7;j++){
            V a=p+up*z[j]+d*(widths[j]*radius),b=p+up*z[j+1]+d*(widths[j+1]*radius);
            m.line(a,b,.0036f,tint(leather,.58f),4);
        }
    }
    tidewear::bagPanel(m,p,radius,z,widths,leather,seed);
    V front=unit(east+north*(p.y< -4?.218f:-.159f));
    tidewear::bagStamp(m,p,front,radius,z,widths,tint(canvas,p.y< -4?.82f:.71f));
    V junction=p+up*(top+.397f);
    for(int j=0;j<4;j++){
        V dir=radial(j*pi*.5f+pi*.25f);
        V loop=p+up*(top+.091f)+dir*(radius*.89f);
        bar(m,p+dir*(radius*1.016f)+up*(top-.29f),loop,.071f,.012f,black,dir);
        m.ring(loop,.031f,.009f,steel,12,dir);
        m.tube(loop,junction,.009f,.009f,iron,6,false);
    }
    chain(m,junction,p+up*3.095f,11,.015f);
    m.tube(junction-up*.029f,junction+up*.038f,.031f,.028f,steel,9,true);
}

void strength(Hall& hall){
    Mesh& m=hall.fixed;
    constexpr float x=-7.361f;
    girder(m,{x,-6.49f,3.166f},{x,-.9f,3.166f},east,.153f,.168f,iron);
    for(float y:{-6.17f,-3.7f,-1.219f}){
        girder(m,{-7.97f,y,3.172f},{x+.087f,y,3.172f},north,.112f,.142f,iron);
        bar(m,{-7.88f,y,2.62f},{x-.13f,y,3.1f},.068f,.068f,steel,north);
    }
    sandbag(hall,{x,-5.735f},.524f,2.057f,.243f,Paint{0x242c2e});
    sandbag(hall,{x,-3.7f},.43f,2.052f,.258f,Paint{0x82372a});
    sandbag(hall,{x,-1.658f},.713f,2.142f,.235f,walnut);
    sign(m,Face{{x+.137f,-3.7f,3.163f},east},2.12f,.385f,"HEAVY BAG",enamel,cream);
    fightBill(m,Face{{-7.78f,-4.985f,1.834f},east},.625f,.923f,"PIER 9",0);
    fightBill(m,Face{{-7.78f,-2.623f,1.786f},east},.573f,.845f,"HIGHLINE",1);
    light(hall,{-6.67f,-3.66f,2.616f},amber,4.86f,1.47f);
}

void agility(Hall& hall){
    Mesh& m=hall.fixed;
    Face floor{stations[1]+up*.015f,up};
    for(float s:{-1.f,1.f}){
        floor.patch(m,s*.431f,0,0,.036f,4.3f,black);
        for(int i=-4;i<=4;i++){
            V snap=floor.at(s*.431f,i*.51f,.007f);
            m.tube(snap,snap+up*.004f,.017f,.016f,steel,8,true);
        }
    }
    for(int i=-4;i<=4;i++){
        floor.patch(m,0,i*.51f,.003f,.98f,.052f,tape);
        floor.patch(m,.36f,i*.51f,.004f,.039f,.052f,oxide);
    }
    Face f{{-7.859f,3.2f,0},east};
    f.box(m,0,1.81f,-.076f,2.43f,1.87f,.121f,tint(iron,.84f),.011f);
    sign(m,f.offset(0,2.39f),2.32f,.391f,"FOOTWORK",oxide,cream);
    clockFace(m,f.offset(.44f,1.956f,.074f),.189f);
    f.box(m,-.462f,1.829f,0,1.232f,.16f,.113f,walnut,.014f);
    for(int i=0;i<3;i++){
        float x=-.877f+i*.422f;
        f.box(m,x,1.817f,.09f,.032f,.031f,.17f,steel);
        Paint cord=i==1?scarlet:charcoal;
        V old=f.at(x,1.825f,.15f);
        for(int j=1;j<=36;j++){
            float t=tau*j/36;
            V next=f.at(x+std::sin(t)*(.102f+.018f*i),1.825f-(.58f+.04f*i)*(1-std::cos(t)),
                        .15f+.023f*std::sin(t*3));
            m.line(old,next,.009f,cord,5);old=next;
        }
        for(float side:{-1.f,1.f}){
            V tip=f.at(x+side*.046f,1.71f,.197f);
            m.line(tip,f.at(x,1.83f,.151f),.009f,cord,5);
            m.tube(tip,tip-up*.191f,.016f,.022f,black,7,true);
            m.tube(tip-up*.191f,tip-up*.207f,.023f,.02f,bronze,7,true);
        }
    }
    fightBill(m,f.offset(2.02f,1.847f),.724f,1.078f,"PORT CUP",1);
    light(hall,{-6.49f,3.48f,2.83f},white,4.4f,1.07f);
}

void guard(Hall& hall){
    Mesh& m=hall.fixed;
    Face f{{7.721f,1,0},-east};
    f.box(m,0,1.447f,-.132f,2.89f,1.57f,.196f,walnut);
    f.box(m,0,1.447f,0,2.964f,1.644f,.091f,walnut,.022f);
    f.patch(m,0,1.446f,.047f,2.873f,1.566f,tint(oak,.77f));
    for(int i=-4;i<=4;i++){
        float x=i*.322f;
        f.patch(m,x,1.445f,.049f,.007f,1.53f,walnut);
        for(float z:{.726f,2.16f})bolt(m,f.at(x,z,.051f),f.n,.009f);
    }
    for(int j=0;j<2;j++){
        float z=1.186f+j*.65f;
        f.box(m,0,z,.095f,2.85f,.101f,.12f,iron,.012f);
        for(int k=0;k<4;k++){
            float x=(k-1.5f)*.688f;
            Paint leather=(k+j)%3==0?scarlet:(k+j)%3==1?deepBlue:charcoal;
            for(float side:{-1.f,1.f}){
                float x0=x+.115f*side;
                f.box(m,x0,z,.189f,.026f,.028f,.217f,steel,.004f);
                f.box(m,x0,z+.025f,.292f,.03f,.061f,.024f,aluminum);
                glove(m,f.offset(x0,z-.146f,.221f),side,leather);
            }
        }
    }
    sign(m,f.offset(0,2.48f,.041f),2.158f,.394f,"GUARD",enamel,cream);
    f.box(m,0,.584f,.149f,3.116f,.087f,.453f,oak,.015f);
    f.box(m,0,.29f,.09f,2.81f,.552f,.324f,tint(oak,.76f));
    for(int i=-1;i<=1;i++){
        f.box(m,i*.914f,.303f,.261f,.866f,.43f,.032f,walnut,.01f);
        f.box(m,i*.914f,.432f,.291f,.142f,.027f,.034f,bronze);
    }
    for(int i=0;i<4;i++){
        V p=f.at(-.87f+.108f*i,.628f,.204f);
        m.tube(p,p+up*.063f,.049f,.049f,i%2?cream:oxide,14,true);
        m.tube(p+up*.0635f,p+up*.065f,.027f,.027f,charcoal,12,true);
    }
    drink(m,f.at(.984f,.629f,.173f),enamel);
    hall.solid({7.644f,1,1.14f},{.714f,3.14f,2.28f});
    light(hall,{6.63f,.87f,2.76f},white,4.9f,1.39f);
}

void training(Hall& hall){
    strength(hall);
    agility(hall);
    guard(hall);
}

void award(Mesh& m,V p,V n,float scale,Paint plating){
    V u=cross(up,n);
    cushion(m,p+up*(.041f*scale),u*(.105f*scale),n*(.09f*scale),up*(.041f*scale),.01f,walnut);
    Face{p,n}.box(m,0,.042f*scale,.092f*scale,.138f*scale,.048f*scale,.003f,plating);
    const float heights[]={.081f,.093f,.121f,.22f,.238f,.251f,.3f,.39f,.403f};
    const float widths[]={.076f,.078f,.023f,.018f,.034f,.053f,.09f,.116f,.116f};
    for(int i=0;i<8;i++){
        m.tube(p+up*(heights[i]*scale),p+up*(heights[i+1]*scale),widths[i]*scale,
               widths[i+1]*scale,plating,20,false);
    }
    m.tube(p+up*(.401f*scale),p+up*(.415f*scale),.121f*scale,.124f*scale,tint(plating,1.1f),20,false);
    m.tube(p+up*(.414f*scale),p+up*(.316f*scale),.118f*scale,.082f*scale,tint(plating,.67f),20,true);
    for(float s:{-1.f,1.f}){
        V last=p+(u*(s*.089f)+up*.308f)*scale;
        for(int j=1;j<=15;j++){
            float a=j*pi/15;
            V next=p+(u*(s*(.113f+.064f*std::sin(a)))+up*(.352f-.056f*std::cos(a)))*scale;
            m.line(last,next,.007f*scale,plating,5);last=next;
        }
    }
}

#include "Bill.inl"

void office(Hall& hall){
    Mesh& m=hall.fixed;
    Face f{{7.808f,-5.004f,0},-east};
    hall.solid(f.at(0,.399f,.341f),{.84f,2.637f,.798f});
    f.box(m,0,.758f,.363f,2.651f,.079f,.831f,oak,.018f);
    f.box(m,0,.704f,.394f,2.58f,.047f,.741f,walnut,.007f);
    for(float s:{-1.f,1.f}){
        for(float d:{.082f,.658f}){
            V foot=f.at(s*1.212f,0,d);
            roundedBox(m,foot+up*.357f,{.054f,.054f,.714f},.007f,iron);
            m.tube(foot,foot+up*.062f,.045f,.041f,charcoal,8,true);
        }
        f.box(m,s*.873f,.391f,.361f,.543f,.611f,.643f,walnut,.017f);
        for(int k=0;k<3;k++){
            float z=.195f+.184f*k;
            f.box(m,s*.873f,z,.686f,.526f,.173f,.042f,tint(oak,.78f),.008f);
            f.box(m,s*.873f,z+.024f,.724f,.147f,.021f,.033f,bronze,.004f);
        }
    }
    f.box(m,0,1.489f,-.037f,2.491f,1.118f,.085f,walnut,.009f);
    f.patch(m,0,1.489f,.009f,2.396f,1.023f,tint(oak,.838f));
    f.box(m,0,2.094f,.117f,2.69f,.068f,.4f,walnut,.012f);
    for(float side:{-1.f,1.f}){
        f.box(m,1.192f*side,1.81f,.092f,.073f,.551f,.107f,iron);
        bar(m,f.at(1.192f*side,1.667f,.12f),f.at(1.192f*side,2.072f,.273f),.039f,.042f,iron);
    }
    for(int j=0;j<3;j++){
        award(m,f.at((j-1)*.436f,2.129f,.131f),f.n,j==1?1.41f:.946f,j==2?aluminum:gold);
    }
    for(int i=-1;i<=1;i++){
        V center=f.at(i*.412f,1.536f+(i%2)*.024f,.017f);
        Face receipt{center,f.n,f.u+up*(.057f*i)};
        invoice(m,receipt,.363f,.517f,i==0,hall.paid);
        receipt.disc(m,0,.237f,.008f,.014f,i==0?oxide:iron,9);
    }
    fightBill(m,f.offset(-.889f,1.495f,.016f),.371f,.562f,"PIER 9",2);
    fightBill(m,f.offset(.89f,1.445f,.016f),.409f,.622f,"PORT CUP",1);
    sign(m,f.offset(0,2.929f,.124f),1.847f,.313f,"GYM OFFICE",enamel,cream);
    Face desktop{f.at(-.084f,.802f,.481f),up,f.u};
    desktop.box(m,0,0,0,.837f,.481f,.011f,walnut.as(Material::Leather),.002f);
    invoice(m,Face{desktop.at(.104f,-.017f,.008f),up,desktop.u+desktop.v*.154f},.253f,.336f,true,hall.paid);
    invoice(m,Face{desktop.at(-.186f,.015f,.008f),up,desktop.u-desktop.v*.07f},.231f,.317f,false);
    V pen=desktop.at(-.337f,-.024f,.016f);
    m.tube(pen,pen+desktop.v*.152f,.006f,.006f,enamel,8,true);
    m.tube(pen,pen-desktop.v*.021f,.005f,.001f,gold,7,true);
    for(int i=0;i<4;i++){
        float h=.831f+i*.058f;
        f.box(m,.924f,h,.423f,.478f,.055f,.336f,i%2?enamel:walnut,.009f);
        f.box(m,.92f,h,.605f,.312f,.031f,.028f,cream);
    }
    V lampBase=f.at(-.853f,.799f,.359f);
    V swivel=lampBase+up*.31f-f.u*.153f;
    V shade=swivel+f.u*.416f+up*.197f;
    m.tube(lampBase,lampBase+up*.055f,.126f,.113f,enamel,20,true);
    for(float side:{-1.f,1.f}){
        V d=f.n*(.022f*side);
        m.line(lampBase+d,swivel+d,.009f,steel,7);
        m.line(swivel+d,shade+d,.009f,steel,7);
    }
    m.ball(swivel,{.038f,.038f,.038f},bronze,10,5);
    m.tube(shade-up*.132f,shade,.124f,.041f,enamel,20,true);
    m.ball(shade-up*.137f,{.055f,.055f,.022f},white,12,5);
    light(hall,shade-up*.178f,amber,2.173f,2.62f);
    V stool{6.967f,-4.809f};
    m.tube(stool+up*.423f,stool+up*.509f,.21f,.219f,walnut.as(Material::Leather),24,true);
    for(int i=0;i<4;i++){
        V n=radial(tau*i/4+.79f);
        m.line(stool+n*.207f,stool+n*.154f+up*.434f,.022f,steel,8);
    }
    hall.solid(stool+up*.255f,{.44f,.44f,.51f});
    // The main cup and pedestal are supplied by the host's imported trophy mesh.
    hall.solid({2.35f,-4.58f,.875f},{.86f,.74f,1.75f});
    light(hall,{2.64f,-5.04f,2.32f},amber,3.4f,1.54f);
}

void towel(Mesh& m,const Face& f,float width,Paint cloth){
    auto drape=[&](float x,int k){
        float ripple=.013f*std::sin(24.6f*x)+.007f*std::cos(19.71f*x);
        float y[]={.009f,.012f,-.004f,-.049f,-.17f,-.302f,-.345f,-.368f};
        float d[]={-.205f,.181f,.223f,.244f,.248f,.253f,.257f,.261f};
        return f.at((x-.5f)*width,y[k]+ripple*(k<2||k>=5?1.f:.27f),d[k]+ripple*(k>2?1.f:0));
    };
    for(int j=0;j<23;j++)for(int k=0;k<7;k++){
        float a=j/23.f,b=(j+1)/23.f;
        m.quad(drape(a,k),drape(b,k),drape(b,k+1),drape(a,k+1),k==5?enamel:cloth);
    }
}

void holdall(Mesh& m,const Face& f,Paint fabric){
    fabric=fabric.as(Material::Fabric);
    f.box(m,0,.149f,0,.581f,.289f,.341f,fabric,.071f);
    f.box(m,0,.048f,0,.582f,.086f,.346f,charcoal,.026f);
    f.box(m,0,.143f,.168f,.239f,.149f,.061f,tint(fabric,.79f),.022f);
    f.patch(m,0,.144f,.201f,.147f,.061f,canvas);
    crest(m,f.offset(0,.144f,.203f),.076f,iron);
    for(float s:{-1.f,1.f}){
        for(float t:{-1.f,1.f}){
            f.box(m,s*.174f,.154f,.168f*t,.047f,.21f,.022f,black,.006f);
        }
        V prev=f.at(-.174f,.253f,s*.169f);
        for(int j=1;j<=12;j++){
            float angle=pi*j/12;
            V next=f.at(-.174f*std::cos(angle),.253f+.107f*std::sin(angle),s*(.169f-.111f*std::sin(angle)));
            m.line(prev,next,.014f,black,6);
            prev=next;
        }
    }
    f.box(m,0,.293f,0,.393f,.008f,.023f,iron);
}

void bench(Hall& hall,V p,V n,float w,int gear){
    Mesh& m=hall.fixed;
    Face f{p,n};
    V size=n.x==0?V{w,.482f,.462f}:V{.482f,w,.462f};
    hall.solid(p+up*.231f,size);
    for(float side:{-1.f,1.f}){
        float x=side*(w*.5f-.187f);
        f.box(m,x,.395f,0,.053f,.043f,.477f,iron);
        f.box(m,x,.028f,0,.083f,.054f,.487f,iron,.008f);
        for(float t:{-1.f,1.f}){
            V a=f.at(x,.034f,t*.193f),b=f.at(x,.39f,t*.139f);
            m.line(a,b,.023f,iron,8);
        }
    }
    f.box(m,0,.227f,0,w-.356f,.046f,.053f,iron,.006f);
    for(int i=-2;i<=2;i++){
        f.box(m,0,.441f,i*.097f,w,.048f,.088f,tint(oak,.98f+i*.039f),.006f);
        for(float s:{-1.f,1.f})bolt(m,f.at(s*(w*.5f-.182f),.464f,i*.097f),up,.008f);
    }
    if(gear%2==0)towel(m,f.offset(-.24f*w,.481f),.385f,cream);
    if(gear%3==1||gear%3==2)holdall(m,f.offset(.191f*w,.466f),gear%2?scarlet:enamel);
    drink(m,f.at(-.068f*w,.471f,.057f),gear%2?oxide:deepBlue);
    if(gear%2)drink(m,f.at(-.143f*w,.471f,.043f),steel);
}

void lockers(Hall& hall,float x,int number){
    Mesh& m=hall.fixed;
    Face f{{x,-8.543f,0},north};
    f.box(m,0,.989f,0,3.255f,1.959f,.504f,iron,.021f);
    f.box(m,0,1.979f,0,3.291f,.054f,.535f,steel,.009f);
    for(int j=0;j<7;j++){
        float u=(j-3)*.462f;
        Paint metal=tint(enamel,.84f+.054f*((j+number)%5));
        f.box(m,u,1.017f,.277f,.448f,1.852f,.063f,metal,.011f);
        f.box(m,u,1.718f,.315f,.137f,.068f,.009f,cream);
        char index[]={char('0'+(number+j)/10),char('0'+(number+j)%10),0};
        text(m,f.offset(u,1.714f,.322f),index,.079f,.043f,iron,1.23f);
        for(int k=0;k<6;k++){
            for(float z:{.197f,1.48f}){
                f.patch(m,u,z+k*.027f,.312f,.239f,.013f,black);
                f.box(m,u,z+.006f+k*.027f,.316f,.246f,.009f,.016f,tint(metal,1.16f));
            }
        }
        f.box(m,u-.151f,1.022f,.322f,.054f,.16f,.021f,steel,.006f);
        f.box(m,u-.153f,1.042f,.348f,.021f,.097f,.033f,iron,.005f);
        f.disc(m,u-.151f,.969f,.338f,.012f,black,8);
        for(float z:{.41f,1.197f,1.86f})f.box(m,u+.216f,z,.322f,.023f,.092f,.029f,iron);
        for(int k=0;k<8;k++){
            V start=f.at(u-.188f+.05f*k,.103f+.095f*((j+k)%4),.31f);
            m.tri(start,start+f.u*.003f+up*.033f,start+f.u*.007f,steel);
        }
    }
    hall.solid(f.at(0,.998f,.049f),{3.3f,.657f,2});
}

void entranceDoor(Hall& hall){
    Mesh& m=hall.fixed;
    Face f{{0,-8.954f,0},north};
    f.box(m,0,1.318f,0,2.51f,2.64f,.091f,iron,.013f);
    for(float side:{-1.f,1.f}){
        float x=side*.597f;
        f.box(m,x,1.291f,.058f,1.17f,2.516f,.059f,enamel,.013f);
        f.patch(m,x,1.718f,.091f,.984f,1.339f,black);
        f.patch(m,x,1.718f,.093f,.938f,1.295f,tint(glass,1.15f));
        for(int j=-1;j<=1;j++)f.box(m,x,1.724f+.322f*j,.097f,.947f,.026f,.022f,iron);
        f.box(m,x,1.728f,.097f,.029f,1.307f,.029f,iron);
        f.box(m,x,.266f,.103f,1.13f,.441f,.021f,steel,.003f);
        f.box(m,x,.824f,.098f,.935f,.331f,.023f,iron,.004f);
        V handle=f.at(side*.2f,1.086f,.184f);
        m.line(handle-up*.196f,handle+up*.196f,.019f,steel,9);
        for(float s:{-.18f,.18f})m.line(handle+up*s,handle+up*s-north*.095f,.013f,steel,8);
        for(int k=0;k<3;k++)f.box(m,side*1.195f,.36f+k*.92f,.111f,.081f,.169f,.039f,steel,.007f);
        f.box(m,side*1.36f,1.41f,.068f,.127f,2.84f,.129f,concrete);
        fightBill(m,f.offset(side*1.974f,1.644f,.099f),.692f,.963f,"HIGHLINE",side>0?3:4);
    }
    sign(m,f.offset(0,2.951f,.163f),.913f,.327f,"EXIT",enamel,white);
    light(hall,f.at(0,2.702f,.621f),white,4.44f,1.22f);
    hall.solid({0,-8.917f,1.34f},{2.972f,.236f,2.68f});
    Face carpet{{0,-7.961f,.006f},up};
    carpet.patch(m,0,0,0,2.25f,1.294f,black);
    for(int j=-9;j<=9;j++)carpet.patch(m,0,j*.065f,.001f,2.184f,.039f,charcoal);
    crest(m,carpet.offset(0,0,.002f),.625f,tint(canvas,.46f));
}

void drinkCooler(Hall& hall,V p){
    Mesh& m=hall.fixed;
    Face f{p,-north};
    hall.solid(p+up*.93f,{1.237f,.81f,1.86f});
    f.box(m,0,.938f,0,1.241f,1.865f,.807f,oxide,.047f);
    f.box(m,0,1.261f,.393f,1.162f,1.102f,.078f,cream.as(Material::Metal),.016f);
    f.patch(m,0,1.331f,.436f,1.077f,.786f,iron);
    f.patch(m,0,1.333f,.438f,1.033f,.742f,{0xb2c9c7,.43f,.45f,Material::Glass});
    for(int j=0;j<3;j++){
        float z=.993f+j*.24f;
        f.box(m,0,z,.484f,1.065f,.041f,.103f,steel);
        for(int k=0;k<9;k++){
            float x=(k-4)*.114f;
            V base=f.at(x,z+.026f,.481f);
            Paint tin=(j+k/3)%3==0?oxide:(j+k/3)%3==1?enamel:gold;
            m.tube(base,base+up*.149f,.038f,.038f,tin,12,false);
            m.tube(base+up*.149f,base+up*.159f,.038f,.034f,aluminum,12,true);
            m.tube(base+up*.043f,base+up*.079f,.039f,.039f,cream,12,false);
            f.disc(m,x,z,.538f,.012f,k%4?white:red,8);
        }
    }
    f.patch(m,.386f,.826f,.434f,.233f,.134f,black);
    f.patch(m,.39f,.84f,.438f,.158f,.036f,steel);
    f.disc(m,.518f,.658f,.406f,.027f,aluminum,12);
    f.box(m,0,.406f,.415f,.961f,.214f,.057f,iron,.021f);
    f.patch(m,0,.412f,.447f,.886f,.143f,black);
    for(int j=-2;j<=2;j++)f.patch(m,0,.173f+j*.022f,.412f,.973f,.009f,iron);
    text(m,f.offset(-.214f,.823f,.437f),"WATER",.475f,.085f,enamel,1.54f);
    light(hall,p-north*.667f+up*1.31f,ice,2.68f,.93f);
}

void upstairs(Mesh& m){
    for(int i=0;i<5;i++){
        Face f{{7.336f,6.529f-i*2.871f,3.899f},-east};
        for(int k=0;k<3;k++){
            float x=.237f*(k-1);
            V p=f.at(x,.026f);
            Paint color=(i+k)%3?enamel:oxide;
            float h=.983f+.144f*((i+k)%3);
            m.tube(p,p+up*h,.106f,.106f,color.as(Material::Rubber),14,true);
            m.tube(p+up*(h*.341f),p+up*(h*.395f),.11f,.11f,black,14,false);
        }
        for(int j=0;j<=i%3;j++){
            float z=.169f+j*.342f;
            f.box(m,.886f,z,.026f,.656f,.336f,.418f,tint(oak,.78f).as(Material::Fabric),.012f);
            f.box(m,.886f,z,.026f,.076f,.342f,.427f,tape);
            f.patch(m,1.057f,z,.24f,.169f,.09f,cream);
        }
    }
    for(float side:{-1.f,1.f}){
        holdall(m,Face{{side*2.82f,8.174f,4.33f},-north},side>0?oxide:enamel);
    }
}

void furnishings(Hall& hall){
    Mesh& m=hall.fixed;
    for(float side:{-1.f,1.f}){
        lockers(hall,side*4.378f,side>0?1:8);
        bench(hall,{side*4.378f,-7.691f},north,3.14f,side>0?2:1);
        bench(hall,{side*1.826f,8.342f},-north,3.32f,side>0?3:4);
    }
    bench(hall,{7.492f,4.815f},-east,2.813f,2);
    entranceDoor(hall);
    drinkCooler(hall,{-6.58f,8.21f});
    upstairs(m);
}

// The same waterfront is seen through the high shop windows by day and from
// Highline after dark. The big wheel and the cable bridge stay in register.
constexpr V wheelCenter{-26.3f,77.4f,13.6f};
constexpr float wheelRadius=14.86f;
void observationWheel(Mesh& m,bool night){
    Paint frame=night?steel:aluminum;
    for(float s:{-1.f,1.f}){
        V center=wheelCenter+north*(s*.68f);
        m.ring(center,wheelRadius,.213f,frame,112,-north);
        m.ring(center,wheelRadius-.721f,.15f,frame,112,-north);
        m.ring(center,wheelRadius-.27f,.12f,night?aqua:oxide,112,-north);
        for(float sign:{-1.f,1.f}){
            V foot=wheelCenter+V{sign*6.81f,s*4.63f,-19.31f};
            m.tube(foot,center,.44f,.247f,frame,8,false);
        }
        for(int i=0;i<36;i++){
            float angle=tau*i/36;
            V dir=east*std::cos(angle)+up*std::sin(angle);
            V end=center+dir*(wheelRadius-.22f);
            V attachment=center+(east*std::cos(angle+.17f)+up*std::sin(angle+.17f))*(wheelRadius-.74f);
            m.line(center,end,.039f,frame,4);
            m.line(attachment,end,.074f,frame,5);
            if(s<0){
                V cabin=end+north*.68f-up*.41f;
                m.line(end,end+north*1.4f,.074f,iron,5);
                m.box(cabin,{.968f,1.17f,.77f},glass);
                m.box(cabin+up*.392f,{1.06f,1.23f,.13f},i%3?oxide:enamel);
                m.box(cabin-up*.344f,{1.009f,1.192f,.119f},night?(i%3?ice:red):oxide);
            }
        }
    }
    m.tube(wheelCenter-north*.919f,wheelCenter+north*.919f,1.012f,1.012f,frame,16,true);
    m.tube(wheelCenter-north*.938f,wheelCenter-north*.966f,.678f,.678f,night?red:oxide,16,true);
}

void harborBridge(Mesh& m,bool night){
    V c{48,116,4.45f};
    m.box(c,{159,8.32f,1.13f},concrete);
    for(float s:{-1.f,1.f}){
        V edge=c+north*(s*4.12f);
        m.box(edge+up*.73f,{159,.09f,.33f},night?ice:aluminum);
        for(int i=-8;i<=8;i++){
            V p=edge+east*(i*9.55f);
            m.line(p,p+up*1.91f,.063f,steel,5);
            m.line(p+up*1.91f,p+up*1.91f-north*(s*.71f),.074f,night?amber:steel,6);
        }
    }
    for(float x:{23.7f,85.1f}){
        V pier{x,c.y,-5.83f};
        m.box(pier+up*5.13f,{2.79f,8.91f,10.27f},concrete);
        for(float side:{-1.f,1.f}){
            V foot=V{x,c.y,c.z}+north*(side*4.17f);
            V peak=V{x,c.y,34.5f}+north*(side*2.058f);
            m.tube(foot,peak,1.13f,.59f,aluminum,6,false);
            m.box(peak+up*.041f,{1.11f,1.088f,.17f},night?red:oxide);
            for(int k=1;k<=9;k++)for(float sign:{-1.f,1.f}){
                V joint=peak-up*(k*.79f);
                m.line(joint,foot+east*(sign*(31.87f-k*2.93f)),.079f,night?ice:aluminum,5);
            }
        }
        for(float z:{17.11f,32.86f})m.box({x,c.y,z},{1.17f,z>20?5.118f:6.437f,.87f},aluminum);
    }
}

void dockCrane(Mesh& m,V base,float heading,bool night){
    V f=fwd(heading),u=right(heading),pivot=base+up*14.6f;
    for(float s:{-1.f,1.f})for(float t:{-1.f,1.f}){
        V root=base+f*(s*5.81f)+u*(t*4.3f),head=pivot+f*(s*3.41f)+u*(t*3.34f);
        girder(m,root,head,u,.771f,.91f,oxide);
        m.line(root+up*1.74f,head-f*(s*6.82f),.164f,oxide,5);
        m.line(head,head-u*(t*6.67f),.233f,steel,5);
    }
    m.obox(pivot,u*3.6f,f*5.193f,up*.69f,steel);
    m.obox(pivot+up*1.971f,u*1.32f,f*2.047f,up*1.526f,cream.as(Material::Metal));
    V boom=pivot+up*.79f;
    for(float side:{-1.f,1.f}){
        V a=boom+u*(2.78f*side)-f*10.2f,b=a+f*34.58f+up*4.71f;
        V mast=boom+u*(2.78f*side)+up*13.4f;
        m.line(a,b,.229f,oxide,6);
        m.line(a+up*1.59f,b+up*1.59f,.229f,oxide,6);
        for(int j=0;j<18;j++){
            m.line(mix(a,b,j/18.f)+up*(j%2?1.59f:0),mix(a,b,(j+1)/18.f)+up*(j%2?0:1.59f),.092f,oxide,4);
        }
        m.line(mast,mix(a,b,.42f),.294f,oxide,6);
        m.line(mast,mix(a,b,.203f),.234f,oxide,6);
        m.line(mast,a+up*1.58f,.081f,steel,4);
        m.line(mast,b+up*1.58f,.081f,steel,4);
        m.line(mast,mix(a,b,.747f)+up*1.58f,.062f,steel,4);
        m.line(mast,mast+up*.349f,.169f,night?red:oxide,7);
        V hook=mix(a,b,.817f);
        m.line(hook,hook-up*6.46f,.047f,iron,4);
        if(side>0){
            m.line(b,b-u*5.56f,.203f,oxide,5);
            m.line(mast,mast-u*5.56f,.252f,oxide,5);
            m.obox(hook-up*6.43f-u*2.78f,u*2.961f,f*.716f,up*.28f,tape);
        }
    }
}

void skyscraper(Mesh& m,V base,float a,float b,float h,int seed,bool night){
    Paint shell=night?Paint{0x283851,.013f,.51f,Material::Glass}:
                      Paint{0x687782,.024f,.51f,Material::Glass};
    Paint frame=tint(night?steel:concrete,.64f+.053f*(seed%9));
    m.box(base+up*(h*.5f),{2*a,2*b,h},shell);
    int levels=std::max(3,int(h/2.51f));
    Rand random{uint32_t(147011+seed*211)};
    for(V n:{north,east,-north,-east}){
        if(dot(n,base)>0)continue;
        float half=n.x==0?a:b;
        Face f{base+n*(n.x==0?b:a),n};
        for(int j=0;j<levels;j++){
            float z=h*(j+.5f)/levels;
            f.patch(m,0,z-.7f,.057f,half*2,.303f,frame);
            if(seed%3==0)f.box(m,0,z-.79f,.17f,half*2,.165f,.5f,frame);
            for(int k=0;k<5;k++){
                float x=(k-2)*half*.371f;
                int value=random.integer(12);
                if(value<4)continue;
                Paint pane=night?Paint{0x48719a,.126f,.47f,Material::Glass}:
                                 Paint{0x8a9fb2,.066f,.56f,Material::Glass};
                if(night&&value>7)pane=value<10?Paint{0xffcb8f,.735f,.36f,Material::Glass}:
                                                  Paint{0x9acbe2,.611f,.51f,Material::Glass};
                f.patch(m,x,z+.427f,.089f,half*(k%2?.29f:.223f),1.077f,pane);
            }
        }
        for(int j=-2;j<=2;j++)f.patch(m,j*half*.47f,h*.5f,.103f,j%2?.091f:.187f,h,frame);
        if(night && seed%5==2)f.patch(m,half*.77f,h*.53f,.14f,.211f,h*.89f,seed%2?red:aqua);
    }
    V crown=base+up*h;
    m.box(crown+up*.166f,{2*a+.331f,2*b+.331f,.397f},frame);
    m.box(crown+up*1.164f,{a*1.1f,b*1.3f,1.61f},tint(frame,.91f));
    if(seed%3){
        V mast=crown+V{a*.39f,b*.31f,2.02f};
        float lift=2.3f+.91f*(seed%7);
        m.tube(mast,mast+up*lift,.147f,.061f,iron,6,false);
        m.box(mast+up*lift,{.171f,.171f,.184f},night?red:oxide);
    }
}

void skyline(Mesh& m,bool night){
    Rand random{3713041};
    float ground=-5.71f;
    if(night)panel(m,{0,0,ground-.07f},east*239,north*239,{0x183448,.024f,.78f,Material::Water});
    for(int row=0;row<3;row++){
        int total=23+row*8;
        for(int j=0;j<total;j++){
            float angle=tau*(j+.37f*row)/total;
            float radius=86+row*39.f+random.real(-8,8);
            V p=radial(angle)*radius+up*ground;
            if(p.y<0&&!night&&std::abs(p.x)<51)continue;
            if(p.y>0 && p.x> -56 && p.x<103 && row<2)continue;
            if(!night && p.x<0 && std::abs(p.y)<74 && row==0)continue;
            float a=random.real(4.25f,8.9f),b=random.real(4.5f,8.7f);
            float h=random.real(9.1f,36.3f)+row*8.2f;
            if(row==2 && j%3==0)h*=1.44f;
            // Keep a lower warehouse district behind the ferris wheel and
            // bridge to preserve their silhouettes at the fight camera.
            if(p.y>0){
                float slope=p.x/(p.y+5.4f);
                if(slope>-.614f&&slope<-.091f)h=std::min(h,14.f);
                if(slope>.093f&&slope<.424f)h=std::min(h,18.211f);
            }
            if(p.y>118&&p.y<167&&p.x>-6&&p.x<28)continue;
            skyscraper(m,p,a,b,h,row*91+j,night);
        }
    }
    for(int i=0;i<8;i++){
        V c{-67.f+i*19.11f,131.84f+(i%3)*7.64f,ground};
        if(i==4)continue;
        float h=std::abs(c.x+43.f)<19.f?10.2f:14.f+(i%3)*3.3f;
        skyscraper(m,c,7.71f,7.11f,h,i+571,night);
    }
    skyscraper(m,{6.5f,139.4f,ground},8.11f,8.69f,46.21f,796,night);
    skyscraper(m,{7.41f,139.2f,40.48f},5.18f,7.31f,12.21f,797,night);
    skyscraper(m,{-71.9f,113.2f,ground},4.89f,7.31f,36.57f,801,night);
    m.box({0,147,ground-.608f},{219,47,1.273f},concrete);
    m.box({-19,77.3f,ground-.556f},{63,17,1.143f},concrete);
    m.box({-65.4f,11,ground-.614f},{23,89,1.267f},concrete);
    observationWheel(m,night);
    harborBridge(m,night);
    dockCrane(m,{-60.4f,41.47f,ground},1.13f,night);
    dockCrane(m,{-63.8f,11.62f,ground},1.34f,night);
    dockCrane(m,{-64.8f,-19.1f,ground},1.79f,night);
}

struct Fan { V p, normal; };
constexpr std::array<Fan,3> vents={{
    {{-7.774f,2.18f,6.1f},east},{{-7.774f,-2.26f,6.1f},east},{{-1.983f,-8.78f,6.94f},north}
}};

void ventFrames(Mesh& m){
    for(auto vent:vents){
        Face f{vent.p,vent.normal};
        m.tube(f.at(0,0,-.312f),f.origin,.807f,.809f,steel,36,false);
        for(float d:{-.313f,.066f}){
            m.ring(f.at(0,0,d),.799f,.094f,iron,44,vent.normal);
            for(int i=1;i<=4;i++)m.ring(f.at(0,0,d),i*.172f,.012f,iron,36,vent.normal);
        }
        for(int k=0;k<8;k++){
            float a=tau*k/8;
            m.line(f.at(0,0,.068f),f.at(.829f*std::cos(a),.829f*std::sin(a),.068f),.017f,iron,6);
        }
        m.tube(f.at(0,0,-.323f),f.at(0,0,.104f),.124f,.134f,enamel,16,true);
    }
}

void gym(Hall& hall){
    gymFloor(hall.fixed);
    gymWalls(hall);
    gymRoof(hall);
    gallery(hall);
    wallArt(hall);
    training(hall);
    office(hall);
    furnishings(hall);
    skyline(hall.fixed,false);
    ventFrames(hall.fixed);
}

void fans(Mesh& m,float time){
    int i=0;
    for(auto vent:vents){
        Face f{vent.p,vent.normal};
        for(int j=0;j<5;j++){
            float angle=tau*j/5+time*(i==1?2.52f:3.27f);
            auto point=[&](float a,float length,float depth){
                return f.at(length*std::cos(angle+a),length*std::sin(angle+a),depth);
            };
            V root=point(0,.107f,-.104f);
            m.quad(root,point(-.159f,.6f,-.083f),point(-.114f,.724f,-.137f),point(.286f,.74f,-.199f),iron);
            m.tri(root,point(.286f,.74f,-.199f),point(.338f,.243f,-.145f),iron);
        }
        i++;
    }
}

// Static and reacting spectators use a common seat map. Exactly one pass owns
// each person. This keeps the crowd stable as energy rises or the camera cuts.
struct Crowd {
    Mesh& mesh;
    bool live;
    float time,energy;

    void person(V p,int seat,bool active,bool seated,bool cheers,float angle,float size=1) const{
        if(!live && seated){
            V u=right(angle),n=fwd(angle);
            V seatBack=p-n*(.174f*size);
            Paint fabric=seat%3==0?Paint{0x4e2637,0,.17f,Material::Fabric}:
                                     Paint{0x1b2b45,0,.17f,Material::Fabric};
            mesh.obox(p+up*(.401f*size),u*.237f,n*.195f,up*(.034f*size),fabric);
            mesh.obox(seatBack+up*(.606f*size),u*.229f,n*.043f,up*(.213f*size),fabric);
            mesh.obox(p+up*(.191f*size),u*.04f,n*.047f,up*(.195f*size),iron);
        }
        if(active!=live)return;
        uint32_t k=uint32_t(seat+171)*2654435761u;
        float phase=float((k>>11)&65535)/65536.f;
        Pose pose;
        pose.kind=Kind::Spectator;pose.detail=0;
        pose.move=seated?Move::Sit:cheers?Move::Cheer:Move::Spectate;
        pose.size=size;
        pose.variant=int((k>>16)%36u);
        pose.pos=p;pose.angle=angle+.076f*std::sin(phase*tau);
        pose.t=phase;
        if(live){
            pose.angle+=.106f*std::sin(time*2.41f+phase*tau);
            pose.time=time;
            pose.t=std::fmod(phase+time*(.37f+.57f*phase)+energy*.236f,1.f);
            // Some supporters never sit still. Others only raise their hands
            // once the action picks up. Spread those thresholds across the hall.
            float threshold=.391f*float(k&255u)/255.f;
            float response=smooth((energy-threshold)*2.24f);
            if(cheers)pose.fatigue=(seat%7==1?.24f:.96f)*(1-response);
            pose.flash=energy*(.069f+.069f*std::sin(tau*phase+time*3.11f));
        }
        drawActor(mesh,pose);
    }

    void railCrowd(Venue venue)const{
        bool cellar=venue==Venue::Garage;
        for(int side=0;side<4;side++){
            V n=fwd(side*pi*.5f),u=cross(up,n);
            float start=side==2?7.24f:5.89f;
            int rows=cellar?2:1;
            if(!cellar && side==0)rows=2;
            for(int j=0;j<rows;j++){
                float depth=start+j*.825f,z=j*.193f;
                int places=j==0?16:17;
                if(j>0&&!live)mesh.obox(n*depth+up*(z*.5f),u*5.61f,n*.376f,up*(z*.5f),iron);
                for(int i=0;i<places;i++){
                    int seat=side*40+j*20+i;
                    if(side==2 && i>=5 && i<=10)continue;
                    if(!cellar && j==1 && i>4&&i<12)continue;
                    if(!cellar && j==0 && side==0 && (i==7||i==8))continue;
                    float x=(i-(places-1)*.5f)*.647f;
                    V p=n*(depth+.052f*std::sin(7.f*seat))+u*x+up*z;
                    float angle=yaw(-p.xy());
                    int spacing=side==2?5:(side==0||!cellar)?2:3;
                    bool active=(i+side+j)%spacing==0;
                    bool cheers=active?(seat%4!=0):(seat%19==2);
                    person(p,seat,active,false,cheers,angle,.965f+.045f*std::cos(2.51f*seat));
                }
            }
        }
    }

    void grandstand()const{
        for(int j=0;j<10;j++){
            bool upper=j>=7;
            float radius=upper?15.38f+(j-7)*.948f:7.53f+j*.941f;
            float base=upper?4.39f+(j-7)*.49f:.22f+j*.46f;
            int places=upper?17+j-7:7+j;
            for(int section=0;section<8;section++){
                for(int i=0;i<places;i++){
                    int key=j*317+section*37+i;
                    if(key%41==8)continue;
                    float a=tau*section/8+(.78539816f-1.03f/radius)*((i+.5f)/places-.5f);
                    V n=fwd(a);
                    bool reacting=(j==0||j==3||j==6)&&i==(section*3+j)%places;
                    bool active=reacting||((j==1||j==4||j==7)&&i==(section*7+j)%places);
                    bool stand=reacting||(key%31==17 && j>1);
                    float size=.915f+.044f*std::sin(1.435f*key);
                    V p=n*radius+up*base;
                    person(p,key,active,!stand,stand&&(key%4!=1),a+pi,size);
                }
            }
        }
    }
};

void crowd(Mesh& mesh,Venue venue,bool live,float time=0,float energy=0){
    auto start=mesh.v.size();
    Crowd people{mesh,live,time,energy};
    if(venue==Venue::Arena)people.grandstand();
    else if(venue!=Venue::Gym)people.railCrowd(venue);
    // The ring is under the spots. The galleries sit under baffles.
    for(size_t j=start;j<mesh.v.size();++j){
        auto& v=mesh.v[j];
        const float depth=std::max(std::abs(v.p.x),std::abs(v.p.y));
        float spill=venue==Venue::Rooftop?.80f:venue==Venue::Arena?.59f:.55f;
        float light=spill*(1-.30f*smooth((depth-6.f)*.11f));
        v.ink.color=v.ink.color*Color{light*.86f,light*.94f,light};
    }
}

void crashBarriers(Mesh& m,bool cellar){
    for(int i=0;i<4;i++){
        V n=fwd(i*pi*.5f);
        float r=i==2?6.64f:5.32f;
        Face f{n*r,-n};
        for(int j=-2;j<=2;j++){
            if(i==2&&j==0)continue;
            float x=j*2.135f;
            for(float side:{-1.f,1.f}){
                V base=f.at(x+side*1.026f,0);
                m.tube(base,base+up*.94f,.027f,.026f,steel,7,false);
                m.obox(base+up*.029f,f.u*.054f,n*.227f,up*.026f,steel);
            }
            for(float z:{.218f,.933f})f.box(m,x,z,0,2.086f,.049f,.061f,steel,.009f);
            for(int k=-5;k<=5;k++)f.box(m,x+k*.18f,.579f,0,.023f,.671f,.032f,steel);
            f.box(m,x,.618f,.037f,1.639f,.397f,.032f,cellar?iron:charcoal);
            if(j==0){
                const char* brand=cellar?"PIER 9":"HIGHLINE";
                text(m,f.offset(x,.619f,.057f),brand,1.044f,.182f,cellar?tape:ice,1.57f,.096f);
            }else{
                for(int k=-2;k<=2;k++){
                    V p=f.at(x+k*.184f,.622f,.056f);
                    V dir=f.u*(k<0?-.071f:.071f)+up*.139f;
                    panel(m,p,dir,f.u*.038f,cellar?tint(tape,.59f):tint(steel,.72f));
                }
            }
        }
    }
}

void sparksOfLight(Mesh& m,Venue venue,float time,V eye,float energy){
    bool arenaScene=venue==Venue::Arena;
    int count=arenaScene?45:10;
    for(int j=0;j<count;j++){
        float cycle=2.64f+.413f*(j%9);
        float k=std::fmod(time+j*1.783f,cycle)/cycle;
        float gain=clamp(1-k*cycle*12.f);
        if(gain<=0 || energy<.062f*(j%10))continue;
        float r=arenaScene?8.75f+(j%5)*.941f:6.128f;
        float a=2.399963f*j;
        V c{};
        if(arenaScene)c=radial(a)*r+up*(2.334f+(j%5)*.462f);
        else c=V{4.31f*std::sin(a),r,1.768f+.17f*std::cos(a)};
        V n=unit(eye-c),u=unit(cross(up,n),east),v=cross(n,u);
        float span=(.055f+gain*.15f)*(.76f+.24f*energy);
        Paint emitter=ice;emitter.glow=2.47f+gain*1.95f;
        panel(m,c,u*span,v*(.008f*gain),emitter);
        panel(m,c+n*.002f,u*(.009f*gain),v*(span*.72f),emitter);
        panel(m,c+n*.004f,u*.022f,v*.019f,emitter);
    }
}

void passingRain(Mesh& m,float time,V eye){
    Rand rng{124761};
    for(int j=0;j<625;j++){
        float x=rng.real(-9,9),y=rng.real(-8,9);
        // Finish each particle's draws before visibility tests, so a drop
        // crossing the near plane cannot reseed all the drops behind it.
        float start=rng.real(),speed=rng.real(.74f,1.26f);
        float streak=rng.real(.22f,.72f);
        float fraction=std::fmod(start+time*speed,1.f);
        constexpr V drift{.479f,.111f,-7.33f};
        V startPoint{x,y,7.33f},p=startPoint+drift*fraction;
        constexpr float atMat=1-matZ/7.33f;
        V impact=startPoint+drift*atMat;
        bool onMat=std::abs(impact.x)<4.134f&&std::abs(impact.y)<4.134f;
        float contact=onMat?atMat:1.f;
        if(!onMat)impact=startPoint+drift;
        // On impact the streak gives way to a short expanding ripple. Keep
        // the previous ripple alive when the drop wraps to the top again.
        float age=fraction-contact;
        if(age<0)age+=1;
        if(j%3==1&&age<.174f*speed){
            float phase=age/(.174f*speed);
            Paint drop{0x7b92ab,.09f,.91f,Material::Water};
            m.ring(impact+up*.005f,.008f+.068f*phase,.0033f-.0029f*phase,drop,12);
        }
        if(fraction>=contact||len2(p-eye)<4)continue;
        V length=V{-.013f,-.0032f,.213f}*streak;
        V side=unit(cross(eye-p,length),east)*.0028f;
        m.tri(p,p+length+side,p+length-side,{0x90abbf,.233f,.56f,Material::Water});
    }
    for(int j=0;j<36;j++){
        float a=tau*j/36;
        V d=east*std::cos(a)+up*std::sin(a);
        float intensity=.5f+.5f*std::sin(a*3+time*1.5f);
        V c=wheelCenter-north*.79f+d*(wheelRadius-.41f);
        Paint color{mix(aqua.color,red.color,intensity),1.21f+intensity,.14f,Material::Light};
        panel(m,c,d*.156f,cross(d,north)*.291f,color);
    }
}

void atmosphere(Mesh& m,Venue venue,float time,V eye,float excitement){
    if(venue==Venue::Gym){
        fans(m,time);
        Rand random{37501};
        // Fine chalk dust is only picked out close to the sunlit window shafts.
        for(int j=0;j<178;j++){
            float h=std::fmod(random.real(0,6.36f)+time*.037f,6.36f)+1.036f;
            float y=random.real(-4.632f,4.23f)+h*.613f;
            V p{random.real(-.71f,2.51f)-h*.983f+.18f*std::sin(time*.92f+j),y,h};
            float size=random.real(.001f,.0059f);
            if(len2(eye-p)<.82f)continue;
            V n=unit(eye-p),u=unit(cross(up,n),east)*size;
            V v=cross(n,u);
            m.tri(p-u,p+u,p+v*1.47f,{0xfce1ab,.482f,.13f,Material::Fabric});
        }
        return;
    }
    crowd(m,venue,true,time,excitement);
    sparksOfLight(m,venue,time,eye,excitement);
    if(venue==Venue::Rooftop)passingRain(m,time,eye);
}

void floodlights(Hall& hall,V c,V direction,int cols,int rows,float pitch,Paint tint,float radius,float power){
    Mesh& m=hall.fixed;
    Face f{c,direction};
    f.box(m,0,0,-pitch*.32f,pitch*cols+.102f,pitch*rows+.11f,.157f,iron,.027f);
    f.patch(m,0,0,-pitch*.32f+.083f,pitch*cols+.049f,pitch*rows+.05f,black);
    for(int j=0;j<rows;j++)for(int i=0;i<cols;i++){
        V p=f.at(pitch*(i-(cols-1)*.5f),pitch*(j-(rows-1)*.5f));
        float r=pitch*.39f;
        m.tube(p-f.n*.137f,p+f.n*.048f,r*.56f,r,steel,12,false);
        m.ring(p+f.n*.047f,r,r*.085f,aluminum,16,f.n);
        m.tube(p-f.n*.121f,p+f.n*.026f,r*.531f,r*.817f,tint,12,true);
    }
    if(power>0)light(hall,c+f.n*.203f,tint,radius,power);
}

void roadCase(Mesh& m,V p,float w,float h,float d){
    roundedBox(m,p+up*(h*.5f),{w,d,h},.031f,charcoal);
    for(float z:{.029f,h*.77f,h-.026f}){
        m.box(p+up*z,{w+.008f,d+.008f,.029f},steel);
    }
    for(float x:{-1.f,1.f})for(float y:{-1.f,1.f}){
        V e=p+V{x*(w*.5f-.017f),y*(d*.5f-.017f)};
        m.box(e+up*(h*.5f),{.047f,.047f,h},steel);
        m.box(e+up*.033f,{.069f,.069f,.067f},aluminum);
        m.box(e+up*(h-.032f),{.066f,.066f,.067f},aluminum);
    }
    for(float side:{-1.f,1.f}){
        m.box(p+V{w*side*.297f,-d*.5f,h*.75f},{.064f,.036f,.116f},steel);
        m.box(p+V{side*w*.5f,0,h*.533f},{.018f,.253f,.143f},steel);
        m.box(p+V{side*(w*.5f+.01f),0,h*.533f},{.023f,.19f,.098f},black);
    }
    m.box(p+V{0,-d*.5f,h*.49f},{.28f,.029f,.034f},steel);
}

void parkingColumn(Mesh& m,V p,float height){
    constexpr Paint yellow{0xd39530,0,.19f,Material::Concrete};
    roundedBox(m,p+up*(height*.5f),{.884f,.884f,height},.046f,concrete);
    roundedBox(m,p+up*(height-.269f),{1.37f,1.37f,.533f},.051f,tint(concrete,.77f));
    for(V n:{north,east,-north,-east}){
        Face f{p+n*.447f,n};
        f.patch(m,0,1.294f,0,.797f,2.515f,yellow);
        f.patch(m,0,1.316f,.004f,.804f,2.311f,charcoal);
        for(int j=0;j<6;j++){
            V c=f.at(0,.471f+.34f*j,.006f);
            panel(m,c,f.u*.387f+up*.194f,up*.079f,yellow);
        }
        f.patch(m,0,2.998f,0,.797f,.838f,oxide);
        text(m,f.offset(0,2.998f,.009f),"B3",.542f,.428f,cream,1.36f);
    }
}

void dockVan(Mesh& m,V p,float heading,Paint lacquer){
    V n=fwd(heading),u=right(heading);
    Face body{p,n};
    body.box(m,0,.649f,-1.953f,1.871f,.743f,3.907f,lacquer,.116f);
    body.box(m,0,1.467f,-2.516f,1.846f,1.273f,2.79f,lacquer,.091f);
    body.box(m,0,1.509f,-1.269f,1.826f,1.165f,1.437f,lacquer,.063f);
    for(float side:{-1.f,1.f}){
        Face profile{body.at(side*.935f,0,-1.821f),u*side};
        profile.patch(m,-side*.762f,1.521f,0,.974f,.607f,glass);
        profile.box(m,-side*1.258f,1.386f,.119f,.277f,.263f,.106f,iron,.042f);
        profile.box(m,-side*1.258f,1.375f,.061f,.077f,.073f,.157f,iron);
        profile.patch(m,side*.852f,1.49f,0,1.679f,.517f,glass);
        profile.patch(m,side*.847f,1.475f,.022f,.039f,.541f,steel);
        profile.box(m,-side*.561f,1.049f,.012f,.191f,.031f,.032f,iron,.007f);
        profile.patch(m,0,.78f,.012f,3.544f,.101f,oxide);
        for(float depth:{-.831f,-3.11f}){
            V center=body.at(side*.873f,.36f,depth),d=u*side;
            m.tube(center-d*.113f,center+d*.111f,.354f,.354f,black,18,true);
            m.tube(center+d*.112f,center+d*.117f,.194f,.179f,steel,16,true);
            for(int i=0;i<6;i++){
                V boltDir=up*std::cos(i*tau/6)+n*std::sin(i*tau/6);
                bolt(m,center+d*.117f+boltDir*.1f,d,.022f,iron);
            }
        }
        body.patch(m,side*.629f,.791f,.012f,.422f,.212f,steel);
        body.patch(m,side*.609f,.791f,.017f,.337f,.169f,amber);
    }
    body.box(m,0,.448f,.026f,1.971f,.197f,.162f,iron,.045f);
    body.box(m,0,1.071f,-.213f,1.816f,.206f,.417f,lacquer,.045f);
    V a=body.at(0,1.138f,-.18f),b=body.at(0,2.053f,-.614f);
    m.quad(a-u*.849f,a+u*.849f,b+u*.849f,b-u*.849f,glass);
    for(float side:{-1.f,1.f})m.line(a+u*(side*.839f),b+u*(side*.839f),.035f,lacquer,6);
    body.box(m,0,2.053f,-1.257f,1.872f,.124f,1.496f,lacquer,.041f);
    for(int j=0;j<5;j++)body.patch(m,0,.627f+j*.058f,.015f,.726f,.033f,iron);
}

void parkingPerimeter(Hall& hall,Face wall){
    Mesh& m=hall.fixed;
    constexpr Paint band{0x9a4931,0,.16f,Material::Concrete};
    constexpr Paint soot{0x302f2a,0,.08f,Material::Concrete};
    wall.patch(m,0,.578f,.003f,30.14f,1.15f,soot);
    wall.patch(m,0,1.211f,.003f,30.14f,.109f,band);
    wall.patch(m,0,1.313f,.003f,30.14f,.036f,tape.as(Material::Concrete));
    for(float height:{3.88f,4.081f}){
        V a=wall.at(-15,height,.216f);
        m.tube(a,a+wall.u*30,.077f,.077f,height>4?oxide:steel,8,false);
    }
    for(int j=-6;j<=6;j++){
        float x=j*2.36f;
        wall.box(m,x,3.988f,.111f,.057f,.517f,.371f,iron);
        if(j%2==0)wall.box(m,x,2.61f,.041f,.441f,5.22f,.094f,tint(concrete,.66f));
    }
    for(float side:{-1.f,1.f}){
        Face inlet=wall.offset(7.33f*side,2.787f,.086f);
        inlet.box(m,0,0,0,3.443f,1.229f,.159f,iron);
        inlet.patch(m,0,0,.081f,3.347f,1.128f,black);
        for(int j=-4;j<=4;j++){
            V slat=inlet.at(0,j*.112f,.091f);
            m.obox(slat,inlet.u*1.637f,up*.017f+inlet.n*.033f,up*.009f-inlet.n*.005f,steel);
        }
        for(int j=-2;j<=2;j++)inlet.box(m,j*.744f,0,.141f,.027f,1.118f,.037f,iron);

        Face door=wall.offset(11.874f*side,0,.117f);
        door.box(m,0,1.144f,0,1.348f,2.288f,.241f,iron);
        door.box(m,0,1.106f,.128f,1.181f,2.212f,.05f,enamel);
        door.patch(m,0,1.625f,.155f,.421f,.544f,aluminum);
        door.patch(m,0,1.621f,.157f,.364f,.493f,glass);
        door.box(m,0,.932f,.226f,1.071f,.074f,.116f,steel,.011f);
        door.box(m,0,2.525f,.143f,.741f,.268f,.181f,iron);
        door.patch(m,0,2.525f,.238f,.673f,.211f,{0x329981,.555f,.13f,Material::Light});
        text(m,door.offset(0,2.519f,.24f),"EXIT",.423f,.117f,white,1.24f);
        for(int j=0;j<3;j++){
            V p=door.at(-side*(1.589f+j*.331f),1.804f);
            for(float s:{-1.f,1.f}){
                panel(m,p+up*(s*.11f),door.u*.059f,up*.11f-door.u*(s*side*.102f),tape);
            }
        }
        V source=wall.at(side*8.264f,3.608f,.849f);
        for(float s:{-1.f,1.f})m.line(source+wall.u*(s*.806f),source+wall.u*(s*.806f)+up*1.629f,.018f,steel,5);
        fluorescent(hall,source,wall.u,1.933f,side>0?ice:amber,1.723f);
    }
}

void garage(Hall& hall){
    Mesh& m=hall.fixed;
    constexpr Paint floor{0x4b4841,0,.49f,Material::Concrete};
    constexpr Paint line{0xd9cc90,0,.28f,Material::Concrete};
    constexpr float ceiling=5.263f;
    panel(m,{},east*17,north*16,floor);
    panel(m,up*ceiling,north*16,east*17,concrete);
    for(int i=-5;i<=5;i++){
        float x=2.91f*i;
        for(float side:{-1.f,1.f}){
            panel(m,{x,side*10.174f,.003f},east*.053f,north*4.1f,line);
            panel(m,{x+1.43f,side*13.871f,.003f},east*1.37f,north*.058f,line);
        }
    }
    for(int j=-4;j<=4;j++){
        float y=j*3.39f;
        m.box({0,y,ceiling-.183f},{34,.683f,.374f},tint(concrete,.92f));
        for(float side:{-1.f,1.f}){
            if(j%2==0)fluorescent(hall,{side*3.47f,y,ceiling-.582f},east,2.46f,
                                  j==0?white:ice,std::abs(j)<3?2.31f:0);
        }
    }
    for(int i=0;i<6;i++){
        float x=(i<3?-1.f:1.f)*(4.77f+(i%3)*.267f);
        V a{x,-15.7f,4.643f};
        m.tube(a,a+north*31.4f,.084f,.084f,i%3?oxide:steel,10,false);
        for(int j=-4;j<=4;j++){
            V c{x,j*3.39f,4.643f};
            m.tube(c-north*.071f,c+north*.071f,.109f,.109f,iron,10,false);
            m.line(c,c+up*.294f,.026f,iron,6);
        }
    }
    for(float side:{-1.f,1.f}){
        for(float sign:{-1.f,1.f}){
            parkingColumn(m,{5.316f*side,sign*8.259f},ceiling);
            parkingColumn(m,{11.61f*side,sign*8.259f},ceiling);
        }
        parkingColumn(m,{10.253f*side,0},ceiling);
        m.box({side*15.39f,0,2.6f},{.421f,32,5.35f},tint(concrete,.63f));
        dockVan(m,{side*8.48f,8.78f},pi+side*.26f,side>0?steel:enamel);
        dockVan(m,{side*8.65f,-6.21f},-side*.66f,steel);
        V c{side*6.317f,7.57f,3.034f};
        m.line(c,c+up*1.817f,.054f,iron,7);
        floodlights(hall,c,-c+up,2,2,.339f,side>0?amber:ice,8.1f,3.74f);
        roadCase(m,{side*6.087f,6.013f},1.13f,.738f,.769f);
        roadCase(m,{side*6.087f,6.014f,.74f},.912f,.5f,.654f);
        cable(m,{side*5.02f,-8.09f,4.176f},{side*5.02f,8.09f,4.426f},.516f,.036f,black);
        for(int j=-2;j<=2;j++){
            lampShade(hall,{side*6.91f,j*3.39f,3.327f},1.56f,.91f,amber,j%2?1.71f:0);
        }
    }
    Face back{{0,10.111f,0},-north};
    back.box(m,0,2.421f,-.071f,9.25f,4.851f,.183f,iron);
    for(int j=0;j<40;j++)back.box(m,0,.069f+.119f*j,.043f,8.921f,.073f,.051f,steel);
    back.box(m,0,3.058f,.158f,7.736f,2.083f,.087f,charcoal.as(Material::Fabric));
    text(m,back.offset(0,3.213f,.211f),"PIER 9",4.059f,.914f,tape,1.896f,.149f);
    text(m,back.offset(0,2.427f,.211f),"FIGHT NIGHT",3.23f,.231f,canvas,1.51f,.088f);
    for(float side:{-1.f,1.f}){
        for(int i=0;i<3;i++){
            V p=back.at(side*(2.441f+.358f*i),3.11f,.206f);
            panel(m,p,up*.624f+east*(side*.19f),east*.096f,oxide);
        }
        fluorescent(hall,back.at(2.336f*side,4.226f,.645f),east,1.87f,amber,2.512f);
    }
    m.box({0,-15.82f,2.6f},{32,.23f,5.29f},concrete);
    m.box({0,15.82f,2.6f},{32,.23f,5.29f},tint(concrete,.63f));
    for(V n:{north,east,-north,-east}){
        float span=n.x==0?15.705f:15.1795f;
        parkingPerimeter(hall,{-n*span,n});
    }
    crashBarriers(m,true);
    crowd(m,Venue::Garage,false);
    light(hall,{-3.37f,1.469f,3.67f},amber,7.43f,2.23f);
    light(hall,{3.76f,-2.51f,3.36f},ice,8.81f,1.92f);
}

void truss(Mesh& m,V a,V b,float width,int cells,Paint p){
    V axis=unit(b-a);
    V u=unit(cross(axis,up),east)*(width*.5f);
    V v=unit(cross(axis,u))*(width*.5f);
    float radius=width*.062f;
    for(float s:{-1.f,1.f}){
        for(float t:{-1.f,1.f})m.line(a+u*s+v*t,b+u*s+v*t,radius,p,6);
        for(int k=0;k<cells;k++){
            V from=mix(a,b,k/float(cells)),to=mix(a,b,(k+1)/float(cells));
            float w=k%2?-1.f:1.f;
            m.line(from+u*s+v*w,to+u*s-v*w,radius*.52f,p,4);
            m.line(from+v*s+u*w,to+v*s-u*w,radius*.52f,p,4);
        }
    }
}

void canopy(Mesh& m,V p,Paint fabric){
    V apex=p+up*2.869f;
    m.tube(p,apex+up*.054f,.033f,.025f,steel,8,true);
    for(int j=0;j<10;j++){
        V a=radial(j*tau/10),b=radial((j+1)*tau/10);
        V x=apex+a*.611f-up*.146f,y=apex+b*.611f-up*.146f;
        V e=apex+a*.921f-up*.316f,f=apex+b*.921f-up*.316f;
        m.tri(apex,x,y,fabric);
        m.quad(x,e,f,y,tint(fabric,.88f));
        m.line(apex,x,.012f,steel,5);
        m.line(x,e,.012f,steel,5);
        m.line(e,f,.009f,cream,4);
    }
}

void airHandler(Mesh& m,V p,V normal){
    Face f{p,normal};
    f.box(m,0,.657f,0,2.05f,1.292f,1.21f,tint(steel,.79f),.047f);
    f.box(m,0,.101f,0,2.094f,.16f,1.264f,iron,.018f);
    f.box(m,0,1.321f,0,2.161f,.084f,1.287f,steel,.016f);
    f.patch(m,0,.723f,.608f,1.867f,1.017f,charcoal);
    for(int k=0;k<12;k++)f.box(m,0,.288f+k*.079f,.636f,1.847f,.037f,.086f,steel);
    for(float x:{-.63f,.63f})f.box(m,x,.721f,.683f,.043f,1.086f,.054f,iron);
    V exhaust=p+up*1.361f;
    m.tube(exhaust,exhaust+up*.282f,.406f,.406f,steel,16,true);
    m.tube(exhaust+up*.281f,exhaust+up*.297f,.365f,.365f,black,16,true);
    for(int i=1;i<=5;i++)m.ring(exhaust+up*.308f,i*.071f,.009f,steel,24);
}

void highlineSign(Hall& hall){
    Mesh& m=hall.fixed;
    constexpr Paint rose{0xff3867,1.51f,.27f,Material::Light};
    Face board{{4.559f,9.745f,3.639f},-north};
    for(float side:{-1.f,1.f}){
        V base=board.at(2.736f*side,-3.639f,-.305f);
        truss(m,base,base+up*4.29f,.282f,10,iron);
        m.line(base-north*.741f,base+up*2.27f,.043f,steel,7);
    }
    board.box(m,0,0,0,6.986f,1.589f,.216f,iron,.054f);
    board.patch(m,0,0,.113f,6.838f,1.461f,black);
    for(int j=-12;j<=12;j++)board.patch(m,j*.269f,0,.118f,.013f,1.401f,tint(steel,.52f));
    text(m,board.offset(0,0,.122f),"HIGHLINE",5.635f,.869f,oxide,2.237f,.179f);
    text(m,board.offset(0,0,.129f),"HIGHLINE",5.635f,.869f,rose,1.625f,.179f);
    for(float s:{-1.f,1.f}){
        board.box(m,0,s*.692f,.133f,6.71f,.033f,.048f,aqua);
        board.box(m,3.357f*s,0,.133f,.033f,1.374f,.048f,aqua);
    }
    light(hall,board.at(0,-.376f,.863f),rose,7.937f,2.61f);
}

void roof(Hall& hall){
    Mesh& m=hall.fixed;
    skyline(m,true);
    constexpr Paint floor{0x48505e,0,.838f,Material::Concrete};
    constexpr Paint rose{0xff3570,1.44f,.13f,Material::Light};
    roundedBox(m,{0,0,-.353f},{22.132f,22.132f,.704f},.061f,floor);
    Rand random{95818};
    for(int j=0;j<121;j++){
        float x=random.real(-10.9f,10.9f),y=random.real(-10.9f,10.9f);
        if(std::abs(x)<4.53f&&std::abs(y)<4.53f)continue;
        float radius=random.real(.1f,.471f);
        V p{x,y,.001f},old=p+east*radius;
        for(int k=1;k<=11;k++){
            float angle=tau*k/11;
            V next=k==11?p+east*radius:p+V{std::cos(angle),std::sin(angle)*.69f}*(radius*random.real(.71f,1.23f));
            m.tri(p,old,next,{0x344858,0,.941f,Material::Water});
            old=next;
        }
    }
    for(V n:{north,east,-north,-east}){
        Face f{n*10.81f,-n};
        f.box(m,0,.169f,0,21.68f,.34f,.31f,concrete,.022f);
        handrail(m,f.at(-10.8f,.339f),f.at(10.8f,.339f),1.07f,14,iron,true);
        f.box(m,0,.397f,.131f,21.54f,.037f,.042f,aqua);
        f.box(m,0,.009f,.782f,20.743f,.017f,.316f,iron);
        for(int j=-49;j<=49;j++)f.box(m,j*.209f,.023f,.782f,.041f,.016f,.319f,steel);
        f.box(m,-4.41f,.016f,1.101f,1.763f,.011f,.079f,tape);
    }
    for(float s:{-1.f,1.f}){
        V left{7.64f*s,6.58f},rightSide{8.561f*s,-5.98f};
        for(V base:{left,rightSide}){
            truss(m,base,base+up*5.739f,.381f,13,steel);
            V axis=unit(-base),lateral=cross(up,axis);
            m.obox(base+up*.103f,east*.508f,north*.528f,up*.11f,iron);
            Paint fixture=base.y*s>0?rose:ice;
            floodlights(hall,base+up*5.217f+axis*.257f,axis-up*.497f,4,2,.333f,fixture,12,4.263f);
            for(float t:{-1.f,1.f}){
                V p=base+axis*.348f+lateral*(t*.208f)+up*.218f;
                m.tube(p,p+up*4.197f,.026f,.026f,fixture,7,true);
            }
        }
        cable(m,left+up*5.736f,rightSide+up*5.736f,1.359f,.024f,black);
        for(int i=0;i<15;i++){
            float t=(i+.5f)/15;
            V lamp=mix(left,rightSide,t)+up*(5.73f-4*t*(1-t)*1.359f);
            m.line(lamp,lamp-up*.131f,.014f,black,4);
            m.ball(lamp-up*.164f,{.053f,.053f,.075f},amber,8,4);
        }
        V fan{9.36f*s,1.59f};
        airHandler(m,fan,east*(-s));
        airHandler(m,fan-north*2.31f,east*(-s));
        canopy(m,{s*4.603f,7.391f},(s>0?oxide:enamel).as(Material::Fabric));
        canopy(m,{s*7.111f,-3.714f},tint(iron,.79f).as(Material::Fabric));
        roadCase(m,{6.94f*s,5.557f},1.069f,.779f,.753f);
        roadCase(m,{6.367f*s,-5.273f},.96f,.671f,.741f);
        light(hall,{5.23f*s,.36f,1.177f},s>0?rose:aqua,6.341f,2.79f);
        light(hall,{2.617f*s,-1.346f,4.613f},white,8.418f,2.46f);
    }
    highlineSign(hall);
    crashBarriers(m,false);
    crowd(m,Venue::Rooftop,false);
}

void drum(Mesh& m,float radius,float upper,float lower,Paint paint){
    m.tube(up*lower,up*upper,radius,radius,paint,144,false);
}

void terraces(Mesh& m){
    constexpr Paint tread{0x373f53,0,.143f,Material::Concrete};
    constexpr Paint rail{0x34456a,.043f,.36f,Material::Metal};
    constexpr Paint stripLight{0x718cfa,.947f,.21f,Material::Light};
    panel(m,{},east*19,north*19,{0x202332,0,.286f,Material::Rubber});
    float oldHeight=0;
    for(int j=0;j<10;j++){
        bool upper=j>=7;
        float radius=upper?15.38f+(j-7)*.948f:7.53f+j*.941f;
        float z=upper?4.39f+(j-7)*.49f:.22f+j*.46f;
        float depth=upper?.948f:.941f;
        if(j==7){
            m.ring(up*oldHeight,(13.517f+14.78f)*.5f,1.264f,tread,144);
            drum(m,14.78f,3.921f,oldHeight,rail);
            drum(m,14.778f,3.011f,2.978f,stripLight);
            drum(m,14.778f,3.876f,3.818f,stripLight);
            oldHeight=3.921f;
        }
        drum(m,radius-.6f,z,oldHeight,tread);
        m.ring(up*z,radius-.6f+depth*.5f,depth,tread,144);
        for(int section=0;section<8;section++){
            float a=tau*(section+.5f)/8;
            V n=fwd(a),u=right(a),mid=n*(radius-.816f);
            float step=(z-oldHeight)*.5f;
            m.obox(mid+up*(oldHeight+.5f*step),n*.229f,u*.462f,up*(step*.5f),tread);
            m.obox(mid+up*(oldHeight+step)+n*(-.203f),n*.021f,u*.401f,up*.008f,stripLight);
            for(float t:{-.41f,.41f}){
                V base=n*(radius-.39f)+u*t+up*z;
                m.line(base,base+up*.871f,.019f,rail,6);
                if(j!=6&&j!=9)m.line(base+up*.871f,base+up*(.871f+(upper?.49f:.46f))+n*depth,.029f,rail,6);
            }
        }
        oldHeight=z;
    }
    drum(m,17.615f,13.93f,oldHeight,iron);
    for(int section=0;section<16;section++){
        V n=fwd(tau*(section+.5f)/16),u=cross(up,n);
        V c=n*17.58f;
        m.obox(c+up*9.431f,u*.086f,n*.257f,up*3.961f,steel);
        m.obox(c+up*8.769f,u*.031f,n*.283f,up*1.921f,stripLight);
        V post=n*14.612f;
        Face panelFace{post+up*3.428f,-n};
        panelFace.box(m,0,0,0,3.94f,.639f,.074f,charcoal);
        if(section%2==0)text(m,panelFace.offset(0,0,.04f),"BAY ARENA",2.429f,.297f,ice,1.49f,.083f);
        else{
            for(int j=-5;j<=5;j++){
                V p=panelFace.at(j*.323f,0,.044f);
                panel(m,p,up*.199f-u*.116f,u*.076f,j%2?stripLight:gold);
            }
        }
    }
}

void jumbotron(Hall& hall,V n){
    Mesh& m=hall.fixed;
    V c=n*13.761f+up*6.752f;
    Face f{c,unit(-n-up*.14f)};
    constexpr Paint goldLED{0xffc975,.913f,.31f,Material::Light};
    constexpr Paint banner{0x13254c,.078f,.28f,Material::Metal};
    f.box(m,0,0,0,9.423f,2.783f,.379f,iron,.068f);
    f.patch(m,0,0,.192f,9.247f,2.608f,black);
    f.patch(m,0,0,.195f,9.116f,2.527f,banner);
    for(float side:{-1.f,1.f}){
        f.patch(m,0,1.209f*side,.202f,9.06f,.036f,goldLED);
        f.patch(m,side*4.43f,0,.202f,.037f,2.418f,goldLED);
        for(int j=0;j<3;j++){
            V mid=f.at(side*(3.913f+j*.214f),0,.205f);
            panel(m,mid,up*.819f+f.u*(side*.212f),f.u*.047f,j==1?goldLED:deepBlue);
        }
        portCrownLogo(m,f.offset(side*3.27f,0,.21f),goldLED,.843f);
        V joint=f.at(side*3.852f,1.263f,-.092f);
        m.line(joint,joint+up*5.88f,.049f,steel,7);
        m.line(joint,joint+up*4.47f+n*2.604f,.037f,steel,7);
    }
    text(m,f.offset(0,.263f,.216f),"PORT CROWN",5.01f,.753f,white,1.89f,.093f);
    text(m,f.offset(0,-.569f,.216f),"BAY ARENA",2.681f,.296f,goldLED,1.481f);
    V boom=c+up*1.612f;
    truss(m,boom-f.u*4.671f,boom+f.u*4.671f,.301f,14,iron);
}

void commentaryBox(Mesh& m,float side){
    V p{3.479f*side,5.286f};
    roundedBox(m,p+up*.736f,{2.584f,.746f,.074f},.014f,iron);
    m.box(p+up*.386f,{2.39f,.66f,.72f},charcoal);
    Face f{p-north*.341f,-north};
    f.patch(m,0,.405f,0,2.315f,.501f,deepBlue);
    text(m,f.offset(0,.401f,.003f),"BAY ARENA",1.512f,.231f,cream,1.571f,.076f);
    for(float sign:{-1.f,1.f}){
        V seat=p+north*.738f+east*(sign*.577f);
        m.box(seat+up*.396f,{.48f,.399f,.078f},iron);
        m.box(seat+up*.183f,{.083f,.094f,.372f},steel);
        m.box(seat+up*.578f+north*.182f,{.49f,.07f,.376f},iron);
        Pose judge;judge.kind=Kind::Spectator;judge.move=Move::Sit;judge.detail=0;
        judge.pos=seat;judge.angle=pi;judge.variant=(side<0?8:16)+(sign<0?2:5);
        drawActor(m,judge);
        V monitor=p+east*(sign*.581f)+up*.788f;
        m.line(monitor,monitor+up*.225f,.023f,steel,6);
        roundedBox(m,monitor+up*.247f,{.377f,.056f,.237f},.017f,black);
        panel(m,monitor+up*.247f+north*.031f,-east*.167f,up*.093f,tint(ice,.64f));
        drink(m,monitor+east*.321f,deepBlue);
    }
}

void arena(Hall& hall){
    Mesh& m=hall.fixed;
    terraces(m);
    for(V n:{north,east,-north,-east}){
        jumbotron(hall,n);
        V u=cross(up,n);
        truss(m,n*4.82f+u*4.82f+up*8.69f,n*4.82f-u*4.82f+up*8.69f,.433f,16,steel);
        for(float offset:{-2.47f,0.f,2.47f}){
            V p=n*4.82f+u*offset+up*8.013f;
            m.line(p,p+up*.665f,.061f,iron,8);
            floodlights(hall,p,-n-up*1.5f,4,2,.364f,white,12.94f,offset==0?2.739f:0);
        }
    }
    for(int j=0;j<8;j++){
        float angle=tau*(j+.5f)/8+(j%2?-.131f:.131f);
        V n=fwd(angle),u=right(angle);
        V pole=n*11.941f+up*7.314f;
        truss(m,pole,pole+up*5.97f,.318f,12,iron);
        for(float s:{-1.f,1.f}){
            V bank=pole+u*(s*.918f)-up*.887f;
            m.line(pole+up*1.198f,bank,.083f,steel,6);
            floodlights(hall,bank,-n-up*.421f,4,3,.333f,j%2?ice:white,8.814f,s>0?1.969f:0);
        }
        V ceiling=n*17.24f+up*12.67f;
        truss(m,ceiling,up*12.67f,.511f,24,iron);
        cable(m,n*7.31f+up*12.681f,n*6.81f+up*8.743f,.074f,.042f,steel);
        V farSide=n*14.14f+up*6.35f;
        light(hall,farSide,j%2?ice:Paint{0x9571f8},8.759f,2.61f);
    }
    panel(m,up*13.423f,north*18,east*18,black);
    for(float side:{-1.f,1.f}){
        commentaryBox(m,side);
        light(hall,{side*3.766f,-2.481f,4.418f},side>0?ice:white,8.938f,2.28f);
        light(hall,{side*3.48f,3.119f,3.52f},side<0?ice:amber,7.317f,1.671f);
    }
    crowd(m,Venue::Arena,false);
}

#include "AfterBell.inl"
} // namespace tideway

void Hall::finish(int branch){
    paid=branch>=2;
    if(paid){
        build(Venue::Gym);
        if(branch==3)tideway::morning::kettle(fixed);
        else tideway::morning::shoes(fixed,true);
    }else{
        venue=Venue::Gym;
        fixed.clear();solids.clear();lights.clear();
        if(branch==1)tideway::morning::upstairsRoom(*this);
        else tideway::morning::viaduct(*this);
    }
    lastMorning=branch;
}
void Hall::build(Venue location){
    lastMorning=-1;venue=location;
    fixed.clear();solids.clear();lights.clear();
    // Approximate upper bounds avoid a second large allocation at venue changes.
    const std::size_t budget=venue==Venue::Arena?428000:venue==Venue::Gym?158000:125000;
    fixed.reserve(budget);
    tideway::ring(*this);
    switch(venue){
    case Venue::Gym: tideway::gym(*this); break;
    case Venue::Garage: tideway::garage(*this); break;
    case Venue::Rooftop: tideway::roof(*this); break;
    case Venue::Arena: tideway::arena(*this); break;
    }
}
void Hall::animate(Mesh& out,float time,V eye,float excitement,bool match)const{
    if(lastMorning==0){tideway::morning::arrival(out,time);return;}
    if(lastMorning==1)return;
    tideway::ropes(out,venue,eye,match);
    tideway::atmosphere(out,venue,time,eye,clamp(excitement));
}

} // namespace siraj
