#include "Renderer.h"
#include "MaterialAddress.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstddef>
#include <limits>

namespace roundpc {
using Microsoft::WRL::ComPtr;
namespace {

constexpr DXGI_FORMAT displayFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr DXGI_FORMAT sceneFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

struct ColorTarget {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> render;
    ComPtr<ID3D11ShaderResourceView> read;
    void create(ID3D11Device* device, UINT width, UINT height, DXGI_FORMAT format) {
        D3D11_TEXTURE2D_DESC info{};
        info.Width = width;
        info.Height = height;
        info.MipLevels = info.ArraySize = info.SampleDesc.Count = 1;
        info.Format = format;
        info.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        check(device->CreateTexture2D(&info, nullptr, &texture), "Allocating a color buffer");
        check(device->CreateRenderTargetView(texture.Get(), nullptr, &render), "Binding a color buffer");
        check(device->CreateShaderResourceView(texture.Get(), nullptr, &read), "Sampling a color buffer");
    }
};

struct DepthTarget {
    ComPtr<ID3D11DepthStencilView> render;
    ComPtr<ID3D11ShaderResourceView> read;
    void create(ID3D11Device* device, UINT width, UINT height) {
        D3D11_TEXTURE2D_DESC info{};
        info.Width = width;
        info.Height = height;
        info.MipLevels = info.ArraySize = info.SampleDesc.Count = 1;
        info.Format = DXGI_FORMAT_R32_TYPELESS;
        info.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        check(device->CreateTexture2D(&info, nullptr, &texture), "Allocating a depth buffer");
        D3D11_DEPTH_STENCIL_VIEW_DESC dst{};
        dst.Format = DXGI_FORMAT_D32_FLOAT;
        dst.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        check(device->CreateDepthStencilView(texture.Get(), &dst, &render), "Binding a depth buffer");
        D3D11_SHADER_RESOURCE_VIEW_DESC src{};
        src.Format = DXGI_FORMAT_R32_FLOAT;
        src.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        src.Texture2D.MipLevels = 1;
        check(device->CreateShaderResourceView(texture.Get(), &src, &read), "Sampling a depth buffer");
    }
};

struct Passes {
    int width = 0, height = 0, quality = -1;
    int bloomWidth = 0, bloomHeight = 0;
    int nearSize = 0, farSize = 0;
    ColorTarget scene, normals, graded, glow[2];
    DepthTarget depth, shadow[2];

