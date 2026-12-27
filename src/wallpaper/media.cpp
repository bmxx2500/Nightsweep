// Videos through Windows' own media engine, and GIFs and pictures through its image tools. No codecs are bundled.
#include "media.h"
#include <d3d10.h>
#include <mfapi.h>
#include <mfmediaengine.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <atomic>
#include <cmath>

static bool MakeTexture(ID3D11Device* dev, int w, int h, bool target, ComPtr<ID3D11Texture2D>& t,
                        ComPtr<ID3D11ShaderResourceView>& v) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w;
    d.Height = h;
    d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | (target ? D3D11_BIND_RENDER_TARGET : 0);
    t.Reset();
    v.Reset();
    return SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &t)) &&
           SUCCEEDED(dev->CreateShaderResourceView(t.Get(), nullptr, &v));
}

/* GIFs and pictures: frames are built up one at a time, so long GIFs don't fill the memory */

class Picture : public Media {
public:
    bool Open(const std::wstring& file, ID3D11Device* dev, ID3D11DeviceContext* c, std::string& why) {
        ctx = c;
        why = "Windows can't open that picture.";
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                  &dec)) ||
            FAILED(dec->GetFrameCount(&count)) || !count)
            return false;
        ComPtr<IWICMetadataQueryReader> m;
        GUID kind{};
        dec->GetContainerFormat(&kind);
        gif = kind == GUID_ContainerFormatGif;
        if (gif && SUCCEEDED(dec->GetMetadataQueryReader(&m))) {
            w = Number(m.Get(), L"/logscrdesc/Width", 0);
            h = Number(m.Get(), L"/logscrdesc/Height", 0);
        }
        if (!gif) count = 1;
        if (!w || !h) {
            ComPtr<IWICBitmapFrameDecode> f;
            UINT fw = 0, fh = 0;
            if (FAILED(dec->GetFrame(0, &f)) || FAILED(f->GetSize(&fw, &fh))) return false;
            w = fw;
            h = fh;
        }
        if (w < 1 || h < 1 || w > 8192 || h > 8192) {
            why = "That picture is too large. The limit is 8192 pixels on each side.";
            return false;
        }
        canvas.assign(size_t(w) * h, 0xff000000);
        if (!MakeTexture(dev, w, h, false, tex, view) || !Next()) return false;
        why.clear();
        return true;
    }

    bool Update(double now) override {
        if (due < 0) due = now + delay;
        if (count > 1 && now >= due) {
            Next();
            due = std::max(due + delay, now);  // after a pause, carry on rather than race to catch up
        }
        return true;
    }

private:
    static int Number(IWICMetadataQueryReader* m, const wchar_t* name, int other) {
        PROPVARIANT v;
        PropVariantInit(&v);
        int n = other;
        if (m && SUCCEEDED(m->GetMetadataByName(name, &v)))
            n = v.vt == VT_UI2 ? v.uiVal : v.vt == VT_UI1 ? v.bVal : other;
        PropVariantClear(&v);
        return n;
    }

    void Clear(int x, int y, int fw, int fh) {
        for (int j = std::max(y, 0); j < std::min(y + fh, h); j++)
            for (int i = std::max(x, 0); i < std::min(x + fw, w); i++) canvas[size_t(j) * w + i] = 0xff000000;
    }

    bool Next() {
        if (at == 0)
            canvas.assign(canvas.size(), 0xff000000);
        else if (dispose == 2)
            Clear(px, py, pw, ph);
        else if (dispose == 3 && !kept.empty())
            canvas = kept;
        ComPtr<IWICBitmapFrameDecode> f;
        ComPtr<IWICFormatConverter> to;
        ComPtr<IWICMetadataQueryReader> m;
        UINT fw = 0, fh = 0;
        if (FAILED(dec->GetFrame(at, &f)) || FAILED(f->GetSize(&fw, &fh)) || fw > 8192 || fh > 8192 ||
            FAILED(wic->CreateFormatConverter(&to)) ||
            FAILED(to->Initialize(f.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                  WICBitmapPaletteTypeCustom)))
            return false;
        px = py = dispose = 0;
        delay = .1;
        if (gif && SUCCEEDED(f->GetMetadataQueryReader(&m))) {
            px = Number(m.Get(), L"/imgdesc/Left", 0);
            py = Number(m.Get(), L"/imgdesc/Top", 0);
            dispose = Number(m.Get(), L"/grctlext/Disposal", 0);
            int hundredths = Number(m.Get(), L"/grctlext/Delay", 10);
            delay = hundredths < 2 ? .1 : hundredths / 100.;  // the same rule browsers use
        }
        pw = fw;
        ph = fh;
        if (dispose == 3) kept = canvas;
        std::vector<uint32_t> px32(size_t(fw) * fh);
        if (FAILED(to->CopyPixels(nullptr, fw * 4, UINT(px32.size() * 4), (BYTE*)px32.data()))) return false;
        for (int j = 0; j < ph; j++)
            for (int i = 0; i < pw; i++) {
                auto c = px32[size_t(j) * pw + i];
                int x = px + i, y = py + j;
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                if ((c >> 24) > 127) canvas[size_t(y) * w + x] = c | 0xff000000;
            }
        ctx->UpdateSubresource(tex.Get(), 0, nullptr, canvas.data(), w * 4, 0);
        at = (at + 1) % count;
        return true;
    }

    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> dec;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11Texture2D> tex;
    std::vector<uint32_t> canvas, kept;
    UINT count = 0, at = 0;
    bool gif = false;
    int px = 0, py = 0, pw = 0, ph = 0, dispose = 0;
    double delay = .1, due = -1;
};

