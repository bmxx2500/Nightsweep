#include "painter.h"
#include <d3dcompiler.h>
#include <cmath>
#include <cstring>

// Shared by every scene. A scene is "float3 scene(float2 uv, float2 p)": uv runs 0 to 1 from the top left, and p is
// centred with up being positive and the height running from -0.5 to 0.5. T is the time in seconds.
static const char* kShared = R"(
cbuffer C : register(b0) { float2 R; float T; float unused; float2 P; float2 more; };
float hash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float noise(float2 p) {
    float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
}
float fbm(float2 p) {
    float v = 0, a = .5;
    for (int i = 0; i < 5; i++) { v += a * noise(p); p = float2(1.6 * p.x + 1.2 * p.y, 1.6 * p.y - 1.2 * p.x); a *= .5; }
    return v;
}
float stars(float2 p, float size) {
    p *= size; float2 i = floor(p), f = frac(p) - .5; float r = hash(i);
    float2 o = (float2(hash(i + 7.1), hash(i + 3.7)) - .5) * .7;
    return smoothstep(.93, 1, r) * (.6 + .4 * sin(T * (1 + r * 2) + r * 400)) * smoothstep(.07, 0, length(f - o));
}
)";

static const char* kMain = R"(
float4 main(float4 pos : SV_Position) : SV_Target {
    float2 uv = pos.xy / R, p = float2((uv.x - .5) * R.x / R.y, .5 - uv.y);
    return float4(saturate(scene(uv, p)) + (hash(pos.xy) - .5) / 255, 1);
}
)";

