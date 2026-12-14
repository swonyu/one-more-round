/* FRAME */
Texture2D ColorImage : register(t0);
Texture2D Geometry : register(t1);
Texture2D<float> Depth : register(t2);
Texture2D Glow : register(t3);
SamplerState Filter : register(s0);
SamplerState Nearest : register(s2);
cbuffer Blur : register(b1) { float4 Radius; };

struct Fullscreen { float4 p : SV_Position; float2 uv : TEXCOORD0; };
Fullscreen FullVS(uint id : SV_VertexID)
{
    Fullscreen v;
    float2 uv = float2((id<<1)&2,id&2);
    v.p = float4(uv*float2(2,-2) + float2(-1,1),0,1);
    v.uv = uv;
    return v;
}
float3 tap(float2 uv) { return ColorImage.SampleLevel(Filter,uv,0).rgb; }
float grey(float3 c) { return dot(c,float3(.2126,.7152,.0722)); }

float3 bright(float3 rgb)
{
    float energy = max(rgb.r,max(rgb.g,rgb.b));
    return min(rgb,10.0) * smoothstep(.56,1.72,energy);
}
float4 GlowPS(Fullscreen f) : SV_Target
{
    float2 d = Pixel.zw;
    float3 sum = bright(tap(f.uv+d)) + bright(tap(f.uv-d));
    d.y = -d.y;
    sum += bright(tap(f.uv+d)) + bright(tap(f.uv-d));
    return float4(.25*sum,1);
}
float4 BlurPS(Fullscreen f) : SV_Target
{
    float2 d = Radius.xy;
    float3 r = .227027*tap(f.uv);
    r += .316216 * (tap(f.uv + d*1.384615) + tap(f.uv - d*1.384615));
    r += .070270 * (tap(f.uv + d*3.230769) + tap(f.uv - d*3.230769));
    return float4(r,1);
}

float noise(float2 p)
{
    return frac(52.982 * frac(dot(p,float2(.06711056,.00583715))));
}
float linearDepth(float2 uv)
{
    return Eye.w / max(.00003,Depth.SampleLevel(Nearest,uv,0));
}

// View-space, finite-radius obscurance. Reconstruct world displacement using the
// lens and centre ray so a sloping canvas does not darken like a contact edge.
float ambientVisibility(float2 uv, float3 normal, float z, float rnd)
{
    if (z>19.0) return 1.0;
    int count = Ambient.w>1.5 ? 15 : (Ambient.w>.5 ? 10 : 6);
    float maxDistance = min(.41,.12+z*.061);
    float nearRadius = min(.22,maxDistance / (2*z*Ahead.w));
    float angle = rnd*6.283185;
    float2 direction = float2(cos(angle),sin(angle));
    float2 scale = float2(Pixel.y*Pixel.z,1)*nearRadius;
    float3 ray = worldRay(uv);
    float total = 0;
    [loop]
    for (int i=0;i<count;++i) {
        float k = (float(i)+.73)/float(count);
        float2 at = uv + direction * scale * (.054+.946*k*k);
        at = (floor(at*Pixel.xy)+.5)*Pixel.zw;
        float z2 = linearDepth(at);
        float2 shift = (at-uv)*float2(2*Across.w,-2*Ahead.w)*z2;
        float3 delta = ray*(z2-z) + Across.xyz*shift.x + Rise.xyz*shift.y;
        float d2 = dot(delta,delta);
        float occlusion = saturate((dot(normal,delta)-.0018)*rsqrt(max(d2,.00001))-.069);
        total += occlusion * saturate(1-d2/(maxDistance*maxDistance));
        direction = float2(-.73737*direction.x-.67549*direction.y,
                            .67549*direction.x-.73737*direction.y);
    }
    return 1 - min(.57,(total / float(count))*1.93);
}