    void prepare(ID3D11Device* device, int w, int h, int q) {
        const float qualityScale[] = {.72f, .86f, 1.f};
        const float limits[] = {1440000.f, 2073600.f, 8294400.f};
        float scale = std::min(qualityScale[q], std::sqrt(limits[q] / (float(w)*h)));
        if (q == 2 && w*h < 2073600)
            scale = std::min(1.32f,std::sqrt(2073600.f/(float(w)*h)));
        w = std::max(1, int(std::round(w*scale)));
        h = std::max(1, int(std::round(h*scale)));
        if (w == width && h == height && q == quality) return;
        if (q != quality) {
            nearSize = q == 2 ? 2048 : q == 1 ? 1536 : 1024;
            farSize = q == 2 ? 1536 : q == 1 ? 1024 : 768;
            shadow[0].create(device, nearSize, nearSize);
            shadow[1].create(device, farSize, farSize);
        }
        scene.create(device, w, h, sceneFormat);
        normals.create(device, w, h, displayFormat);
        depth.create(device, w, h);
        graded.create(device, w, h, displayFormat);
        bloomWidth = std::max(1,w/4);
        bloomHeight = std::max(1,h/4);
        for (auto& target : glow) target.create(device, bloomWidth, bloomHeight, sceneFormat);
        width = w;
        height = h;
        quality = q;
    }
};

struct Vector4 { float x, y, z, w; };
struct PackedVertex { V position, normal; Color tint; Address uv; };
static_assert(sizeof(PackedVertex) == 60 && offsetof(PackedVertex, uv) == 36);
static_assert(sizeof(UIPlane) == 24 && offsetof(UIPlane, color) == 16);

struct Frame {
    Vector4 eye, ahead, across, rise;
    Vector4 key, keyLight, ambient, bounce, fog;
    Vector4 nearShadow, farShadow, pixel, lens;
    Vector4 treads[4];
    Vector4 bulbs[64];
};
static_assert(sizeof(Frame) == (13+4+64)*16);

Frame lighting(const Game& game, const Passes& passes) {
    const auto& view = game.camera;
    V forward = unit(view.target - view.eye);
    V rightAxis = unit(cross(forward, up), {1,0,0});
    V upAxis = cross(rightAxis, forward);
    auto vector = [](V v, float w) { return Vector4{v.x, v.y, v.z, w}; };
    float tanY = std::tan(view.fov * pi / 360.f);
    Frame f{};
    f.eye = vector(view.eye, .042f);
    f.ahead = vector(forward, tanY);
    f.across = vector(rightAxis, tanY * game.aspect);
    f.rise = vector(upAxis, float(game.hall.venue) + (game.outside ? 4.f : 0.f));
    float exposure = .93f, available = float(passes.quality);
    V key;
    if (game.outside) {
        const bool dusk = game.street.late;
        if(game.leadVisible)
            for(size_t j=0;j<game.treads.size();++j)f.treads[j]=vector(game.treads[j],1.f);
        key = unit(dusk ? V{-.62f,.41f,.27f} : V{-.81f,.23f,.59f});
        f.key = vector(key,46.f);
        f.keyLight = dusk ? Vector4{3.02f,1.22f,.64f,0} : Vector4{5.04f,3.61f,2.24f,0};
        f.ambient = dusk ? Vector4{.15f,.19f,.31f,available} : Vector4{.38f,.49f,.65f,available};
        f.bounce = dusk ? Vector4{.18f,.09f,.12f,0} : Vector4{.24f,.19f,.15f,0};
        f.fog = dusk ? Vector4{.41f,.19f,.21f,.007f} : Vector4{.63f,.74f,.83f,.006f};
    } else switch (game.hall.venue) {
        case Venue::Gym:
            // Project the key through the existing window bays on the west wall.
            key = unit({-1.f,.34f,.642f});
            f.key = vector(key,8.79f);
            f.keyLight = {4.23f,3.10f,1.88f,0};
            f.ambient = {.173f,.247f,.306f,available};
            f.bounce = {.102f,.078f,.064f,0};
            f.fog = {.362f,.441f,.47f,.015f};
            break;
        case Venue::Garage:
            key = unit({-.46f,-.26f,1});
            f.key = vector(key,3.94f);
            f.keyLight = {1.76f,1.84f,2.23f,0};
            f.ambient = {.135f,.184f,.226f,available};
            f.bounce = {.093f,.066f,.044f,0};
            f.fog = {.088f,.127f,.171f,.028f};
            exposure = .85f;
            break;
        case Venue::Rooftop:
            key = unit({.62f,-.30f,.93f});
            f.key = vector(key,6.22f);
            f.keyLight = {1.65f,2.02f,2.51f,0};
            f.ambient = {.125f,.168f,.315f,available};
            f.bounce = {.135f,.053f,.075f,0};
            f.fog = {.096f,.098f,.207f,.012f};
            break;
        case Venue::Arena:
            key = unit({-.28f,-.38f,1});
            f.key = vector(key,5.12f);
            f.keyLight = {2.72f,2.58f,2.46f,0};
            f.ambient = {.159f,.177f,.235f,available};
            f.bounce = {.068f,.047f,.075f,0};
            f.fog = {.063f,.081f,.144f,.023f};
            exposure = .82f;
            break;
    }
    const bool portrait = game.inDialogue() ||
                          game.scenePage() == Page::Epilogue || game.scenePage() == Page::Walkout ||
                          game.scenePage() == Page::Verdict;
    const Page page = game.scenePage();
    const bool match = page == Page::Ring || page == Page::Break || page == Page::Walkout ||
                       page == Page::Receipt || page == Page::Verdict;
    f.bounce.w = match ? 1.f : 0.f;
    const float focus = len(view.target-view.eye);
    const float radius = portrait ? 2.25f : std::max(4.2f,focus*.86f);
    const float texel = 2*radius/passes.nearSize;
    auto snap = [texel](float x) { return std::round(x/texel)*texel; };
    const V aim = view.target - key * (view.target.z/key.z);
    f.nearShadow = {snap(aim.x), snap(aim.y), radius, 1.f/passes.nearSize};
    if (game.outside) {
        // Stabilise the large cascade on its own texel grid as the player
        // moves through streets well outside the gym's original bounds.
        constexpr float wide = 43.f;
        const float cell = 2.f*wide/passes.farSize;
        V look = aim + unit(forward.xy())*12.f;
        f.farShadow = {std::round(look.x/cell)*cell,std::round(look.y/cell)*cell,wide,1.f/passes.farSize};
    } else f.farShadow = {0,0,15.5f,1.f/passes.farSize};
    f.pixel = {float(passes.width),float(passes.height),1.f/passes.width,1.f/passes.height};
    const float aperture = portrait ? .96f : match ? .90f : page == Page::Lesson ? .62f : 0;
    f.lens = {focus, passes.quality > 0 ? aperture : 0, exposure, game.prefs.contrast ? 1.105f : 1.f};
    const size_t count = std::min<size_t>(game.hall.lights.size(),32);
    f.keyLight.w = float(count);
    for (size_t i = 0; i < count; ++i) {
        const auto& l = game.hall.lights[i];
        f.bulbs[2*i] = vector(l.p,1.f/std::max(.01f,sq(l.radius)));
        f.bulbs[2*i+1] = {sq(l.color.r),sq(l.color.g),sq(l.color.b),l.power*2.35f};
    }
    return f;
}

ComPtr<ID3DBlob> shader(int source, const char* entry, const char* model) {
    ComPtr<ID3DBlob> code, errors;
    Bytes bytes = asset(source);
    auto result = D3DCompile(bytes.data, bytes.size, entry, nullptr, nullptr, entry, model,
                             D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_ENABLE_STRICTNESS,
                             0, &code, &errors);
    if (FAILED(result) && errors)
        throw std::runtime_error(std::string("Shader ") + entry + "\n" +
                                 static_cast<const char*>(errors->GetBufferPointer()));
    check(result, "Compiling the scene shaders");
    return code;
}

struct Stream {
    ComPtr<ID3D11Buffer> buffer;
    UINT reserved = 0;