/* Videos */

class Listener : public IMFMediaEngineNotify {
public:
    std::atomic<bool> failed = false;

    STDMETHODIMP EventNotify(DWORD e, DWORD_PTR, DWORD) override {
        if (e == MF_MEDIA_ENGINE_EVENT_ERROR) failed = true;
        return S_OK;
    }

    STDMETHODIMP QueryInterface(REFIID id, void** p) override {
        if (id != __uuidof(IMFMediaEngineNotify) && id != __uuidof(IUnknown)) {
            *p = nullptr;
            return E_NOINTERFACE;
        }
        *p = this;
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return ++refs; }

    STDMETHODIMP_(ULONG) Release() override {
        auto n = --refs;
        if (!n) delete this;
        return n;
    }

private:
    virtual ~Listener() = default;
    std::atomic<ULONG> refs = 1;
};

class Video : public Media {
public:
    ~Video() override {
        if (engine) engine->Shutdown();
    }

    bool Open(const std::wstring& file, ID3D11Device* d, std::string& why) {
        dev = d;
        why = "Windows' video player isn't installed.";
        // Loaded by hand, because some editions of Windows don't have it and Nightsweep should still start there
        HMODULE mf = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!mf) return false;
        auto start = (decltype(&MFStartup))(void*)GetProcAddress(mf, "MFStartup");
        auto attrs = (decltype(&MFCreateAttributes))(void*)GetProcAddress(mf, "MFCreateAttributes");
        auto manager = (decltype(&MFCreateDXGIDeviceManager))(void*)GetProcAddress(mf, "MFCreateDXGIDeviceManager");
        ComPtr<IMFMediaEngineClassFactory> make;
        ComPtr<IMFAttributes> a;
        ComPtr<ID3D10Multithread> threads;
        UINT token = 0;
        if (!start || !attrs || !manager || FAILED(start(MF_VERSION, MFSTARTUP_FULL)) ||
            FAILED(CoCreateInstance(CLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&make))) ||
            FAILED(manager(&token, &share)) || FAILED(attrs(&a, 3)))
            return false;
        why = "Your graphics can't play videos this way.";
        if (SUCCEEDED(dev.As(&threads))) threads->SetMultithreadProtected(TRUE);
        listener.Attach(new Listener);
        if (FAILED(share->ResetDevice(dev.Get(), token))) return false;
        a->SetUnknown(MF_MEDIA_ENGINE_CALLBACK, listener.Get());
        a->SetUnknown(MF_MEDIA_ENGINE_DXGI_MANAGER, share.Get());
        a->SetUINT32(MF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT, DXGI_FORMAT_B8G8R8A8_UNORM);
        if (FAILED(make->CreateInstance(0, a.Get(), &engine))) return false;
        engine->SetLoop(TRUE);
        engine->SetMuted(TRUE);
        BSTR url = SysAllocString(file.c_str());
        auto r = engine->SetSource(url);
        SysFreeString(url);
        if (FAILED(r) || FAILED(engine->Play())) return false;
        why.clear();
        return true;
    }

    bool Update(double) override {
        LONGLONG t;
        if (engine->OnVideoStreamTick(&t) != S_OK) return tex != nullptr;
        DWORD vw = 0, vh = 0;
        if (FAILED(engine->GetNativeVideoSize(&vw, &vh)) || !vw || !vh) return tex != nullptr;
        if ((int)vw != w || (int)vh != h) {
            w = vw;
            h = vh;
            if (!MakeTexture(dev.Get(), w, h, true, tex, view)) return false;
        }
        RECT all{0, 0, w, h};
        MFARGB black{0, 0, 0, 255};
        engine->TransferVideoFrame(tex.Get(), nullptr, &all, &black);
        return true;
    }

    void Pause(bool on) override { on ? engine->Pause() : engine->Play(); }

    bool Failed() const override { return listener && listener->failed; }

private:
    ComPtr<ID3D11Device> dev;
    ComPtr<IMFDXGIDeviceManager> share;
    ComPtr<IMFMediaEngine> engine;
    ComPtr<Listener> listener;
    ComPtr<ID3D11Texture2D> tex;
};

std::unique_ptr<Media> OpenMedia(const std::wstring& file, ID3D11Device* dev, ID3D11DeviceContext* ctx,
                                 std::string& why) {
    if (!PathFileExistsW(file.c_str())) {
        why = "That file has been moved or deleted.";
        return nullptr;
    }
    auto* ext = PathFindExtensionW(file.c_str());
    for (auto* e : {L".gif", L".png", L".jpg", L".jpeg", L".bmp", L".webp"})
        if (!_wcsicmp(ext, e)) {
            auto p = std::make_unique<Picture>();
            return p->Open(file, dev, ctx, why) ? std::move(p) : nullptr;
        }
    auto v = std::make_unique<Video>();
    return v->Open(file, dev, why) ? std::move(v) : nullptr;
}
