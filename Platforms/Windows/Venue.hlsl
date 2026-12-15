/* FRAME */
Texture2D Faces : register(t0);
Texture2D Pores : register(t1);
Texture2D Finish : register(t2);
Texture2D Relief : register(t3);
Texture2D<float> NearDepth : register(t4);
Texture2D<float> FarDepth : register(t5);
SamplerState Textile : register(s0);
SamplerComparisonState Compare : register(s1);
cbuffer Cast : register(b1) { float4 Map; };

#define Texture2DSampleLevel(texture,unused,uv,level) texture.SampleLevel(Textile,uv,level)
float3 surface(float2 Anchor, float2 PageData, float2 Tags, float3 Pigment, float CamRange,
               float3 SiteCM, float HarborExposure,
               out float GlossValue, out float MetalValue, out float3 TangentDetail,
               out float Occluded, out float3 Emission, out float3 Tissue)
{
/* TIDEWAY_MATERIAL */
}
#undef Texture2DSampleLevel

struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float3 pigment : COLOR;
    float2 uv : TEXCOORD0;
    float2 page : TEXCOORD1;
    float2 tag : TEXCOORD2;
};
struct Sample {
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 pigment : COLOR;
    float2 uv : TEXCOORD2;
    float2 page : TEXCOORD3;
    float2 tag : TEXCOORD4;
};

Sample SceneVS(Vertex p)
{
    float3 d = p.p - Eye.xyz;
    Sample v;
    v.clip = float4(dot(d, Across.xyz) / Across.w, dot(d, Rise.xyz) / Ahead.w,
                    Eye.w, dot(d, Ahead.xyz));
    v.world = p.p;
    v.normal = p.n;
    v.pigment = p.pigment;
    v.uv = p.uv;
    v.page = p.page;
    v.tag = p.tag;
    return v;
}

// An oblique orthographic projection onto the floor. The top clipping plane
// follows the room ceiling so roof panels cannot block indoor light rigs.
// Screen-space occlusion loses one side of the boot at the bottom of the
// frame. A capsule along the sole covers the missing near-field sky shadow.
// As a foot lifts the occlusion spreads and weakens independently of its mate.
float treadOcclusion(float3 p, float3 a, float3 b)
{
    float3 axis=b-a;
    float k=saturate(dot(p.xy-a.xy,axis.xy)/max(.0001,dot(axis.xy,axis.xy)));
    float3 d=a+axis*k-p;
    float air=max(d.z,0.);
    float lateral=dot(d.xy,d.xy);
    float narrow=.057+.32*air;
    float broad=.172+.54*air;
    float contact=.78*exp2(-lateral/(narrow*narrow)-air*31.);
    float penumbra=.36*exp2(-lateral/(broad*broad)-air*7.);
    return saturate((contact+penumbra)*(1.-smoothstep(.014,.052,-d.z)));
}
float groundVisibility(float3 p, float up)
{
    if(Treads[0].w<.5 || p.z>.065 || up<.35) return 1.;
    float2 delta=p.xy-.25*(Treads[0].xy+Treads[1].xy+Treads[2].xy+Treads[3].xy);
    float r2=dot(delta,delta);
    if(r2>1.69) return 1.;
    float first=treadOcclusion(p,Treads[0].xyz,Treads[1].xyz);
    float second=treadOcclusion(p,Treads[2].xyz,Treads[3].xyz);
    float body=.18*exp2(-r2*4.1);
    return (1.-.84*first)*(1.-.84*second)*(1.-body);
}

float3 shadowProjection(float3 p, float4 tile)
{
    float2 onMat = p.xy - p.z * (Key.xy / Key.z);
    return float3((onMat - tile.xy) / tile.z, (Key.w - p.z) / (Key.w + 2.0));
}

float4 ShadowVS(float3 p : POSITION) : SV_Position
{
    return float4(shadowProjection(p, Map), 1);
}

