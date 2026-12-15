// Street trees at the western fish stalls. Cluster centres grow out from
// the existing twigs. A separate seed keeps every shop, route and shadow
// caster outside these three crowns identical at lower quality settings.
namespace maples {
struct Leaf {
    V start,along,right,middle;
    void draw(Mesh& m,Paint ink)const {
        // Five pointed lobes. A low ridge from stem to tip lets a single
        // blade take two tones from the light even at a grazing angle.
        const V root=start;
        const V tip=start+along;
        const V mid=start+along*.372f+middle;
        for(float s:{-1.f,1.f}){
            V off=right*s;
            V a=start+along*.217f+off*.804f;
            V b=start+along*.371f+off*.38f+middle*.65f;
            V c=start+along*.767f+off*.66f;
            V d=start+along*.607f+off*.249f+middle*.52f;
            Paint base=tint(ink,.794f+.063f*s);
            if(s>0){
                m.tri(root,a,mid,base);m.tri(a,b,mid,base);
                m.tri(b,c,mid,ink);m.tri(c,d,mid,ink);m.tri(d,tip,mid,ink);
            }else{
                m.tri(root,mid,a,base);m.tri(a,mid,b,base);
                m.tri(b,mid,c,ink);m.tri(c,mid,d,ink);m.tri(d,mid,tip,ink);
            }
        }
    }
};
Paint autumn(Rand& dice,float copper,float sun){
    // Recent growth is redder at the outer tips. A little translucence
    // under the canopy keeps the silhouettes legible against the shop.
    Color shade=mix(rgb(0x5b5322),rgb(0x873124),copper);
    Color bright=mix(rgb(0xd39229),rgb(0xe84b18),copper);
    Paint paint{mix(shade,bright,clamp(sun)),.061f,.146f,S::Leaf};
    return tint(paint,dice.real(.64f,1.252f));
}
void spray(Mesh& m,V joint,V leading,V base,float r,int tree,Rand& dice){
    Paint bark{0x5b4133,0,.16f,S::Wood};
    const float red=tree==2?.87f:tree==1?.37f:.6f;
    V out=unit(leading.xy());
    if(len2(out)<.3f)out=east;
    const float pitch=dice.real(-.22f,.26f);
    // Side shoots fork from a visible, tapering limb. Vary elevation
    // along it and alternate the facing of successive leaf pairs.
    V tip=base+out*dice.real(.473f,.824f)*r+up*pitch*r;
    m.tube(joint,tip,.014f*r,.0058f*r,bark,4,false);
    for(int k=0;k<7;++k){
        V fork=mix(joint,tip,.277f+k*.115f);
        V d=compass(k*2.394f+dice.real(-.51f,.51f));
        V extension=unit(d+out*.367f+up*dice.real(-.83f,.793f));
        float span=r*dice.real(.41f,.953f);
        V farEnd=fork+extension*span;
        m.tube(fork,farEnd,.0069f*r,.0016f*r,bark,3,false);
        const float tone=dice.real(-.36f,.06f)+extension.z*.17f;
        for(int i=0;i<14;i++){
            float t=.312f+.686f*i/13.f;
            V petiole=mix(fork,farEnd,t);
            const float angle=2.44f*i+dice.real(-.36f,.36f);
            V spread=compass(angle);
            float size=dice.real(.115f,.216f)*clamp(.75f+.297f*r,.826f,1.135f);
            V axis=unit(spread+extension*.63f+up*dice.real(-.832f,.413f));
            const V twist=unit(cross(axis,up)+up*dice.real(-.51f,.51f));
            V across=unit(twist-axis*dot(axis,twist));
            V camber=unit(cross(across,axis))*(size*.077f);
            Leaf blade{petiole,axis*size,across*size*.69f,camber};
            blade.draw(m,autumn(dice,red,t+tone));
        }
    }
}
// The espalier on the corner is allowed to grow out over the gutter.
// Raise the lower limb above the passing vehicles and fan it west.
// Each shoot joins the branch at a different stage of its taper.
void stallCanopy(Mesh& m,V elbow,Rand& dice){
    const Paint bark{0x614238,0,.16f,S::Wood};
    V a=elbow+V{-.69f,-.82f,.861f};
    V b=a+V{-.76f,-1.067f,.703f};
    V c=b+V{-.856f,-.99f,.115f};
    V e=c+V{-.956f,-.423f,-.041f};
    m.tube(elbow,a,.127f,.106f,bark,7,false);
    m.tube(a,b,.118f,.08f,bark,6,false);
    m.tube(b,c,.087f,.048f,bark,6,false);
    m.tube(c,e,.056f,.02f,bark,5,false);
    for(int k=0;k<8;++k){
        V anchor=k<3?mix(a,b,k*.334f):k<6?mix(b,c,(k-3)*.334f):mix(c,e,(k-6)*.64f);
        float sign=(k%2==0)?-1.f:1.f;
        V dir=unit(V{-.72f-sign*.916f,-.87f+sign*.792f,.17f+.08f*sign});
        V mid=anchor+dir*dice.real(.58f,.87f)+up*dice.real(.06f,.19f);
        V fork=mid+dir*dice.real(.46f,.721f);
        m.tube(anchor,mid,.044f-.0032f*k,.018f,bark,5,false);
        m.tube(mid,fork,.022f,.008f,bark,4,false);
        spray(m,mid,dir+east*.391f,mid+up*.044f,.868f,2,dice);
        spray(m,fork,dir,fork-up*.053f,.78f,k%3==0?0:2,dice);
    }
}
void underTree(Mesh& m,V root,int tree,Rand& dice){
    // Most of the wet leaves collect against the curb. Give the drain
    // grates and the painted strip clearance so there is no z fighting.
    for(int i=0;i<104;i++){
        float stretch=dice.real(-4.7f,4.7f);
        float x=root.x+stretch;
        if(x< -36.88f||x> -3.65f||(root.y>0&&x> -21.37f&&x< -14.64f))continue;
        bool curb=i%5!=0;
        float y=(root.y<0?-1.f:1.f)*(curb?3.715f-sq(dice.real())*.963f:dice.real(4.31f,5.53f));
        V start{x,y,curb?-.0146f:.002f};
        float height=dice.real(.0031f,.0146f);
        V along=compass(dice.real(0,tau))*dice.real(.064f,.144f);
        Leaf blade{start,along+up*(height*.49f),cross(along,up)*.641f,up*height};
        blade.draw(m,tint(autumn(dice,tree==2?.799f:.365f,dice.real(.27f,.991f)),.691f));
    }
}
}
