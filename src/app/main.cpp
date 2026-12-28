#include "discord.h"
#include "pages.h"
#include "wallpaper.h"
#include "widgets.h"
#include <d3d11.h>
#include <dwmapi.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <shellapi.h>
#include <wincodec.h>
#include <windowsx.h>

static ID3D11Device* dev;
static ID3D11DeviceContext* ctx;
static IDXGISwapChain* swap;
static ID3D11RenderTargetView* rtv;
static int frames = 5;
static bool restyle;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

ID3D11Device* Graphics() { return dev; }

ID3D11DeviceContext* GraphicsContext() { return ctx; }

static void Target() {
    ID3D11Texture2D* b = nullptr;
    if (SUCCEEDED(swap->GetBuffer(0, IID_PPV_ARGS(&b)))) {
        dev->CreateRenderTargetView(b, nullptr, &rtv);
        b->Release();
    }
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m != WM_TIMER) frames = 5;  // something happened: draw a few frames
    if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    switch (m) {
        case WM_NCCALCSIZE:
            if (w) {
                if (IsZoomed(h)) {
                    auto& r = ((NCCALCSIZE_PARAMS*)l)->rgrc[0];
                    MONITORINFO i{sizeof i};
                    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &i);
                    r = i.rcWork;
                }
                return 0;
            }
            break;
        case WM_NCHITTEST: {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &p);
            RECT r;
            GetClientRect(h, &r);
            int b = int(6 * ui::S);
            if (!IsZoomed(h)) {
                bool L = p.x < b, R = p.x >= r.right - b, T = p.y < b, B = p.y >= r.bottom - b;
                if (T) return L ? HTTOPLEFT : R ? HTTOPRIGHT : HTTOP;
                if (B) return L ? HTBOTTOMLEFT : R ? HTBOTTOMRIGHT : HTBOTTOM;
                if (L) return HTLEFT;
                if (R) return HTRIGHT;
            }
            return WindowButtonsHit(p) ? HTCAPTION : HTCLIENT;
        }
        case WM_GETMINMAXINFO:
            ((MINMAXINFO*)l)->ptMinTrackSize = {LONG(960 * ui::S), LONG(690 * ui::S)};
            return 0;
        case WM_SIZE:
            if (dev && w != SIZE_MINIMIZED) {
                if (rtv) {
                    rtv->Release();
                    rtv = nullptr;
                }
                swap->ResizeBuffers(0, LOWORD(l), HIWORD(l), DXGI_FORMAT_UNKNOWN, 0);
                Target();
            }
            return 0;
        case WM_DPICHANGED: {
            ui::S = HIWORD(w) / 96.f;
            restyle = true;
            auto* r = (RECT*)l;
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
#ifdef NIGHTSWEEP_SHOTS
static void SavePng(const wchar_t* path) {
    ID3D11Texture2D *b, *c;
    swap->GetBuffer(0, IID_PPV_ARGS(&b));
    D3D11_TEXTURE2D_DESC d;
    b->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    dev->CreateTexture2D(&d, nullptr, &c);
    ctx->CopyResource(c, b);
    D3D11_MAPPED_SUBRESOURCE m;
    ctx->Map(c, 0, D3D11_MAP_READ, 0, &m);
    IWICImagingFactory* f;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    IWICBitmap* bm;
    f->CreateBitmapFromMemory(d.Width, d.Height, GUID_WICPixelFormat32bppRGB, m.RowPitch, m.RowPitch * d.Height,
                              (BYTE*)m.pData, &bm);
    IWICStream* s;
    f->CreateStream(&s);
    s->InitializeFromFilename(path, GENERIC_WRITE);
    IWICBitmapEncoder* e;
    f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e);
    e->Initialize(s, WICBitmapEncoderNoCache);
    IWICBitmapFrameEncode* fr;
    e->CreateNewFrame(&fr, nullptr);
    fr->Initialize(nullptr);
    fr->SetSize(d.Width, d.Height);
    auto pf = GUID_WICPixelFormat24bppBGR;
    fr->SetPixelFormat(&pf);
    fr->WriteSource(bm, nullptr);
    fr->Commit();
    e->Commit();
    ctx->Unmap(c, 0);
}
#endif
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int show) {
#ifdef NIGHTSWEEP_SHOTS
    if (wcsstr(args, L"--wallpaper-always")) return WallpaperMain(true);  // for testing behind other windows
#endif
    if (wcsstr(args, L"--wallpaper")) return WallpaperMain();  // the copy that draws on the desktop
    if (wcsstr(args, L"--discord")) return DiscordMain();      // the copy that keeps a Discord status showing
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSEXW wc{sizeof wc,
                   CS_CLASSDC,
                   Proc,
                   0,
                   0,
                   inst,
                   LoadIconW(inst, MAKEINTRESOURCEW(1)),
                   LoadCursorW(nullptr, IDC_ARROW),
                   CreateSolidBrush(RGB(11, 9, 16)),
                   nullptr,
                   L"Nightsweep",
                   nullptr};
    RegisterClassExW(&wc);
    ui::S = GetDpiForSystem() / 96.f;
    int W = int(1180 * ui::S), H = int(780 * ui::S);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    W = std::min(W, int(wa.right - wa.left));
    H = std::min(H, int(wa.bottom - wa.top));
    HWND h = CreateWindowW(L"Nightsweep", L"Nightsweep", WS_OVERLAPPEDWINDOW, wa.left + (wa.right - wa.left - W) / 2,
                           wa.top + (wa.bottom - wa.top - H) / 2, W, H, nullptr, nullptr, inst, nullptr);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(h, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    DWORD round = 2;
    DwmSetWindowAttribute(h, 33, &round, sizeof round);
    MARGINS mg{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(h, &mg);
    SetWindowPos(h, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOACTIVATE);  // apply our own title bar from the start
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = h;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
#ifdef NIGHTSWEEP_SHOTS
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
#endif
    HRESULT hr = E_FAIL;
    for (auto t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        D3D_FEATURE_LEVEL fl;
        const D3D_FEATURE_LEVEL want[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
        hr = D3D11CreateDeviceAndSwapChain(nullptr, t, nullptr, 0, want, 2, D3D11_SDK_VERSION, &sd, &swap, &dev, &fl,
                                           &ctx);
        if (SUCCEEDED(hr)) break;
    }
    if (FAILED(hr)) {
        MessageBoxW(nullptr, L"Nightsweep needs DirectX 11, and it couldn't start on this PC.", L"Nightsweep",
                    MB_ICONERROR);
        return 1;
    }
    Target();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ui::Theme();
    ui::LoadFonts();
    ImGui_ImplWin32_Init(h);
    ImGui_ImplDX11_Init(dev, ctx);
    App app;
    app.Init(h);
    SetTimer(h, 1, 1000, nullptr);
#ifdef NIGHTSWEEP_SHOTS
    int argc;
    auto** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring out;
    std::vector<ImVec2> clicks;
    int settle = 0;
    for (int i = 1; i + 1 < argc; i++) {
        std::wstring a = argv[i];
        if (a == L"--out") out = argv[i + 1];
        if (a == L"--page") app.page = _wtoi(argv[i + 1]);
        if (a == L"--width")
            SetWindowPos(h, nullptr, 0, 0, _wtoi(argv[i + 1]), int(690 * ui::S),
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (a == L"--delete") {
            std::vector<std::wstring> v;
            std::wstring all = argv[i + 1];
            for (size_t at = 0, e; at < all.size(); at = e + 1) {
                e = std::min(all.find(L'|', at), all.size());
                v.push_back(all.substr(at, e - at));
            }
            AskDelete(app, v);
        }
        if (a == L"--rig") {  // processor|graphics card
            auto v = U8(argv[i + 1]);
            auto cut = v.find('|');
            if (auto* c = FindCpu(v.substr(0, cut))) app.rigCpu = int(c - kCpus.data());
            if (auto* g = FindGpu(v.substr(cut + 1))) app.rigGpu = int(g - kGpus.data());
        }
        if (a == L"--remove") {  // ticks the suggested apps and shows the question, without answering it
            app.builtIn = FindBuiltIn({});
            for (auto& f : app.builtIn) f.picked = f.app->suggested;
            app.removed = {&kBuiltIn[3], &kBuiltIn[10]};
            app.edge = HasEdge();
            app.otherBrowser = OtherBrowser();
            app.programs = Programs();
            for (auto& p : app.programs)
                if (IsBloat(p) != Bloat::No) app.bundled.push_back(p);
            if (argv[i + 1][0] == L'2' && !app.bundled.empty()) AskUninstall(app, app.bundled[0]);
            app.debloatDone = true;
            if (argv[i + 1][0] == L'1') AskRemove(app);
            if (argv[i + 1][0] == L'3') AskRemoveEdge(app);
        }
        if (a == L"--usb") {  // made-up drives
            UsbDrive u{L"E:\\", "Holiday photos", "exFAT", "SanDisk Ultra", 123ull << 30, 41ull << 30, 123ull << 30};
            u.media = UsbKind::Flash;
            u.volume = L"pretend 1";
            UsbDrive v{L"F:\\", "Game library", "NTFS", "WD Elements", 1862ull << 30, 640ull << 30, 1862ull << 30};
            v.media = UsbKind::HardDisk;
            v.volume = L"pretend 2";
            app.usb.drives = {u, v};
            app.usb.done = app.usb.pretend = true;
            app.usb.health[u.volume] = {UsbHealth::Good,
                                        "No problems found.",
                                        {{"Windows' own check", "Healthy"},
                                         {"File system", "Fine"},
                                         {"Speed with mixed files", "142 MB/s"},
                                         {"Read test", "80 files read without a problem"}},
                                        NowTicks()};
            app.usb.links[u.volume] = {UsbLink::Usb2, true, true};
            app.usb.fast[u.volume] = false;
            app.usb.speeds[u.volume] = {38, 24, ""};
            app.usb.junk[u.volume].binFiles = 12;
            app.usb.junk[u.volume].binSize = 340 << 20;
            app.usb.junk[u.volume].files = {{L"E:\\Thumbs.db", 2 << 20}};
            app.usb.junk[u.volume].size = 2 << 20;
        }
        if (a == L"--gamemode") app.gameMode = argv[i + 1][0] == L'1';  // only how it looks
        if (a == L"--desktop") app.rig.laptop = false;
        if (a == L"--log") app.history = History(argv[i + 1]);
        if (a == L"--tab") app.tab = _wtoi(argv[i + 1]);
        if (a == L"--scan" && argv[i + 1][0] == L'1') app.ScanAll();
        if (a == L"--click") {
            float x, y;
            swscanf_s(argv[i + 1], L"%f,%f", &x, &y);
            clicks.push_back({x, y});
        }
    }
    if (out.empty())
#endif
        ShowWindow(h, show);
    for (bool run = true; run;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_TIMER) {
                std::lock_guard l(app.m);
                app.Sample();
                frames = std::max(frames, 1);
            }
            TranslateMessage(&m);
            DispatchMessageW(&m);
            if (m.message == WM_QUIT) run = false;
        }
        if (!run) break;
        // An optimiser shouldn't waste power: when nothing is moving, sleep until something happens.
        if (frames <= 0 && !ui::animating) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, INFINITE, QS_ALLINPUT);
            continue;
        }
        if (IsIconic(h)) {
            frames = 0;
            ui::animating = false;
            MsgWaitForMultipleObjects(0, nullptr, FALSE, INFINITE, QS_ALLINPUT);
            continue;
        }
        if (frames > 0) frames--;
        if (restyle) {
            ui::Theme();
            restyle = false;
        }
        ui::animating = false;
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
#ifdef NIGHTSWEEP_SHOTS
        if (!out.empty()) {
            ui::animating = true;
            if (!app.busy) settle++;
            size_t c = settle / 20;
            int k = settle % 20;
            if (c >= 1 && c <= clicks.size()) {
                auto& to = clicks[c - 1];
                bool wheel = to.x < 0;  // -1,20 scrolls down 20 steps
                io.AddMousePosEvent((wheel ? 240 : to.x) * ui::S, (wheel ? 300 : to.y) * ui::S);
                if (k == 5 && wheel) io.AddMouseWheelEvent(0, -to.y);
                if (k == 5 && !wheel) io.AddMouseButtonEvent(0, true);
                if (k == 8 && !wheel) io.AddMouseButtonEvent(0, false);
            }
        }
#endif
        ImGui::NewFrame();
        app.Draw();
        ImGui::Render();
        const float bg[4] = {.043f, .035f, .063f, 1};
        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->ClearRenderTargetView(rtv, bg);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
#ifdef NIGHTSWEEP_SHOTS
        if (!out.empty()) {
            ui::animating = true;
            if (settle > 45 + 20 * (int)clicks.size()) {
                SavePng(out.c_str());
                break;
            }
        }
#endif
        if (swap->Present(1, 0) == DXGI_STATUS_OCCLUDED) Sleep(50);
    }
    app.job.request_stop();
    if (app.job.joinable()) app.job.join();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    return 0;
}