float shadowVisibility(float3 world, float facing)
{
    float3 a = shadowProjection(world, ShadowNear);
    float3 b = shadowProjection(world, ShadowFar);
    float edge = max(abs(a.x), abs(a.y));
    float2 ua = a.xy * float2(.5,-.5) + .5;
    float2 ub = b.xy * float2(.5,-.5) + .5;
    float slope = clamp((1 - facing) * 1.8, .1, 1.8);
    float bias = (1.0 + slope) * 1.7 / (Key.w + 2.0);
    float ta = a.z - bias * ShadowNear.w * ShadowNear.z;
    float tb = b.z - bias * ShadowFar.w * ShadowFar.z;
    float visibility = 1;
    if (edge < 1.0) {
        float r = ShadowNear.w * (Ambient.w > 1.5 ? 1.24 : .75);
        visibility = NearDepth.SampleCmpLevelZero(Compare, ua, ta) * .2;
        visibility += .2 * NearDepth.SampleCmpLevelZero(Compare, ua + r*float2(.87,.44),ta);
        visibility += .2 * NearDepth.SampleCmpLevelZero(Compare, ua + r*float2(.44,-.87),ta);
        visibility += .2 * NearDepth.SampleCmpLevelZero(Compare, ua - r*float2(.87,.44),ta);
        visibility += .2 * NearDepth.SampleCmpLevelZero(Compare, ua - r*float2(.44,-.87),ta);
    }
    if (edge > .82) {
        float farEdge = max(abs(b.x),abs(b.y));
        float farLit = FarDepth.SampleCmpLevelZero(Compare,ub,tb);
        farLit = lerp(farLit, 1.0, smoothstep(.93,1.0,farEdge));
        visibility = lerp(visibility,farLit,smoothstep(.82,1.0,edge));
    }
    return lerp(visibility,1.0,smoothstep(Key.w-.44,Key.w,world.z));
}

float3 safeUnit(float3 v)
{
    return v * rsqrt(max(dot(v,v),1.e-16));
}

float3 bump(float3 n, float3 p, float2 anchor, float3 detail)
{
    // Recover the tangent frame from the exact mapping, including reflected
    // patches on the far side of a fighter and the atlas seams in the kit.
    float3 dx = ddx(p), dy = ddy(p);
    float2 du = ddx(anchor), dv = ddy(anchor);
    float signUV = sign(du.x * dv.y - du.y * dv.x);
    float3 x = (dx * dv.y - dy * du.y) * signUV;
    float3 y = (dy * du.x - dx * dv.x) * signUV;
    x = safeUnit(x - dot(n,x) * n);
    y = safeUnit(y - dot(n,y) * n);
    return safeUnit(n * max(.18,detail.z) + x * detail.x + y * detail.y);
}

float fifth(float x) { float x2 = x*x; return x2*x2*x; }

float3 direct(float3 n, float3 v, float3 l, float3 albedo, float3 f0, float rough,
              float nv, float3 tissue)
{
    float3 h = safeUnit(l + v);
    float nl = dot(n,l);
    float front = saturate(nl);
    float nh = saturate(dot(n,h));
    float vh = saturate(dot(v,h));
    float a = max(.055,rough*rough);
    float a2 = a*a;
    float t = nh*nh*(a2-1)+1;
    float distribution = a2 / (3.14159*t*t);
    float g = (rough+1)*(rough+1)*.125;
    float visibility = .25 / ((nv*(1-g)+g)*(front*(1-g)+g));
    float3 fresnel = f0 + (1-f0) * fifth(1-vh);
    float3 diffuse = albedo * ((1-fresnel)*front) + tissue * saturate(.4 - abs(nl-.07))*.52;
    return diffuse * .31831 + fresnel * (distribution * visibility * front);
}

struct SurfaceOutput {
    float4 hdr : SV_Target0;
    float4 normal : SV_Target1;
};