// March a short reflected ray through camera depth. A miss keeps the venue's
// environment reflection. Very rough materials and the fastest mode skip it.
float3 reflectScene(float3 rgb, float2 uv, float3 normal, float z, float strength)
{
    if (strength<.025 || Ambient.w<.5 || z>16) return rgb;
    float3 view = worldRay(uv);
    float3 ray = reflect(normalize(view),normal);
    float3 stepView = float3(dot(ray,Across.xyz),dot(ray,Rise.xyz),dot(ray,Ahead.xyz));
    float3 origin = float3((uv*2-1)*float2(Across.w,-Ahead.w)*z,z);
    float distance = .047;
    float stride = .052;
    int count = Ambient.w>1.5 ? 15 : 9;
    [loop]
    for (int i=0;i<count;++i) {
        distance += stride;
        float3 hit = origin + stepView*distance;
        if (hit.z<Eye.w) break;
        float2 at = .5+hit.xy/(float2(2*Across.w,-2*Ahead.w)*hit.z);
        float2 edge = min(at,1.0-at);
        float margin = min(edge.x,edge.y);
        if (margin<.002) break;
        float diff = hit.z-linearDepth(at);
        if (diff>0 && diff<.059+stride*.62) {
            float facing = saturate(-dot(normalize(view),normal));
            float weight = (.29+.54*pow(1-facing,3))*strength*saturate(margin*12);
            return lerp(rgb,min(tap(at),4),weight*saturate(1-distance*.09));
        }
        stride *= 1.26;
    }
    return rgb;
}

float3 film(float3 rgb)
{
    float3 value = max(rgb-.001,0);
    return saturate((value*(2.51*value+.03))/(value*(2.43*value+.59)+.14));
}

float4 TonePS(Fullscreen f) : SV_Target
{
    float2 uv = f.uv;
    float rnd = noise(f.p.xy);
    float z = linearDepth(uv);
    float4 geometry = Geometry.SampleLevel(Nearest,uv,0);
    float3 normal = geometry.xyz*2-1;
    float ao = ambientVisibility(uv,normal,z,rnd);
    float3 rgb = reflectScene(tap(uv),uv,normal,z,geometry.w);
    if (Lens.y>.01 && z>Lens.x+.54) {
        float defocus = Lens.y * smoothstep(Lens.x+.54, Lens.x+3.13,z);
        float2 d = defocus * .0048 * float2(Pixel.y*Pixel.z,1);
        float3 soft = tap(uv+float2(0,1)*d) + tap(uv-float2(0,1)*d);
        soft += tap(uv+float2(.866,.5)*d) + tap(uv-float2(.866,.5)*d);
        soft += tap(uv+float2(.866,-.5)*d) + tap(uv-float2(.866,-.5)*d);
        soft += tap(uv+float2(.52,0)*d) + tap(uv-float2(.52,0)*d);
        soft += tap(uv+float2(.26,.45)*d) + tap(uv-float2(.26,.45)*d);
        soft += tap(uv+float2(.26,-.45)*d) + tap(uv-float2(.26,-.45)*d);
        rgb = lerp(rgb,soft/12,defocus);
    }
    rgb *= lerp(ao,1.0,saturate(grey(rgb)-.74));
    rgb += .085*Glow.SampleLevel(Filter,uv,0).rgb;
    float2 radial = uv*2-1;
    float vignette = 1.0 - .085*dot(radial,radial);
    rgb = film(rgb*Lens.z*vignette);
    rgb = lerp(grey(rgb),rgb,1.045);
    rgb = saturate((rgb-.24)*Lens.w+.24);
    rgb = pow(rgb,.454545);
    return float4(saturate(rgb + (rnd-.5)*.0035),1);
}

// Apply edge filtering before drawing the native-resolution type and HUD.
float4 EdgesPS(Fullscreen f) : SV_Target
{
    float2 d = Pixel.zw;
    float2 uv = f.uv;
    float3 center = tap(uv);
    float a = grey(tap(uv+float2(-d.x,-d.y)));
    float b = grey(tap(uv+float2( d.x,-d.y)));
    float c = grey(tap(uv+float2(-d.x, d.y)));
    float e = grey(tap(uv+float2( d.x, d.y)));
    float low = min(grey(center),min(min(a,b),min(c,e)));
    float high = max(grey(center),max(max(a,b),max(c,e)));
    if (high-low<max(.031,high*.10)) return float4(center,1);
    float2 tangent = float2(c+e-a-b,a+c-b-e);
    float bias = max(.0078125,(a+b+c+e)*.03125);
    tangent = clamp(tangent/(min(abs(tangent.x),abs(tangent.y))+bias),-6,6)*d;
    float3 nearColor = .5*(tap(uv-tangent/6)+tap(uv+tangent/6));
    float3 mixColor = nearColor*.5+.25*(tap(uv-tangent*.5)+tap(uv+tangent*.5));
    float y = grey(mixColor);
    return float4(lerp(center,(y<low || y>high) ? nearColor : mixColor,.86),1);
}