const std::vector<Scene> kScenes = {{"Moonlit hills", "A crescent moon over drifting purple hills",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.03, .02, .09), float3(.27, .13, .42), pow(uv.y, 1.6));
    c += stars(p + float2(T * .002, 0), 34) * (1 - uv.y) + stars(p + float2(T * .001, 5), 60) * .6 * (1 - uv.y);
    float2 m = p - float2(.42, .24);
    float moon = smoothstep(.082, .079, length(m)) * smoothstep(.068, .074, length(m - float2(.036, .02)));
    c += moon * float3(.95, .88, 1) + .06 / (1 + 60 * dot(m, m)) * float3(.7, .5, 1);
    float n = floor(T / 9), t = frac(T / 9) * 9;                 // a shooting star now and then
    float2 a = float2(-.7 + 1.1 * hash(float2(n, 1)), .2 + .25 * hash(float2(n, 2))), d = normalize(float2(1, -.35));
    float2 q = p - a - d * t * .9; float along = dot(q, -d), off = abs(dot(q, float2(-d.y, d.x)));
    c += step(0, along) * smoothstep(.22, 0, along) * smoothstep(.0025, 0, off) * smoothstep(1.1, .5, t);
    for (int i = 0; i < 5; i++) {
        float k = i / 4., x = p.x * (1.4 + k * 1.2) + T * (.006 + .022 * k) + i * 13.7;
        float top = -.02 - k * .32 + (noise(float2(x, i)) - .5) * .28 + (noise(float2(x * 3.1, i)) - .5) * .06;
        float3 hill = lerp(float3(.25, .13, .42), float3(.025, .015, .06), k);
        c = lerp(c, hill + .05 * (1 - k) * smoothstep(-.3, 0, p.y - top), smoothstep(.0015, -.0015, p.y - top));
    }
    return c;
})",
                                     .75f},
                                    {"Aurora", "Slow curtains of light in a starry sky",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.015, .015, .05), float3(.07, .035, .14), uv.y);
    c += stars(p, 40) * (1 - uv.y * .7);
    for (int i = 0; i < 3; i++) {
        float x = p.x * (1 + i * .35) + i * 4.7;
        float base = -.16 + i * .1 + .22 * (fbm(float2(x * .9 + T * .03, T * .035 + i * 9)) - .5) + .06 * sin(x * 2 + T * .2);
        float up = p.y - base, rays = .55 + .45 * noise(float2(x * 16 + 5 * fbm(float2(x * 2, T * .1)), T * .35 + i));
        float light = smoothstep(-.012, .02, up) * exp(-max(up, 0) * (5.5 - i)) * rays;
        c += light * lerp(float3(.2, .95, .7), float3(.62, .25, 1), saturate(up * 3.4 + i * .18)) * (.62 - i * .1);
    }
    return c;
})",
                                     .5f},
                                    {"Nebula", "Purple clouds folding in deep space",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float2 q = p * 2.1; float t = T * .025;
    float a = fbm(q + float2(t, -t * .6)), b = fbm(q + float2(4.2 - t * .7, 1.3 + t));
    float v = fbm(q + 2.6 * float2(a, b) + t * .5);
    float3 c = lerp(float3(.02, .01, .05), float3(.3, .1, .62), smoothstep(.25, .85, v));
    c += float3(.75, .2, .7) * pow(saturate(b * v * 1.7), 3) + float3(.15, .35, .9) * pow(saturate(a * 1.15), 6) * .8;
    c += (stars(p, 44) + .6 * stars(p + 3, 75)) * (1.1 - v);
    return c * (1 - .55 * dot(p, p));
})",
                                     .5f},
                                    {"Neon drive", "An endless grid under a setting sun",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float h = -.06; float3 c;
    if (p.y > h) {
        float y = (p.y - h) / (.5 - h);
        c = lerp(float3(.42, .1, .5), float3(.03, .015, .09), pow(y, .55)) + stars(p, 40) * y;
        float2 s = p - float2(0, .13); float r = length(s);
        float bars = smoothstep(-.004, .004, sin((s.y + T * .012) * 110) * .02 + (s.y + .1) * .16);
        float3 sun = lerp(float3(1, .2, .62), float3(1, .78, .35), saturate(s.y * 3 + .5));
        c = lerp(c, sun, smoothstep(.202, .198, r) * bars);
        c += float3(.9, .25, .8) * .035 / (.06 + r * r * 3.2);
        float x = p.x * 2.4, top = h + .02 + .13 * noise(float2(x * 1.7, 3)) * smoothstep(.25, .9, abs(p.x));
        c = lerp(c, float3(.06, .02, .13), smoothstep(.002, -.002, p.y - top));
    } else {
        float z = .16 / (h - p.y + .002); float2 g = float2(p.x * z * 5, z * 3 + T * .9);
        float2 w = float2(z * 5, z * z * 19) / R.y * 1.3, d = abs(frac(g + .5) - .5);
        float2 l = smoothstep(w * 1.6 + .015, w * .3, d);
        c = float3(.045, .015, .1) + max(l.x, l.y) * lerp(float3(.35, .25, 1), float3(1, .3, .9), saturate(z * .35)) / (1 + z * z * .035);
        c += float3(.6, .12, .55) * exp(-(h - p.y) * 22) * .7;
    }
    return c;
})",
                                     .75f},
                                    {"Violet rain", "Glowing streaks falling in the dark",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.02, .015, .05), float3(.08, .035, .16), uv.y);
    for (int i = 0; i < 4; i++) {
        float n = 26 + i * 22, x = p.x * n + i * 17.3, id = floor(x), r = hash(float2(id, i)), r2 = hash(float2(id, i + 9));
        float y = frac(uv.y * (.55 + .3 * r2) - T * (.1 + .16 * r) / (1 + i * .35) + r * 7);
        float tail = pow(y, 7) * smoothstep(1, .994, y), thin = smoothstep(.16, .0, abs(frac(x) - .5));
        c += step(.45, r2) * tail * thin * lerp(float3(.45, .2, 1), float3(1, .45, .95), r) * (1.15 - i * .24);
        c += step(.45, r2) * smoothstep(.985, .996, y) * smoothstep(1, .997, y) * thin * .7;
    }
    return c + float3(.2, .07, .35) * .3 * fbm(float2(p.x * 2, p.y * 2 + T * .05)) * uv.y;
})",
                                     .75f},
                                    {"Silk", "Smooth ribbons of purple light",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.045, .025, .1), float3(.015, .01, .04), length(p));
    for (int i = 0; i < 9; i++) {
        float k = i / 8., y = .17 * sin(p.x * (1.5 + k * .7) + T * (.16 + k * .07) + k * 2.6) +
                              .08 * sin(p.x * 3.3 - T * .21 + k * 4) + (k - .5) * .2;
        float d = p.y - y, glow = .0021 / (abs(d) + .0016);
        float3 tone = lerp(float3(.32, .22, 1), float3(1, .3, .82), .5 + .5 * sin(k * 3 + p.x * 1.2 + T * .1));
        c += tone * (glow * .33 + .045 * smoothstep(-.22, 0, d) * step(d, 0));
    }
    return c;
})",
                                     .6f}};