    template<class T, class Fill>
    void upload(ID3D11Device* device, ID3D11DeviceContext* ctx,
                UINT binding, size_t count, Fill fill) {
        if (!count) return;
        if (count > std::numeric_limits<UINT>::max()/sizeof(T)) throw std::runtime_error("Mesh too large");
        UINT bytes = UINT(count*sizeof(T));
        if (reserved < bytes) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = (bytes + 65535u) & ~65535u;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = binding;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            check(device->CreateBuffer(&desc,nullptr,&buffer), "Allocating a vertex stream");
            reserved = desc.ByteWidth;
        }
        D3D11_MAPPED_SUBRESOURCE map{};
        check(ctx->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map), "Updating a mesh");
        fill(static_cast<T*>(map.pData));
        ctx->Unmap(buffer.Get(),0);
    }
};

struct Geometry {
    Stream vertices, indices;
    UINT count = 0;
    void set(ID3D11Device* device, ID3D11DeviceContext* ctx, const Mesh& mesh) {
        vertices.upload<PackedVertex>(device,ctx,D3D11_BIND_VERTEX_BUFFER,mesh.v.size(),[&](PackedVertex* out) {
            for (const auto& v : mesh.v) *out++ = {v.p,v.n,v.ink.color,address(v,v.n)};
        });
        indices.upload<uint32_t>(device,ctx,D3D11_BIND_INDEX_BUFFER,mesh.idx.size(),[&](uint32_t* out) {
            std::memcpy(out, mesh.idx.data(), mesh.idx.size()*sizeof(uint32_t));
        });
        count = UINT(mesh.idx.size());
    }
    void submit(ID3D11DeviceContext* ctx) const {
        if (!count) return;
        UINT stride = sizeof(PackedVertex), offset = 0;
        ctx->IASetVertexBuffers(0,1,vertices.buffer.GetAddressOf(),&stride,&offset);
        ctx->IASetIndexBuffer(indices.buffer.Get(),DXGI_FORMAT_R32_UINT,0);
        ctx->DrawIndexed(count,0,0);
    }
};
} // namespace

