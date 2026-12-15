// Tideway's old training ring. The mat, welt and skirt are built once with
// the hall. Each rope is owned by its existing camera-culled side.
namespace ringcloth {
constexpr float lip=4.103f;
constexpr float roll=.032f;

Paint faded(Paint p,Color dye,float fraction){
    p.color=mix(p.color,dye,fraction);
    return p;
}

// Let one end of a scraped stroke taper back into the original dye.
void streak(Mesh& m,V p,V along,V width,Paint ground,Paint scar){
    auto first=uint32_t(m.v.size());
    m.quad(p-along-width*.24f,p+along-width*.71f,p+along+width*.31f,p-along+width,scar);
    if(m.v.size()==first+4){
        m.v[first].ink.color=mix(ground.color,scar.color,.28f);
        m.v[first+2].ink.color=mix(ground.color,scar.color,.48f);
    }
}

// Broad changes in the dye and polish survive at shoulder height. The original
// canvas atlas supplies the finer weave, in the same coordinates as the print.
Paint nap(V p,Paint cloth,float variation){
    float r=len(p.xy());
    float traffic=smooth((r-.35f)*.86f)*smooth((3.86f-r)*.88f);
    float ripple=.45f*std::sin(3.1f*p.x+1.65f*p.y)+.24f*std::cos(6.6f*p.y-2.2f*p.x);
    float wear=clamp(.23f+.39f*traffic+.29f*ripple+.23f*variation);
    cloth.gloss=.135f+.24f*wear;
    return faded(tint(cloth,.84f+.071f*variation+.079f*ripple),rgb(0x9a9881),.26f*wear);
}

void deck(Mesh& m,Paint cloth){
    constexpr int count=40;
    Rand dye{0x8239e71u};
    auto first=uint32_t(m.v.size());
    for(int j=0;j<=count;j++)for(int i=0;i<=count;i++){
        // Jitter only the sample locations. All vertices stay on the exact
        // gameplay plane and the perimeter matches the rolled binding.
        auto step=[&](int k){
            float x=i&&j&&i<count&&j<count ? k+dye.real(-.20f,.20f) : float(k);
            return lip*(2*x/count-1);
        };
        V p{step(i),step(j),matZ};
        V n=unit({dye.real(-.031f,.031f),dye.real(-.032f,.032f),1});
        m.v.push_back({p,n,nap(p,cloth,dye.real(-1,1))});
        if(i&&j){
            uint32_t d=first+j*(count+1)+i,a=d-(count+2),b=a+1,c=d-1;
            if((i+j)%2)m.idx.insert(m.idx.end(),{a,b,c,c,b,d});
            else m.idx.insert(m.idx.end(),{a,b,d,a,d,c});
        }
    }
    // A miter at each corner closes the underside beneath the turnbuckles.
    panel(m,up*(matZ-.106f),north*lip,east*lip,tint(cloth,.54f));
    for(V n:{north,east,-north,-east}){
        V u=cross(up,n);
        auto rim=[&](float x,float out,float drop){
            return n*(lip+out)+u*(x*(lip+out))+up*(matZ-drop);
        };
        auto a=rim(-1,0,.106f),b=rim(1,0,.106f);
        auto c=rim(1,roll,.074f),d=rim(-1,roll,.074f);
        m.quad(a,b,c,d,tint(cloth,.61f));
        m.quad(d,c,rim(1,roll,roll),rim(-1,roll,roll),tint(cloth,.79f));
        // The rolled canvas has been rubbed through to the buff backing in
        // patches. Two curved strips share the same wear at their join.
        constexpr float bulge=roll*.70710678f;
        Paint old=cloth;
        auto strip=[&](V p,V q,V r,V s,Paint left,Paint right,V lower,V upper){
            uint32_t k=uint32_t(m.v.size());
            m.v.insert(m.v.end(),{{p,lower,left},{q,lower,right},{r,upper,right},{s,upper,left}});
            m.idx.insert(m.idx.end(),{k,k+1,k+2,k,k+2,k+3});
        };
        V mid=unit(n+up);
        for(int i=0;i<count;i++){
            float x=i*2.f/count-1,y=(i+1)*2.f/count-1;
            Paint rubbed=faded(tint(cloth,dye.real(.59f,.95f)),rgb(0xba996d),dye.real(0,.43f));
            V p=rim(x,bulge,roll-bulge),q=rim(y,bulge,roll-bulge);
            strip(rim(x,roll,roll),rim(y,roll,roll),q,p,old,rubbed,n,mid);
            strip(p,q,rim(y,0,0),rim(x,0,0),old,rubbed,mid,up);
            old=rubbed;
        }
        for(int i=0;i<54;i++){
            float x=dye.real(-3.85f,3.85f);
            float h=dye.real(.003f,.009f),w=dye.real(.009f,.10f);
            Paint worn=faded(cloth,rgb(0xd6b483),dye.real(.22f,.71f));
            V q=n*(lip+roll)+u*x+up*(matZ-roll);
            V lower=up*bulge-n*(roll-bulge);
            V upper=up*(roll-bulge)-n*bulge;
            V slope=i%3?lower:upper;
            V p=q+(i%3?V{}:lower)+slope*dye.real(.30f,.66f)+mid*.0011f;
            streak(m,p,u*w+slope*dye.real(-.12f,.11f),slope*(h*22),cloth,worn);
            q+=n*.0012f;
            if(i%2)streak(m,q-up*.015f,up*dye.real(.007f,.014f)+u*dye.real(-.019f,.02f),-u*h,cloth,tint(worn,.83f));
            if(i%4==0){
                // Broken cotton fibres still caught under the binding.
                V bend=q+n*.007f-up*.037f;
                V loose=bend+n*.011f-up*dye.real(.014f,.062f)+u*dye.real(-.024f,.024f);
                m.quad(q-u*.003f,bend-u*.002f,bend+u*.002f,q+u*.003f,worn);
                m.tri(bend-u*.002f,loose,bend+u*.002f,worn);
            }
        }
    }
}

void hem(Mesh& m,V n,V u,V c,Paint cloth){
    Rand sewing{0x3e02ce41u+uint32_t(6+3*n.x+n.y)};
    V welt=c+n*.465f;
    panel(m,welt,u*3.93f,-n*.011f,tint(cloth,.62f));
    for(int k=-57;k<=57;k++){
        Paint thread=faded(cloth,rgb(0xd5b790),sewing.real(.26f,.83f));
        V p=welt+n*sewing.real(.018f,.021f)+u*(k*.068f);
        V run=u*sewing.real(.011f,.019f)+n*sewing.real(-.003f,.003f);
        streak(m,p,run,-n*.0056f,cloth,thread);
        if(sewing.integer(13)==0){
            V knot=p+run;
            m.tri(knot-u*.0025f,knot+u*.0025f,knot-n*.016f+up*.005f,thread);
        }
    }
}

void scuffs(Mesh& m,Paint cloth){
    Rand marks{0x19650907u};
    for(int i=0;i<345;i++){
        float angle=marks.real(0,tau);
        V along=radial(angle),across=cross(up,along);
        float x=marks.real(-3.77f,3.77f),y=marks.real(-3.77f,3.77f);
        V p{x,y,matZ+.0024f+(i%7)*.00013f};
        if(i%3==0)p=across*marks.real(.54f,2.47f)+up*p.z;
        bool pale=marks.integer(3)!=0;
        Paint rub=faded(cloth,pale?rgb(0xd2ba93):rgb(0x182422),marks.real(.16f,.52f));
        rub.gloss=pale?.145f:.28f;
        // A planted heel leaves a few broken parallel sweeps, with one edge
        // heavier and occasional pale chalk caught along the toe.
        float span=marks.real(.041f,.216f),bend=marks.real(-.069f,.069f);
        int strokes=(i%4==0?5:3);
        for(int j=0;j<strokes;j++){
            float t=marks.real(-.73f,.73f),length=marks.real(.13f,.57f)*span;
            float width=(j==0?marks.real(.006f,.018f):marks.real(.0025f,.008f));
            V q=p+along*(span*t)+across*(t*t*bend+.017f*j)+up*(j*.00011f);
            V d=along*length+across*(2*t*bend*length/span);
            streak(m,q,d,across*width,cloth,tint(rub,marks.real(.89f,1.12f)));
            if(j==0&&i%3){
                V tip=q+d+across*.027f;
                m.tri(tip-d*.23f,tip-across*.004f,tip+d*.15f,rub);
            }
        }
    }
}

// Work into the existing folds, including the tension marks under the rail.
// Scrubbed buckle edges and repairs are done once rather than on each frame.
template<class Sample>
void skirt(Mesh& m,const Face& f,std::size_t first,int side,const Sample& at){
    Rand marks{0x9034d29u+uint32_t(side)*801u};
    for(std::size_t i=first;i<m.v.size();i++){
        Vertex& v=m.v[i];
        float x=dot(v.p,f.u),z=v.p.z;
        float wave=std::sin(x*8+z*4+side)*.48f+std::sin(x*14-z*8)*.52f;
        if(v.ink.surface==Material::Fabric){
            float grime=smooth((.27f-z)*4);
            float scale=dot(v.p-f.origin,f.n)>.074f ? 1.19f : 1.f;
            v.ink=faded(tint(v.ink,scale+.14f*wave),rgb(0x996940),.09f+.24f*grime);
        }else if(v.ink.surface==Material::Canvas){
            v.ink=tint(v.ink,1.04f+.09f*wave);
        }else if(v.ink.surface==Material::Metal)v.ink=faded(v.ink,rgb(0x996443),.47f);
        else if(v.ink.surface==Material::Rubber)v.ink=faded(v.ink,rgb(0x79563b),.56f);
    }
    Paint thread{0xb29266,0,.1f,Material::Fabric};
    for(float sign:{-1.f,1.f})for(int i=0;i<4;i++){
        float x=sign*(1.59f+i*.661f);
        f.patch(m,x,.306f,.091f,.008f,.037f,bronze);
        f.patch(m,x,.383f,.071f,.011f,.012f,steel);
        for(float s:{-1.f,1.f}){
            f.patch(m,x+s*.021f,.187f,.071f,.004f,.155f,tint(thread,.61f));
            f.patch(m,x+s*.021f,.411f,.071f,.004f,.091f,tint(thread,.69f));
        }
    }
    for(int i=0;i<81;i++){
        float x=marks.real(-3.97f,3.97f);
        float span=marks.real(.012f,.081f),h=marks.real(.004f,.015f);
        Paint scar=tint(thread,marks.real(.32f,.87f));
        V p=f.at(x,marks.real(.499f,.519f),.0598f);
        streak(m,p,f.u*span,up*(h*.46f),enamel,scar);
        if(std::abs(x)<1.27f){
            V chip=f.at(x,marks.real(.184f,.354f),.0813f);
            m.tri(chip-f.u*.017f,chip-up*h,chip+f.u*.009f,tint(enamel,.89f));
        }else{
            // Interpolate inside a triangle of the folded skirt itself.
            int j=int((x/4.065f+1)*48),k=marks.integer(3);
            V a=at(j,k/3.f),b=at(j+1,k/3.f),c=at(j+1,(k+1)/3.f);
            V down=b-c,rightward=b-a;
            V center=b-rightward*marks.real(.14f,.41f)-down*.29f+f.n*.0011f;
            streak(m,center,down*marks.real(.04f,.17f)+rightward*marks.real(-.06f,.06f),
                   rightward*(h*3),enamel,tint(scar,.76f));
        }
    }
}

// Keep the active mesh small. The eight spokes share vertices both across
// facets and along the rope. Slanted binding tape sits over the same sag.
template<class Sample>
void braid(Mesh& m,V n,int level,Paint cover,const Sample& at){
    V u=cross(up,n);
    constexpr int segments=17,spokes=8,stride=spokes+1;
    constexpr float diag=.70710678f;
    const V normal[stride]={-up,(n-up)*diag,n,(n+up)*diag,up,(up-n)*diag,-n,(-n-up)*diag,-up};
    const unsigned side=n.x>0?1:n.x<0?2:n.y>0?3:4;
    Rand dye{0xed651734u+side*0xb36ffu+uint32_t(level)*0x2fdc5u};
    bool white=level==1||level==2;
    uint32_t base=uint32_t(m.v.size());
    // Projection changes axis across the top of a tube. Unwrap the sleeve
    // once around its circumference and place the duplicate seam underneath.
    auto vertex=[&](V p,int i,float radius,Paint paint){
        V tex{dot(p,u),.331f*level+.15f*side+i*(tau*radius/spokes)};
        m.v.push_back({p,normal[i],paint,tex,true,true});
    };
    auto connect=[&](uint32_t k){
        for(int i=0;i<spokes;i++){
            uint32_t a=k+i,b=a+1;
            m.idx.insert(m.idx.end(),{a,a+stride,b+stride,a,b+stride,b});
        }
    };
    for(int j=0;j<=segments;j++){
        V center=at(float(j)/segments,level);
        float s=dye.real(.80f,1.06f);
        for(int i=0;i<stride;i++){
            auto p=i==spokes ? m.v[base+stride*j].ink
                             : faded(tint(cover,s),rgb(0x8e6840),dye.real(0,white?.32f:.17f));
            vertex(center+normal[i]*.021f,i,.021f,p);
        }
        if(j)connect(base+stride*(j-1));
    }
    for(int j=0;j<3;j++){
        float t=(j*6+1.96f+dye.real(-1.03f,1.03f))/segments;
        V center=at(t,level);
        uint32_t k=uint32_t(m.v.size());
        float width=dye.real(.012f,.038f);
        Paint binding=faded(cover,rgb(0xaa8c63),dye.real(.26f,.72f));
        for(float s:{-1.f,1.f})for(int i=0;i<stride;i++){
            V p=center+normal[i]*.0231f+u*(width*s+normal[i].z*.012f);
            vertex(p,i,.0231f,s<0?tint(binding,.66f):binding);
        }
        connect(k);
        if(j==1){
            V loose=center-up*.022f;
            m.tri(loose-u*.004f,loose-up*.052f+u*.013f,loose+u*.004f,binding);
        }
    }
    // Bare yarn peeks through the outside of the vinyl. Short dashes run at
    // the same angle as the winding and vary by side, even during culling.
    for(int j=0;j<11;j++){
        float t=dye.real(.018f,.982f);
        V p=at(t,level)+n*.02145f+up*dye.real(-.005f,.005f);
        V slash=u*dye.real(-.015f,.019f)+up*dye.real(.003f,.011f);
        float w=dye.real(.003f,.019f);
        Paint spot=faded(cover,white?rgb(0x422d1e):rgb(0xe5cda7),dye.real(.32f,.78f));
        streak(m,p,slash,-u*w,cover,spot);
        if(j%3==0){
            V q=p+u*(w+.013f);
            m.tri(q-u*.003f-slash,q+u*.004f,q+slash,tint(spot,.85f));
        }
    }
}

} // namespace ringcloth
