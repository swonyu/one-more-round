// Paper props share the ink strokes used by the gym's wall signs.
// Only the documents shown in close-up carry the individual ledger entries.
void invoice(Mesh& m,const Face& f,float w,float h,bool due,bool paid=false){
    constexpr Paint stock{0xe4dbbf,0,.045f,Material::Fabric};
    constexpr Paint ledger{0xe0dec9,0,.047f,Material::Fabric};
    constexpr Paint type{0x292c2a,0,.063f};
    constexpr Paint sea{0x174b4b,0,.087f};
    constexpr Paint faded{0x766944,0,.05f};
    constexpr Paint blue{0x233f55,0,.061f};
    constexpr Paint ruling{0x829999,0,.05f};
    constexpr Paint vermilion{0xa43623,0,.054f};
    const Paint page=due?stock:ledger;
    const bool nearDesk=w<.3f;
    auto stripe=[&](float x,float y,float width,float height,Paint ink,float depth=.00124f){
        f.patch(m,w*x,h*y,depth,w*width,h*height,ink);
    };
    auto print=[&](float left,float base,const char* title,float width,float cap,Paint ink,
                   float weight=1.39f,float angle=0.f){
        text(m,f.offset((left+.5f*width)*w,base*h,.00169f),title,width*w,cap*h,ink,weight,angle);
    };
    auto amount=[&](float right,float y,const char* high,float scale,Paint ink,float tilt){
        // Keep the thousands group optically separate when the shot is viewed at a smaller size.
        float hi=(std::strlen(high)==3?.231f:.146f)*scale;
        float gap=.057f*scale,lo=.231f*scale;
        const float cap=.070f*scale;
        print(right-lo-gap-hi,y,high,hi,cap,ink,1.69f,tilt);
        print(right-lo,y,"000",lo,cap,ink,1.69f,tilt);
        Face comma{f.at(w*(right-lo-gap*.55f),h*(y-cap*.449f),.00176f),f.n,f.u-f.v*.31f};
        float sx=w*scale,sy=h*scale;
        comma.patch(m,0,0,0,.019f*sx,.014f*sy,ink);
        m.quad(comma.at(-.0095f*sx,-.007f*sy),comma.at(-.013f*sx,-.021f*sy),
               comma.at(-.001f*sx,-.021f*sy),comma.at(.0095f*sx,-.007f*sy),ink);
    };
    if(nearDesk){
        // Carbon copies beneath the original, with staggered corners.
        Face sheet{f.at(w*(due?.014f:-.026f),h*(due?.008f:-.011f),-.00123f),f.n,f.u+f.v*(due?.025f:-.019f)};
        sheet.box(m,0,0,0,w*.999f,h,.00068f,tint(page,.87f));
        sheet.patch(m,0,0,.00037f,w*.967f,h*.978f,tint(page,.92f));
    }
    f.box(m,0,0,0,w,h,.00174f,page);
    if(!nearDesk){
        // Three sheets tacked to the office board. The account status
        // on the centre copy must agree with the one on the desk.
        bool first=f.origin.y<-5.004f;
        stripe(0,.381f,.858f,.112f,due?(paid?sea:vermilion):blue);
        print(-.37f,.381f,due?(paid?"RENT  PAID":"RENT  DUE"):first?"CLASSES":"ROSTER",.704f,.053f,stock);
        for(int i=0;i<7;i++){
            float y=.24f-i*.093f;
            stripe(-.24f,y,.314f,.012f,type);
            stripe(.14f,y,.21f,.009f,ruling);
            stripe(.34f,y,.071f,.012f,i==4?vermilion:blue);
            stripe(0,y-.044f,.83f,.003f,ruling);
        }
        return;
    }
    if(!due){
        stripe(-.363f,0,.0041f,.958f,vermilion);
        stripe(-.35f,0,.0021f,.958f,vermilion);
        // The punch holes sit over a yellowed paper reinforcement strip.
        stripe(-.449f,0,.059f,.992f,tint(page,.87f));
        for(float t:{-.307f,-.103f,.103f,.307f}){
            f.disc(m,-.449f*w,t*h,.00148f,.013f*w,faded,12);
            f.disc(m,-.449f*w,t*h,.00174f,.009f*w,type,12);
        }
        print(-.306f,.392f,"TIDEWAY",.423f,.057f,sea,1.94f,.105f);
        print(.180f,.384f,"GYM",.121f,.027f,sea);
        stripe(.035f,.324f,.811f,.009f,sea);
        print(-.310f,.277f,"CASH BOOK",.373f,.023f,blue);
        print(.256f,.277f,"YEN",.125f,.023f,blue);
        for(int j=0;j<12;j++)
            stripe(.036f,.231f-.056f*j,.818f,j?.0022f:.004f,ruling);
        for(float x:{-.131f,.106f,.438f})stripe(x,-.074f,.0024f,.609f,ruling);
        print(-.307f,.199f,"MON",.134f,.025f,blue,1.48f,.21f);
        print(-.092f,.202f,"OPEN",.156f,.026f,blue,1.4f,.156f);
        amount(.408f,.201f,"32",.598f,blue,.183f);
        // A faint circle where Daigo set down his tea.
        Face stain{f.at(.263f*w,-.262f*h,.00146f),f.n,f.u};
        for(int k=0;k<44;k++){
            if(k==4||k==17||k==18||k==32)continue;
            const float t=tau*k/44.f;
            const V a=stain.u*std::cos(t)+stain.v*std::sin(t);
            const V b=stain.u*std::cos(t+tau/44.f)+stain.v*std::sin(t+tau/44.f);
            const float rad=.139f*w;
            m.quad(stain.origin+a*(rad-.00058f),stain.origin+a*rad,stain.origin+b*rad,
                   stain.origin+b*(rad-.00058f),tint(ledger,.75f+(k%5)*.028f));
        }
        return;
    }

    // Letterhead of the building owner, distinct from the gym's identity.
    for(int i=0;i<3;i++){
        float rise=.033f+i*.021f;
        stripe(-.404f+.036f*i,.372f+rise*.5f,.024f,rise,sea);
    }
    print(-.247f,.41f,"MINATO",.226f,.028f,sea,1.78f);
    print(-.246f,.366f,"ESTATES",.225f,.018f,sea,1.47f);
    print(.207f,.404f,"UNIT 02",.211f,.019f,faded);
    stripe(0,.307f,.839f,.0093f,sea);
    stripe(0,.291f,.839f,.0022f,sea);
    print(-.409f,.221f,paid?"RENT RECEIPT":"RENT NOTICE",.683f,.051f,type,1.89f);
    print(-.407f,.131f,"TIDEWAY GYM",.389f,.023f,sea);
    print(.151f,.131f,"YOKOHAMA",.262f,.022f,faded);
    stripe(0,.081f,.836f,.002f,faded);
    print(-.408f,.002f,"YEN",.124f,.028f,sea,1.48f);
    amount(.393f,.007f,"340",1.107f,type,0.f);
    stripe(0,-.064f,.836f,.004f,sea);
    print(-.405f,-.126f,paid?"BALANCE  0":"BY SUNDAY",.362f,.024f,paid?sea:type);
    // The old fold catches one narrow highlight as the camera moves.
    stripe(0,-.178f,.991f,.0047f,tint(stock,.906f));
    stripe(0,-.1817f,.983f,.0021f,tint(stock,1.038f));
    for(int k=0;k<28;k++){
        float width=.0021f*((k*5+3)%7+1);
        stripe(-.408f+.0128f*k,-.386f,width,.032f,tint(faded,.9f),.00146f);
    }
    Face stamp{f.at(w*.188f,-.271f*h,.00208f),f.n,f.u+f.v*.219f};
    Paint ink=paid?sea:vermilion;
    for(float side:{-1.f,1.f}){
        stamp.patch(m,0,side*.076f*h,0,.529f*w,.0072f*h,ink);
        stamp.patch(m,side*.261f*w,0,0,.0085f*w,.149f*h,ink);
        stamp.patch(m,0,side*.061f*h,0,.493f*w,.0026f*h,ink);
    }
    text(m,stamp.offset(0,0,.00018f),paid?"PAID":"OVERDUE",w*(paid?.345f:.459f),h*.056f,ink,1.85f);
}