class Renderer::Device {
public:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<IWICImagingFactory> imaging;
    bool warp = false;
    ColorTarget output;
    ColorTarget composite;
    const ColorTarget& canvasSurface() const { return composite.render ? composite : output; }
    Passes passes;
    int width = 0, height = 0, worldVersion = -1;
    Geometry venue, moving;
    Stream text;
    ComPtr<ID3D11Buffer> frameBuffer, auxiliary, screen;
    ComPtr<ID3D11InputLayout> geometryFormat, shadowFormat, printFormat;
    ComPtr<ID3D11VertexShader> sceneVS, shadowVS, windowVS, printVS;
    ComPtr<ID3D11PixelShader> scenePS, skyPS, glowPS, blurPS, tonePS, edgesPS, printPS;
    ComPtr<ID3D11DepthStencilState> caster, front, visible, flat;
    ComPtr<ID3D11RasterizerState> doubleSided;
    ComPtr<ID3D11SamplerState> comparison, linear, nearest, letters;
    ComPtr<ID3D11BlendState> blend;
    std::array<ComPtr<ID3D11ShaderResourceView>,4> materials;
    std::array<ComPtr<ID3D11ShaderResourceView>,3> sheets;

    explicit Device(HWND window);
    ~Device() { if (ctx) { ctx->ClearState(); ctx->Flush(); } }
    void createSwap(HWND window);
    void size(int w, int h);
    void shaders();
    void states();
    ComPtr<ID3D11ShaderResourceView> texture(int number, bool srgb = false);
    void draw(const Game& game, const Press& canvas, int w, int h);
    void venuePasses(const Game& game);
    void fullscreen(ID3D11PixelShader* ps);
    void print(const Press& canvas);
    Capture capture(const std::wstring& pngFile);

    void viewport(int w, int h) const {
        D3D11_VIEWPORT v{0,0,float(w),float(h),0,1};
        ctx->RSSetViewports(1,&v);
    }
    void clearInputs() const {
        ID3D11ShaderResourceView* empty[6]{};
        ctx->PSSetShaderResources(0,6,empty);
    }
    void setTarget(const ColorTarget& target) const {
        ctx->OMSetRenderTargets(1,target.render.GetAddressOf(),nullptr);
    }
    void pair() const {
        venue.submit(ctx.Get());
        moving.submit(ctx.Get());
    }
    void pipeline(ID3D11VertexShader* vs, ID3D11PixelShader* ps, ID3D11InputLayout* format) const {
        ctx->IASetInputLayout(format);
        ctx->VSSetShader(vs,nullptr,0);
        ctx->PSSetShader(ps,nullptr,0);
    }
};

Renderer::Device::Device(HWND window) {
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&imaging)), "Starting Windows Imaging Component");
    auto create = [&](D3D_DRIVER_TYPE type) {
        D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        return D3D11CreateDevice(nullptr,type,nullptr,0,&level,1,D3D11_SDK_VERSION,&device,nullptr,&ctx);
    };
    if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE))) {
        check(create(D3D_DRIVER_TYPE_WARP), "Opening Direct3D 11. Check your display driver");
        warp = true;
    }
    if (window) createSwap(window);
    shaders();
    states();
    sheets[0] = texture(ROUND_TYPE);
    sheets[1] = texture(ROUND_PHOTO);
    sheets[2] = texture(ROUND_CAST);
    materials[0] = texture(ROUND_FACES,true);
    materials[1] = texture(ROUND_PORES);
    materials[2] = texture(ROUND_FINISH);
    materials[3] = texture(ROUND_RELIEF);
}

void Renderer::Device::createSwap(HWND window) {
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    check(device.As(&dxgi), "Getting the DXGI device");
    check(dxgi->GetAdapter(&adapter), "Reading the selected display adapter");
    check(adapter->GetParent(IID_PPV_ARGS(&factory)), "Opening the display factory");
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.OutputWindow = window;
    desc.BufferDesc.Format = displayFormat;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    if (FAILED(factory->CreateSwapChain(device.Get(), &desc, &swap))) {
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        check(factory->CreateSwapChain(device.Get(), &desc, &swap), "Opening the game window");
    }
    factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    ComPtr<IDXGIDevice1> queue;
    if (SUCCEEDED(dxgi.As(&queue))) queue->SetMaximumFrameLatency(1);
}