struct Constants {
    float w, h, t, unused, pw, ph, more[2];
};

Painter::Painter(ID3D11Device* d, ID3D11DeviceContext* c) : dev(d), ctx(c), scenes(kScenes.size()) {
    static const char* code =
        "float4 main(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); }";
    ComPtr<ID3DBlob> b, e;
    if (SUCCEEDED(D3DCompile(code, strlen(code), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &b, &e)))
        dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs);
    D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    dev->CreateBuffer(&bd, nullptr, &cb);
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    dev->CreateSamplerState(&sd, &smooth);
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&rd, &flat);
}

ComPtr<ID3D11PixelShader> Painter::Compile(const std::string& code) {
    ComPtr<ID3DBlob> b, e;
    ComPtr<ID3D11PixelShader> ps;
    auto all = kShared + code;
    if (FAILED(D3DCompile(all.data(), all.size(), nullptr, nullptr, nullptr, "main", "ps_4_0",
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e)))
        error = e ? std::string((const char*)e->GetBufferPointer(), e->GetBufferSize()) : "It couldn't be compiled.";
    else
        dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps);
    return ps;
}

bool Painter::Draw(ID3D11PixelShader* ps, float t, float pw, float ph, ID3D11RenderTargetView* to, int w, int h) {
    if (!ps || !vs || !cb || !to) return false;
    Constants k{(float)w, (float)h, t, 0, pw, ph, {}};
    ctx->UpdateSubresource(cb.Get(), 0, nullptr, &k, 0, 0);
    D3D11_VIEWPORT v{0, 0, (float)w, (float)h, 0, 1};
    ctx->RSSetViewports(1, &v);
    ctx->RSSetState(flat.Get());
    ctx->OMSetRenderTargets(1, &to, nullptr);
    ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    ctx->OMSetDepthStencilState(nullptr, 0);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.Get(), nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShader(ps, nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    ctx->PSSetSamplers(0, 1, smooth.GetAddressOf());
    ctx->Draw(3, 0);
    ID3D11RenderTargetView* none = nullptr;
    ctx->OMSetRenderTargets(1, &none, nullptr);
    return true;
}

bool Painter::DrawScene(int i, double t, ID3D11RenderTargetView* to, int w, int h) {
    if (i < 0 || i >= (int)kScenes.size()) return false;
    if (!scenes[i]) scenes[i] = Compile(std::string(kScenes[i].code) + kMain);
    return Draw(scenes[i].Get(), (float)std::fmod(t, 7200.), 0, 0, to, w, h);
}

bool Painter::DrawPicture(ID3D11ShaderResourceView* pic, int pw, int ph, ID3D11RenderTargetView* to, int w, int h) {
    if (!picture)
        picture = Compile(R"(
Texture2D pic : register(t0); SamplerState s : register(s0);
float4 main(float4 pos : SV_Position) : SV_Target {
    float k = max(R.x / P.x, R.y / P.y);                         // fills the screen, cropping what doesn't fit
    return float4(pic.Sample(s, .5 + (pos.xy - R * .5) / (P * k)).rgb, 1);
})");
    ctx->PSSetShaderResources(0, 1, &pic);
    bool ok = Draw(picture.Get(), 0, (float)pw, (float)ph, to, w, h);
    ID3D11ShaderResourceView* none = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
    return ok;
}
