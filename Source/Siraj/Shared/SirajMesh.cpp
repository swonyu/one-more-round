#include "SirajMesh.h"
namespace siraj {
void Mesh::tri(V a,V b,V c,Paint p){
    V n=cross(b-a,c-a);
    if(len2(n)<1e-17f)return;
    n=n/std::sqrt(len2(n));
    const auto start=uint32_t(v.size());
    v.push_back({a,n,p});v.push_back({b,n,p});v.push_back({c,n,p});
    idx.insert(idx.end(),{start,start+1,start+2});
}
void Mesh::quad(V a,V b,V c,V d,Paint p){
    V n=cross(c-a,d-b);
    if(len2(n)<1e-17f)return;
    n=n/std::sqrt(len2(n));
    const auto start=uint32_t(v.size());
    v.push_back({a,n,p});v.push_back({b,n,p});v.push_back({c,n,p});v.push_back({d,n,p});
    idx.insert(idx.end(),{start,start+1,start+2,start,start+2,start+3});
}
void Mesh::box(V center,V fullSize,Paint p,float heading){
    obox(center,right(heading)*(.5f*fullSize.x),fwd(heading)*(.5f*fullSize.y),up*(.5f*fullSize.z),p);
}
void Mesh::obox(V o,V r,V f,V u,Paint p){
    if(dot(cross(r,f),u)<0)r=-r;
    const V a=o-r-f,b=o+r-f,c=o+r+f,d=o-r+f;
    quad(a+u,b+u,c+u,d+u,p);quad(d-u,c-u,b-u,a-u,p);
    quad(a-u,b-u,b+u,a+u,p);quad(b-u,c-u,c+u,b+u,p);
    quad(c-u,d-u,d+u,c+u,p);quad(d-u,a-u,a+u,d+u,p);
}
static void planeAxes(V n,V& x,V& y){
    x=unit(cross(std::abs(n.z)<.92f?up:V{0,1,0},n),V{1,0,0});
    y=cross(n,x);
}
void Mesh::tube(V a,V b,float ra,float rb,Paint p,int sides,bool caps){
    if(sides<3||len2(b-a)<1e-12f)return;
    V n=unit(b-a),x,y;planeAxes(n,x,y);V q=x;
    for(int i=1;i<=sides;i++){
        float theta=(float(i)/sides)*tau;
        V r=i==sides?x:x*std::cos(theta)+y*std::sin(theta);
        V s0=a+q*ra,s1=a+r*ra,t0=b+q*rb,t1=b+r*rb;
        if(ra<.00001f)tri(a,t1,t0,p);
        else if(rb<.00001f)tri(s0,s1,b,p);
        else quad(s0,s1,t1,t0,p);
        if(caps&&ra>.00001f)tri(a,s1,s0,p);
        if(caps&&rb>.00001f)tri(b,t0,t1,p);
        q=r;
    }
}
void Mesh::ball(V center,V radii,Paint p,int sides,int rings,float heading){
    if(sides<3||rings<2)return;
    V rx=right(heading)*radii.x,ry=fwd(heading)*radii.y;
    auto at=[&](int i,int j){
        if(j==0)return center-up*radii.z;
        if(j==rings)return center+up*radii.z;
        float az=tau*(i%sides)/sides,el=pi*(float(j)/rings-.5f);
        return center+(rx*std::cos(az)+ry*std::sin(az))*std::cos(el)+up*(std::sin(el)*radii.z);
    };
    for(int i=0;i<sides;i++){
        V a=at(i,0),b=a;
        for(int j=1;j<=rings;j++){
            V c=at(i+1,j),d=at(i,j);
            if(j==1)tri(a,c,d,p);
            else if(j==rings)tri(a,b,c,p);
            else quad(a,b,c,d,p);
            a=d;b=c;
        }
    }
}
void Mesh::ring(V center,float radius,float width,Paint p,int sides,V normal){
    V x,y;planeAxes(unit(normal,up),x,y);
    V q=x;float inner=std::max(.0001f,radius-width*.5f),outer=radius+width*.5f;
    for(int i=1;i<=sides;i++){
        float a=tau*(float(i)/sides);V r=i==sides?x:x*std::cos(a)+y*std::sin(a);
        quad(center+q*outer,center+r*outer,center+r*inner,center+q*inner,p);q=r;
    }
}
void Mesh::append(const Mesh& m,V at,float heading,float scale){
    const V x=right(heading),y=fwd(heading);
    auto rot=[&](V a){return x*a.x+y*a.y+up*a.z;};
    uint32_t base=uint32_t(v.size());
    for(auto w:m.v){w.p=at+rot(w.p)*scale;w.n=rot(w.n);v.push_back(w);}
    for(auto j:m.idx)idx.push_back(j+base);
}
}