void Renderer::Device::size(int w, int h) {
    if (width == w && height == h) return;
    ctx->OMSetRenderTargets(0,nullptr,nullptr);
    clearInputs();
    output = {};
    composite = {};
    if (swap) {
        check(swap->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0), "Resizing the presentation buffers");
        check(swap->GetBuffer(0,IID_PPV_ARGS(&output.texture)), "Getting the window surface");
        check(device->CreateRenderTargetView(output.texture.Get(),nullptr,&output.render), "Binding the window");
    } else {
        output.create(device.Get(),w,h,displayFormat);
    }
    // Resolve the color-graded scene and vector UI together. Only this final
    // surface is multisampled, leaving the HDR and shadow passes inexpensive.
    const UINT coverage = w*h > 3900000 ? 2 : 4;
    UINT levels = 0;
    if (!warp && SUCCEEDED(device->CheckMultisampleQualityLevels(displayFormat,coverage,&levels)) && levels) {
        D3D11_TEXTURE2D_DESC info{};
        info.Width = w;
        info.Height = h;
        info.ArraySize = info.MipLevels = 1;
        info.SampleDesc.Count = coverage;
        info.Format = displayFormat;
        info.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (SUCCEEDED(device->CreateTexture2D(&info,nullptr,&composite.texture))) {
            if (FAILED(device->CreateRenderTargetView(composite.texture.Get(),nullptr,&composite.render)))
                composite = {};
        }
    }
    width = w;
    height = h;
}

void Renderer::Device::shaders() {
    auto vertex = [&](int id, const char* name, ComPtr<ID3D11VertexShader>& target) {
        auto code = shader(id,name,"vs_5_0");
        check(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&target),name);
        return code;
    };
    auto pixel = [&](int id, const char* name, ComPtr<ID3D11PixelShader>& target) {
        auto code = shader(id,name,"ps_5_0");
        check(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&target),name);
    };
    const D3D11_INPUT_ELEMENT_DESC geometry[] = {
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,36,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",1,DXGI_FORMAT_R32G32_FLOAT,0,44,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",2,DXGI_FORMAT_R32G32_FLOAT,0,52,D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    const D3D11_INPUT_ELEMENT_DESC lettering[] = {
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,16,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,20,D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    auto scene = vertex(ROUND_SCENE,"SceneVS",sceneVS);
    check(device->CreateInputLayout(geometry,6,scene->GetBufferPointer(),scene->GetBufferSize(),
                                     &geometryFormat),"Preparing material inputs");
    auto shadow = vertex(ROUND_SCENE,"ShadowVS",shadowVS);
    check(device->CreateInputLayout(geometry,1,shadow->GetBufferPointer(),shadow->GetBufferSize(),
                                     &shadowFormat),"Preparing shadow inputs");
    auto letter = vertex(ROUND_UI,"PrintVS",printVS);
    check(device->CreateInputLayout(lettering,4,letter->GetBufferPointer(),letter->GetBufferSize(),
                                     &printFormat),"Preparing type inputs");
    vertex(ROUND_POST,"FullVS",windowVS);
    pixel(ROUND_SCENE,"ScenePS",scenePS);
    pixel(ROUND_SCENE,"SkyPS",skyPS);
    pixel(ROUND_POST,"GlowPS",glowPS);
    pixel(ROUND_POST,"BlurPS",blurPS);
    pixel(ROUND_POST,"TonePS",tonePS);
    pixel(ROUND_POST,"EdgesPS",edgesPS);
    pixel(ROUND_UI,"PrintPS",printPS);
}

void Renderer::Device::states() {
    auto constants = [&](UINT bytes, ComPtr<ID3D11Buffer>& target) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = bytes;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        check(device->CreateBuffer(&desc,nullptr,&target),"Allocating shader constants");
    };
    constants(sizeof(Frame),frameBuffer);
    constants(sizeof(Vector4),auxiliary);
    constants(sizeof(Vector4),screen);
    auto depth = [&](D3D11_COMPARISON_FUNC compare, bool write, ComPtr<ID3D11DepthStencilState>& target) {
        D3D11_DEPTH_STENCIL_DESC d{};
        d.DepthEnable = compare != D3D11_COMPARISON_ALWAYS;
        d.DepthWriteMask = write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        d.DepthFunc = compare;
        check(device->CreateDepthStencilState(&d,&target),"Creating a depth state");
    };
    depth(D3D11_COMPARISON_LESS,true,caster);
    depth(D3D11_COMPARISON_GREATER,true,front);
    depth(D3D11_COMPARISON_EQUAL,false,visible);
    depth(D3D11_COMPARISON_ALWAYS,false,flat);
    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    r.DepthClipEnable = true;
    r.MultisampleEnable = true;
    check(device->CreateRasterizerState(&r,&doubleSided),"Creating the surface rasterizer");
    auto sampler = [&](D3D11_FILTER filter, bool shadow, float lod, float bias, ComPtr<ID3D11SamplerState>& target) {
        D3D11_SAMPLER_DESC desc{};
        desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = shadow ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_NEVER;
        desc.Filter = filter;
        desc.MaxAnisotropy = 1;
        desc.MaxLOD = lod;
        desc.MipLODBias = bias;
        check(device->CreateSamplerState(&desc,&target),"Creating a texture filter");
    };
    sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR,false,12.f,0,linear);
    sampler(D3D11_FILTER_MIN_MAG_MIP_POINT,false,0,0,nearest);
    sampler(D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT,true,0,0,comparison);
    sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR,false,2.5f,-.32f,letters);
    D3D11_BLEND_DESC alpha{};
    auto& a = alpha.RenderTarget[0];
    a.BlendEnable = true;
    a.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    a.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    a.BlendOp = a.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    a.SrcBlendAlpha = D3D11_BLEND_ONE;
    a.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    a.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    check(device->CreateBlendState(&alpha,&blend),"Setting up menu compositing");
}