SurfaceOutput ScenePS(Sample p)
{
    float3 toEye = Eye.xyz-p.world;
    float dist = max(.001,length(toEye));
    float3 v = toEye/dist;
    float kind = round(p.tag.y);
    float skin = (kind == 14 || kind == 20) ? 1 : 0;
    float rough, metal, cavity;
    float3 detail, emission, tissue;
    float3 albedo = surface(p.uv,p.page,p.tag,p.pigment,100*dist,
                            p.world.yxz*100., step(4.,Rise.w),
                            rough,metal,detail,cavity,emission,tissue);
    tissue *= skin;
    if (kind == 14) {
        rough = max(.48,rough);
        detail.xy *= 1.31;
    }
    if (kind == 21) rough = max(.42,rough);
    float3 face = safeUnit(p.normal);
    if (dot(face,v) < 0) face = -face;
    float3 n = bump(face,p.world,p.uv,detail);
    float nv = max(.04,dot(v,n));
    float3 f0 = lerp(float3(.034,.034,.034) - skin*.007,albedo,metal);
    float3 diffuse = albedo * (1-metal);
    float3 r = reflect(-v,n);
    float3 sky = lerp(Bounce.rgb,Ambient.rgb,saturate(n.z*.5+.5));
    float3 skyReflection = lerp(Bounce.rgb,Ambient.rgb*1.34,saturate(r.z*.62+.52));
    skyReflection += Fog.rgb * (.75 * pow(saturate(1-abs(r.z-.14)),8.0));
    float3 spec = lerp(f0, max(f0,1-rough),fifth(1-saturate(nv))) * skyReflection;
    float3 color = (sky*diffuse + spec * (1-.48*rough)) * cavity;
    float light = shadowVisibility(p.world + face*.002,saturate(dot(face,Key.xyz)));
    color += direct(n,v,Key.xyz,diffuse,f0,rough,nv,tissue) * KeyLight.rgb * (.095+.905*light);
    // The same practical lights carried by Hall drive all four venues.
    [loop]
    for (int i=0; i<int(KeyLight.w); ++i) {
        float4 source = Sources[2*i];
        float3 d = source.xyz - p.world;
        float d2 = dot(d,d);
        float window = saturate(1.0 - d2*d2*source.w*source.w);
        if (window > .0005) {
            float4 bulb = Sources[2*i+1];
            float attenuation = bulb.w * window * window / (1.8+d2);
            float3 l = d * rsqrt(max(.0001,d2));
            color += bulb.rgb * attenuation * direct(n,v,l,diffuse,f0,max(.27,rough),nv,tissue);
        }
    }
    // A broad neutral bounce card keeps faces readable under colored venue lights.
    color += (albedo + tissue*.44) * (.056 + .104*skin) * saturate(dot(face,v)*.83+.17);
    // Ring lights fall off beyond the apron. Keep the galleries dark enough
    // for the fighters' silhouettes to read even in a full arena.
    float gallery = Bounce.w * smoothstep(3.95,6.33,max(abs(p.world.x),abs(p.world.y)));
    color *= lerp(float3(1,1,1),float3(.24,.31,.37),gallery);
    float edge = pow(saturate(1-dot(face,v)),3.0);
    float rim = saturate(dot(face,normalize(-Across.xyz + .82*Rise.xyz)));
    color += edge*rim*(.06+.21*skin)*float3(.67,.84,1)*(1-gallery);
    if(Rise.w>=4.)color *= groundVisibility(p.world,face.z);
    color += emission;
    float fog = 1 - exp2(-max(0,dist-5.0)*Fog.w);
    color = lerp(color,Fog.rgb,fog);
    SurfaceOutput result;
    result.hdr = float4(clamp(color,0,48),1);
    float reflection = metal*.64 + (kind==12 ? .062 : 0);
    if (kind==8 || kind==16) reflection = .74;
    float3 reflectedNormal = face;
    if (Rise.w>=4. && (kind==2 || ((kind==1 || kind==5) && p.world.z>-.025 && p.world.z<.006))) {
        // Dispatch the existing SSR pass only for smooth wet patches.
        float wet = 1.-smoothstep(.145,.284,rough);
        reflection = max(reflection,.58*wet);
        reflectedNormal = safeUnit(lerp(face,n,.52*wet));
    }
    result.normal = float4(reflectedNormal*.5+.5,reflection);
    return result;
}

float4 SkyPS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float3 d = normalize(worldRay(uv));
    float3 sky = lerp(Fog.rgb*1.31,Ambient.rgb*.60,smoothstep(-.03,.66,d.z));
    float sun = pow(saturate(dot(d,Key.xyz)),48);
    sky += KeyLight.rgb * sun * (fmod(Rise.w,4.) < .5 ? .8 : .05);
    return float4(sky,1);
}
