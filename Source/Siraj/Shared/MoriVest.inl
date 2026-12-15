// Daigo's rib-knit binding is cut on the bias. The first station is the
// existing skin boundary. Two smaller crowns sit on the folded cotton.
// Width is a fraction of the binding. Height is in metres.
struct MoriRib {
    float width,height,tint;
};
constexpr MoriRib moriEdges[]={
    {0,     0,       .394f}, {.056f,.00245f,.506f}, {.133f,.00453f,.816f},
    {.229f,.00536f,1.217f}, {.333f,.00498f,1.038f}, {.432f,.00416f,.781f},
    {.499f,.00413f,.878f},  {.556f,.00484f,1.584f}, {.611f,.00406f,.783f},
    {.682f,.00392f,.914f},  {.748f,.00445f,1.496f}, {.812f,.00354f,.761f},
    {.875f,.00305f,.782f},  {.937f,.00164f,.494f},  {1,    .00038f,.602f}
};

// Sample the triangle under each station rather than sweeping a free ring.
// At the axilla both halves turn down to meet the same side seam.
void moriVestTrim(Mesh& m,const Person& who,const StitchGrid& sheet,int skirtRows) {
    constexpr Paint rib{0x29353c,0,.163f,Surface::Fabric};
    const int rows=sheet.rows,cols=sheet.cols,yokeRows=rows-skirtRows;
    const int steps=who.detail==0?7:14;
    const float increment=14.f/steps;
    auto needle=[&](float position) {
        return moriEdges[int(position*increment+.5f)];
    };
    auto bound=[&](float u,float v,MoriRib knot,float along,float height) {
        const float thread=bump(knot.width-.556f,.039f)+bump(knot.width-.748f,.039f);
        const float fleck=.091f*std::cos(along*53.1f+.77f)+.046f*std::sin(along*34.f);
        Paint ink=tone(rib,knot.tint+fleck*thread);
        ink.gloss+=.057f*thread;
        return Point{sheet.raised(m,u,v,knot.height*height),ink};
    };
    panel(m,Frame{},cols,steps,false,{.231f,.022f},[&](float u,float v){
        const auto knot=needle((1-v)*steps);
        const float span=2*u-1,d=knot.width;
        const float x=.5f+span*(.25f+.052f*d);
        const float y=1-.043f*d*std::cos(span*pi*.5f);
        return bound(x,y,knot,u,1.10f);
    });
    panel(m,Frame{},cols,3,false,{.538f,.023f},[&](float u,float v) {
        V p=sheet.raised(m,u,v*.043f,.0012f+.0021f*std::sin(pi*v));
        return Point{p,tone(rib,.76f+.47f*std::sin(pi*v))};
    });
    for(int edge=0;edge<2;++edge) {
        auto across=[=](float inset){return edge?1-inset:inset;};
        panel(m,Frame{},steps,yokeRows*(who.detail>1?2:1),false,{.021f,.316f},[&](float u,float v){
            const auto knot=needle((edge?1-u:u)*steps);
            const float turn=ramp(v,0,.245f);
            const float width=.060f+.025f*bump(v-.574f,.264f);
            const float x=across(width*knot.width*turn);
            const float y=(skirtRows+v*yokeRows)/rows-.042f*knot.width*(1-turn);
            return bound(x,y,knot,v,.643f+.357f*ramp(v,.013f,.373f));
        });
        if(!who.detail)continue;
        panel(m,Frame{},2,skirtRows,false,{.009f,.333f},[&](float u,float v){
            const float x=across(.014f*(edge?1-u:u));
            V p=sheet.raised(m,x,v*skirtRows/rows,.00156f+.00123f*std::sin(pi*u));
            return Point{p,tone(rib,.652f+.514f*std::sin(pi*u))};
        });
        // A flat-felled shoulder joint runs from the arm binding to the
        // collar. The double line dips slightly towards the collarbone.
        panel(m,Frame{},who.density(5,8,14),8,false,{.076f,.018f},[&](float u,float v){
            const float t=edge?1-u:u;
            const float x=across(.064f+.142f*t);
            const float needleLine=bump(v-.25f,.098f)+bump(v-.75f,.098f);
            const float bed=std::sin(pi*v);
            const float y=.926f+.019f*t-.006f*std::sin(t*pi)+.035f*v;
            const float relief=.00064f+.00195f*bed+.00142f*needleLine;
            const float shade=.654f+.346f*bed+(.712f+.114f*std::sin(37*t))*needleLine;
            return Point{sheet.raised(m,x,y,relief),tone(rib,shade)};
        });
    }
}