ComPtr<ID3D11ShaderResourceView> Renderer::Device::texture(int number, bool srgb) {
    const auto bytes = asset(number);
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> page;
    ComPtr<IWICFormatConverter> converter;
    check(imaging->CreateStream(&stream),"Opening texture data");
    check(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data),bytes.size),"Reading texture data");
    check(imaging->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder),
          "Starting the PNG decoder");
    check(decoder->GetFrame(0,&page),"Extracting the PNG frame");
    check(imaging->CreateFormatConverter(&converter),"Converting PNG channels");
    check(converter->Initialize(page.Get(),GUID_WICPixelFormat32bppRGBA,
                               WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),
          "Converting texture channels to RGBA");
    UINT w = 0, h = 0;
    check(converter->GetSize(&w,&h),"Reading texture dimensions");
    if (!w || !h || w>8192 || h>8192) throw std::runtime_error("Invalid texture dimensions");
    std::vector<BYTE> pixels(size_t(w)*h*4);
    check(converter->CopyPixels(nullptr,w*4,UINT(pixels.size()),pixels.data()),"Decoding a texture");

    D3D11_TEXTURE2D_DESC info{};
    info.Width = w;
    info.Height = h;
    info.ArraySize = info.SampleDesc.Count = 1;
    info.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : displayFormat;
    info.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    info.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> image;
    ComPtr<ID3D11ShaderResourceView> view;
    check(device->CreateTexture2D(&info,nullptr,&image),"Allocating the texture library");
    ctx->UpdateSubresource(image.Get(),0,nullptr,pixels.data(),w*4,0);
    check(device->CreateShaderResourceView(image.Get(),nullptr,&view),"Binding a texture");
    ctx->GenerateMips(view.Get());
    return view;
}

void Renderer::Device::fullscreen(ID3D11PixelShader* ps) {
    pipeline(windowVS.Get(),ps,nullptr);
    ctx->Draw(3,0);
}

