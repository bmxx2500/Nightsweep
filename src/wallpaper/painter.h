#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;

struct Scene {
    const char *name, *about, *code;
    float scale;                 // soft scenes are drawn smaller and stretched, which saves a lot of power
    const char* style = "Calm";  // one of kStyles, for the filters
};

extern const std::vector<Scene> kScenes;

struct Effect {
    const char *name, *code;
};

extern const std::vector<Effect> kEffects;  // weather and lights. The first is none.

/** Draws the built-in scenes and pictures. Each scene is one small graphics program. */
class Painter {
public:
    Painter(ID3D11Device* dev, ID3D11DeviceContext* ctx);
    bool DrawScene(int scene, double seconds, ID3D11RenderTargetView* to, int w, int h);
    bool DrawPicture(ID3D11ShaderResourceView* pic, int pw, int ph, ID3D11RenderTargetView* to, int w, int h);  // fills
    bool DrawArt(ID3D11ShaderResourceView* pic, int pw, int ph, double seconds, ID3D11RenderTargetView* to, int w,
                 int h);
    bool DrawEffect(int effect, double seconds, ID3D11RenderTargetView* to, int w, int h);  // over what is there
    float light = 1;                                                                        // 0 to 1, for dimming
    bool follow = false;           // pictures lean towards the mouse
    float mouseX = 0, mouseY = 0;  // -1 to 1 from the middle of the screen
    std::string error;

private:
    bool Draw(ID3D11PixelShader* ps, float seconds, float px, float py, ID3D11RenderTargetView* to, int w, int h,
              ID3D11BlendState* mix = nullptr);
    ComPtr<ID3D11PixelShader> Compile(const std::string& code);
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11SamplerState> smooth;
    ComPtr<ID3D11RasterizerState> flat;
    ComPtr<ID3D11PixelShader> picture, art;
    std::vector<ComPtr<ID3D11PixelShader>> scenes, effects;
    ComPtr<ID3D11BlendState> over;
};
