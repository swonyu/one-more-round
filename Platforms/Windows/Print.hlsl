cbuffer Layout : register(b0) { float4 Transform; };
Texture2D Page : register(t0);
SamplerState Print : register(s0);

struct Letter {
    float2 xy : POSITION;
    float2 uv : TEXCOORD0;
    float4 pigment : COLOR;
    float opacity : TEXCOORD1;
};
struct Fragment {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float4 ink : COLOR;
};
Fragment PrintVS(Letter input)
{
    Fragment p;
    p.clip = float4(input.xy * Transform.xy + Transform.zw,0,1);
    p.uv = input.uv;
    p.ink = float4(input.pigment.bgr,saturate(input.opacity));
    return p;
}
float4 PrintPS(Fragment p) : SV_Target
{
    return Page.Sample(Print,p.uv) * p.ink;
}