void Renderer::Device::venuePasses(const Game& game) {
    if (game.worldVersion != worldVersion) {
        venue = {};
        venue.set(device.Get(),ctx.Get(),game.hall.fixed);
        worldVersion = game.worldVersion;
    }
    moving.set(device.Get(),ctx.Get(),game.motion);
    if (warp) {
        float s = std::min(1.f,960.f/std::max(width,height));
        passes.prepare(device.Get(),int(width*s),int(height*s),0);
    } else {
        passes.prepare(device.Get(),width,height,std::clamp(game.prefs.quality,0,2));
    }
    Frame data = lighting(game,passes);
    ctx->UpdateSubresource(frameBuffer.Get(),0,nullptr,&data,0,0);
    ID3D11Buffer* buffers[] = {frameBuffer.Get(),auxiliary.Get()};
    ctx->VSSetConstantBuffers(0,2,buffers);
    ctx->PSSetConstantBuffers(0,2,buffers);
    ID3D11SamplerState* filters[] = {linear.Get(), comparison.Get(), nearest.Get()};
    ctx->PSSetSamplers(0,3,filters);

    pipeline(shadowVS.Get(),nullptr,shadowFormat.Get());
    ctx->OMSetDepthStencilState(caster.Get(),0);
    for (int i = 0; i < 2; ++i) {
        int resolution = i ? passes.farSize : passes.nearSize;
        viewport(resolution,resolution);
        const auto& map = i ? data.farShadow : data.nearShadow;
        ctx->UpdateSubresource(auxiliary.Get(),0,nullptr,&map,0,0);
        auto target = passes.shadow[i].render.Get();
        ctx->ClearDepthStencilView(target,D3D11_CLEAR_DEPTH,1,0);
        ctx->OMSetRenderTargets(0,nullptr,target);
        pair();
    }

    // Keep the same vertex shader for both camera passes so the EQUAL test
    // rejects covered geometry before material and lighting evaluation.
    viewport(passes.width,passes.height);
    ctx->OMSetDepthStencilState(front.Get(),0);
    ctx->ClearDepthStencilView(passes.depth.render.Get(),D3D11_CLEAR_DEPTH,0,0);
    ctx->OMSetRenderTargets(0,nullptr,passes.depth.render.Get());
    pipeline(sceneVS.Get(),nullptr,geometryFormat.Get());
    pair();
    const float blank[] = {.5f,.5f,1.f,0};
    ctx->ClearRenderTargetView(passes.normals.render.Get(),blank);
    ctx->OMSetDepthStencilState(flat.Get(),0);
    setTarget(passes.scene);
    fullscreen(skyPS.Get());

    ID3D11RenderTargetView* colors[] = {passes.scene.render.Get(),passes.normals.render.Get()};
    ctx->OMSetRenderTargets(2,colors,passes.depth.render.Get());
    ctx->OMSetDepthStencilState(visible.Get(),0);
    pipeline(sceneVS.Get(),scenePS.Get(),geometryFormat.Get());
    ID3D11ShaderResourceView* textures[] = {materials[0].Get(), materials[1].Get(),
        materials[2].Get(), materials[3].Get(), passes.shadow[0].read.Get(), passes.shadow[1].read.Get()};
    ctx->PSSetShaderResources(0,6,textures);
    pair();
    clearInputs();

    ctx->OMSetDepthStencilState(flat.Get(),0);
    viewport(passes.bloomWidth,passes.bloomHeight);
    setTarget(passes.glow[0]);
    ctx->PSSetShaderResources(0,1,passes.scene.read.GetAddressOf());
    fullscreen(glowPS.Get());
    for (int axis=0; axis<2; ++axis) {
        Vector4 radius{axis ? 0.f : 1.65f/passes.bloomWidth, axis ? 1.65f/passes.bloomHeight : 0.f,0,0};
        ctx->UpdateSubresource(auxiliary.Get(),0,nullptr,&radius,0,0);
        clearInputs();
        setTarget(passes.glow[1-axis]);
        ctx->PSSetShaderResources(0,1,passes.glow[axis].read.GetAddressOf());
        fullscreen(blurPS.Get());
    }

    viewport(passes.width,passes.height);
    setTarget(passes.graded);
    ID3D11ShaderResourceView* scene[] = {passes.scene.read.Get(), passes.normals.read.Get(),
                                         passes.depth.read.Get(), passes.glow[0].read.Get()};
    ctx->PSSetShaderResources(0,4,scene);
    fullscreen(tonePS.Get());
    clearInputs();
    viewport(width,height);
    setTarget(canvasSurface());
    ctx->PSSetShaderResources(0,1,passes.graded.read.GetAddressOf());
    fullscreen(edgesPS.Get());
    clearInputs();
}

void Renderer::Device::print(const Press& canvas) {
    if (canvas.points.empty()) return;
    text.upload<UIPlane>(device.Get(),ctx.Get(),D3D11_BIND_VERTEX_BUFFER,
                          canvas.points.size(),[&](UIPlane* dst) {
        std::memcpy(dst,canvas.points.data(),canvas.points.size()*sizeof(UIPlane));
    });
    UINT stride = sizeof(UIPlane), offset = 0;
    ctx->IASetVertexBuffers(0,1,text.buffer.GetAddressOf(),&stride,&offset);
    Vector4 transform{2*canvas.scale/width, -2*canvas.scale/height,
                      2*canvas.left/width-1, 1-2*canvas.top/height};
    ctx->UpdateSubresource(screen.Get(),0,nullptr,&transform,0,0);
    ctx->VSSetConstantBuffers(0,1,screen.GetAddressOf());
    ctx->OMSetDepthStencilState(flat.Get(),0);
    ctx->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    pipeline(printVS.Get(),printPS.Get(),printFormat.Get());
    for (const auto& group : canvas.groups) {
        auto& page = sheets[static_cast<size_t>(group.sheet)];
        const auto& filter = group.sheet == Sheet::Ink ? letters : linear;
        ctx->PSSetSamplers(0,1,filter.GetAddressOf());
        ctx->PSSetShaderResources(0,1,page.GetAddressOf());
        ctx->Draw(group.count,group.offset);
    }
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    clearInputs();
}

void Renderer::Device::draw(const Game& game, const Press& canvas, int w, int h) {
    size(w,h);
    ctx->RSSetState(doubleSided.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (game.worldLive) {
        venuePasses(game);
    } else {
        if (worldVersion != -1) {
            venue = {};
            moving = {};
            passes = {};
            worldVersion = -1;
        }
        viewport(width,height);
        setTarget(canvasSurface());
        const float ground[] = {.0235f,.051f,.055f,1};
        ctx->ClearRenderTargetView(canvasSurface().render.Get(),ground);
    }
    print(canvas);
    ctx->OMSetRenderTargets(0,nullptr,nullptr);
    if (composite.render)
        ctx->ResolveSubresource(output.texture.Get(),0,composite.texture.Get(),0,displayFormat);
}

Capture Renderer::Device::capture(const std::wstring& pngFile) {
    D3D11_TEXTURE2D_DESC info{};
    output.texture->GetDesc(&info);
    info.Usage = D3D11_USAGE_STAGING;
    info.BindFlags = info.MiscFlags = 0;
    info.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    check(device->CreateTexture2D(&info,nullptr,&staging),"Creating a readback surface");
    ctx->CopyResource(staging.Get(),output.texture.Get());
    Capture capture;
    capture.width = info.Width;
    capture.height = info.Height;
    const UINT pitch = info.Width*4;
    capture.rgba.resize(size_t(pitch)*info.Height);
    D3D11_MAPPED_SUBRESOURCE map{};
    check(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&map),"Reading the rendered frame");
    for (UINT y=0; y<info.Height; ++y) {
        std::memcpy(capture.rgba.data()+size_t(y)*pitch,
                    static_cast<const BYTE*>(map.pData)+size_t(y)*map.RowPitch,pitch);
    }
    ctx->Unmap(staging.Get(),0);
    if (pngFile.empty()) return capture;
    ComPtr<IWICStream> outputFile;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> image;
    check(imaging->CreateStream(&outputFile),"Creating the image stream");
    check(outputFile->InitializeFromFilename(pngFile.c_str(),GENERIC_WRITE),"Opening the image file");
    check(imaging->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder),"Choosing the PNG encoder");
    check(encoder->Initialize(outputFile.Get(),WICBitmapEncoderNoCache),"Starting the PNG encoder");
    check(encoder->CreateNewFrame(&image,nullptr),"Starting the output image");
    check(image->Initialize(nullptr),"Preparing image properties");
    check(image->SetSize(info.Width,info.Height),"Setting image dimensions");
    auto format = GUID_WICPixelFormat32bppBGRA;
    check(image->SetPixelFormat(&format),"Setting diagnostic pixel format");
    if (!IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA)) throw std::runtime_error("Unexpected image format.");
    std::vector<BYTE> row(pitch);
    for (UINT y=0; y<info.Height; ++y) {
        const BYTE* line = capture.rgba.data()+size_t(y)*pitch;
        for (UINT x=0;x<pitch;x+=4) {
            row[x]=line[x+2]; row[x+1]=line[x+1]; row[x+2]=line[x]; row[x+3]=255;
        }
        check(image->WritePixels(1,pitch,pitch,row.data()),"Encoding the frame");
    }
    check(image->Commit(),"Finishing the frame");
    check(encoder->Commit(),"Saving the frame");
    return capture;
}

Renderer::Renderer(HWND window) : gpu(std::make_unique<Device>(window)) {}
Renderer::~Renderer() = default;
bool Renderer::software() const { return gpu->warp; }
void Renderer::draw(const Game& game, const Press& canvas, int w, int h) { gpu->draw(game,canvas,w,h); }
HRESULT Renderer::present() { return gpu->swap ? gpu->swap->Present(1,0) : S_OK; }
Capture Renderer::capture(const std::wstring& path) { return gpu->capture(path); }

} // namespace roundpc
