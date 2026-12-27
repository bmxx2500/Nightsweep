#include "wallpaper.h"
#include "laptop.h"
#include "library.h"
#include "media.h"
#include <sddl.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <memory>

#define KEY L"Software\\Nightsweep\\Wallpaper"
#define RUN L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
static const wchar_t *kMutex = L"Local\\NightsweepWallpaper", *kStop = L"Local\\NightsweepWallpaperStop",
                     *kChanged = L"Local\\NightsweepWallpaperChanged", *kRunName = L"Nightsweep wallpaper";

static void SetText(const wchar_t* key, const wchar_t* name, const std::wstring& v) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, v.c_str(), DWORD(v.size() + 1) * 2);
}

WallSettings LoadWall() {
    WallSettings s;
    s.scene = (int)RegDword(HKEY_CURRENT_USER, KEY, L"Scene").value_or(0);
    s.file = RegText(HKEY_CURRENT_USER, KEY, L"File").value_or(L"");
    s.restOnBattery = RegDword(HKEY_CURRENT_USER, KEY, L"RestOnBattery").value_or(1) != 0;
    auto number = [](const wchar_t* n, int usual, int low, int high) {
        return std::clamp((int)RegDword(HKEY_CURRENT_USER, KEY, n).value_or(usual), low, high);
    };
    s.speed = number(L"Speed", 100, 25, 200);
    s.light = number(L"Light", 100, 25, 100);
    s.change = number(L"Change", 0, 0, 1440);
    s.smooth = number(L"Smooth", 0, 0, 1) != 0;
    s.from = number(L"From", 0, 0, 2);
    s.motion = number(L"Motion", 1, 0, 1) != 0;
    s.effect = number(L"Effect", 0, 0, (int)kEffects.size() - 1);
    s.follow = number(L"Follow", 0, 0, 1) != 0;
    if (s.scene >= (int)kScenes.size() || s.scene < kArt || (s.scene < 0 && s.file.empty())) s.scene = 0;
    return s;
}

void SaveWall(const WallSettings& s) {
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Scene", (DWORD)s.scene);
    SetText(KEY, L"File", s.file);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"RestOnBattery", s.restOnBattery);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Speed", s.speed);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Light", s.light);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Change", s.change);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Smooth", s.smooth);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"From", s.from);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Motion", s.motion);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Effect", s.effect);
    SetRegDword(HKEY_CURRENT_USER, KEY, L"Follow", s.follow);
    DelRegValue(HKEY_CURRENT_USER, KEY, L"Problem");
}

std::string WallProblem() { return U8(RegText(HKEY_CURRENT_USER, KEY, L"Problem").value_or(L"")); }

bool WallRunning() {
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, kMutex);
    if (m) CloseHandle(m);
    return m != nullptr;
}

static bool Signal(const wchar_t* name) {
    HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    bool ok = e && SetEvent(e);
    if (e) CloseHandle(e);
    return ok;
}

static std::wstring Command() {
    std::wstring p(32768, 0);
    p.resize(GetModuleFileNameW(nullptr, p.data(), (DWORD)p.size()));
    return L"\"" + p + L"\" --wallpaper";
}

bool WallStart() {
    if (WallAtLogin()) SetWallAtLogin(true);  // in case Nightsweep has been moved
    if (WallRunning()) {
        // After an update, an older copy may still be running that doesn't know about newer wallpapers
        if (RegText(HKEY_CURRENT_USER, KEY, L"Running").value_or(L"") == Command() + W(kVersion))
            return Signal(kChanged);
        if (!WallStop()) return false;
    }
    auto cmd = Command();
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool WallStop() {
    if (!WallRunning()) return true;
    Signal(kStop);
    for (int i = 0; i < 60 && WallRunning(); i++) Sleep(50);
    return !WallRunning();
}

bool WallAtLogin() { return RegText(HKEY_CURRENT_USER, RUN, kRunName).has_value(); }

bool SetWallAtLogin(bool on) {
    if (!on) return DelRegValue(HKEY_CURRENT_USER, RUN, kRunName);
    SetText(RUN, kRunName, Command());
    return WallAtLogin();
}

bool NextWall(WallSettings& s, const std::vector<std::wstring>& files) {
    if (s.from == kFromScenes) {
        s.scene = s.scene < 0 ? 0 : (s.scene + 1) % (int)kScenes.size();
        return true;
    }
    if (files.empty()) return false;
    auto now =
        std::find_if(files.begin(), files.end(), [&](auto& f) { return s.scene < 0 && Lower(f) == Lower(s.file); });
    auto next = now == files.end() || now + 1 == files.end() ? files.begin() : now + 1;
    if (now == next) return false;
    s.file = *next;
    s.scene = s.from == kFromGames || IsStill(*next) ? kArt : kFile;
    return true;
}

/* Everything below runs in the second copy */

struct Place {
    HWND parent = nullptr, icons = nullptr, back = nullptr;
    bool layered = false;
};

// Finds the spot between the desktop picture and the icons. Where that is depends on the version of Windows.
static Place FindDesktop() {
    Place p;
    HWND prog = FindWindowW(L"Progman", nullptr);
    if (!prog) return p;
    DWORD_PTR r;
    SendMessageTimeoutW(prog, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, &r);  // asks for a separate layer behind the icons
    HWND inside = FindWindowExW(prog, nullptr, L"WorkerW", nullptr);
    if (GetWindowLongPtrW(prog, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) {  // Windows 11 24H2 and later
        p.parent = prog;
        p.icons = FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr);
        p.back = inside;
        p.layered = true;
        return p;
    }
    EnumWindows(
        [](HWND h, LPARAM l) {
            if (!FindWindowExW(h, nullptr, L"SHELLDLL_DefView", nullptr)) return TRUE;
            ((Place*)l)->parent = FindWindowExW(nullptr, h, L"WorkerW", nullptr);
            return FALSE;
        },
        (LPARAM)&p);
    if (!p.parent) p.parent = inside;
    return p;
}

struct Screen {
    RECT area;  // where it is on the whole desktop
    HWND wnd = nullptr;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> target;
    int w = 0, h = 0;
    bool resting = false;
    float mx = 0, my = 0;
};

static std::vector<RECT> Monitors() {
    std::vector<RECT> v;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR, HDC, LPRECT r, LPARAM l) {
            ((std::vector<RECT>*)l)->push_back(*r);
            return TRUE;
        },
        (LPARAM)&v);
    return v;
}

static LRESULT CALLBACK WallProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        ValidateRect(h, nullptr);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

class Wall {
public:
    bool Start() {
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        for (auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
            for (UINT video : {(UINT)D3D11_CREATE_DEVICE_VIDEO_SUPPORT, 0u})
                if (!dev)
                    D3D11CreateDevice(nullptr, type, nullptr, flags | video, nullptr, 0, D3D11_SDK_VERSION, &dev,
                                      nullptr, &ctx);
        if (!dev) return false;
        painter = std::make_unique<Painter>(dev.Get(), ctx.Get());
        WNDCLASSW wc{};
        wc.lpfnWndProc = WallProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"NightsweepWallpaper";
        RegisterClassW(&wc);
        LARGE_INTEGER f, n;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&n);
        tick = 1. / f.QuadPart;
        begin = n.QuadPart;
        Load();
        return true;
    }

    int Pace() const { return settings.smooth ? 16 : 33; }

    // Moves on to the next wallpaper when it's time
    void Change() {
        if (!settings.change || resting || Now() - moved < settings.change * 60.) return;
        moved = Now();
        std::vector<std::wstring> files;
        if (settings.from != kFromScenes)
            for (auto& f : settings.from == kFromGames ? GameArt(SteamFolder()) : Downloads()) files.push_back(f.file);
        for (size_t i = 0; i <= files.size(); i++) {  // skips any that can't be opened
            if (!NextWall(settings, files)) return;
            std::string why;
            auto m = settings.scene < 0 ? OpenMedia(settings.file, dev.Get(), ctx.Get(), why) : nullptr;
            if (settings.scene < 0 && !m) continue;
            media = std::move(m);
            Close();
            return;
        }
    }

    double Now() const {
        LARGE_INTEGER n;
        QueryPerformanceCounter(&n);
        return (n.QuadPart - begin) * tick;
    }

    void Load() {
        settings = LoadWall();
        painter->light = settings.light / 100.f;
        painter->follow = settings.follow;
        moved = Now();
        media.reset();
        if (settings.scene >= 0) return;
        std::string why;
        media = OpenMedia(settings.file, dev.Get(), ctx.Get(), why);
        if (!media)
            Fail(why);
        else if (resting)
            media->Pause(true);
    }

    void Fail(const std::string& why) {  // show a built-in scene rather than nothing
        SetText(KEY, L"Problem", W(why));
        media.reset();
        settings.scene = 0;
    }

    void Close() {
        for (auto& s : screens) {
            s.target.Reset();
            s.swap.Reset();
            if (IsWindow(s.wnd)) DestroyWindow(s.wnd);
        }
        screens.clear();
    }

    // Lets Windows paint its own picture again
    void Leave() {
        Close();
        if (IsWindow(place.parent))
            RedrawWindow(place.parent, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        SetText(KEY, L"State", L"");
    }

    void Fit() {
        auto now = Monitors();
        bool same = IsWindow(place.parent) && now.size() == screens.size();
        for (size_t i = 0; same && i < now.size(); i++)
            same = EqualRect(&now[i], &screens[i].area) && IsWindow(screens[i].wnd);
        if (same) return;
        Close();
        place = FindDesktop();
        if (!place.parent) return;
        for (auto& r : now) {
            Screen s;
            s.area = r;
            POINT at{r.left, r.top};
            ScreenToClient(place.parent, &at);
            int w = r.right - r.left, h = r.bottom - r.top;
            s.wnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (place.layered ? WS_EX_LAYERED : 0),
                                    L"NightsweepWallpaper", L"", WS_CHILD, at.x, at.y, w, h, place.parent, nullptr,
                                    GetModuleHandleW(nullptr), nullptr);
            if (!s.wnd) continue;
            if (place.layered) {
                SetLayeredWindowAttributes(s.wnd, 0, 255, LWA_ALPHA);
                SetWindowPos(s.wnd, place.icons, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                if (place.back)
                    SetWindowPos(place.back, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            ComPtr<IDXGIDevice> d;
            ComPtr<IDXGIAdapter> a;
            ComPtr<IDXGIFactory> f;
            dev.As(&d);
            d->GetAdapter(&a);
            a->GetParent(IID_PPV_ARGS(&f));
            float scale = settings.scene >= 0 ? kScenes[settings.scene].scale : 1;
            s.w = std::max(1, int(w * scale));
            s.h = std::max(1, int(h * scale));
            DXGI_SWAP_CHAIN_DESC sd{};
            sd.BufferCount = 1;
            sd.BufferDesc.Width = s.w;
            sd.BufferDesc.Height = s.h;
            sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            sd.OutputWindow = s.wnd;
            sd.SampleDesc.Count = 1;
            sd.Windowed = TRUE;
            sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;  // this kind stretches a smaller picture to fit
            if (FAILED(f->CreateSwapChain(dev.Get(), &sd, &s.swap))) {
                DestroyWindow(s.wnd);
                continue;
            }
            f->MakeWindowAssociation(s.wnd, DXGI_MWA_NO_WINDOW_CHANGES);
            ComPtr<ID3D11Texture2D> b;
            s.swap->GetBuffer(0, IID_PPV_ARGS(&b));
            dev->CreateRenderTargetView(b.Get(), nullptr, &s.target);
            screens.push_back(s);
        }
        Paint(true);
        for (auto& s : screens) ShowWindow(s.wnd, SW_SHOWNOACTIVATE);
        SetText(KEY, L"State", screens.empty() ? L"failed" : place.layered ? L"new desktop" : L"classic desktop");
    }

    // Nobody can see it behind a full-screen game or a maximised window, so don't spend power on it
    void CheckRest() {
        QUERY_USER_NOTIFICATION_STATE q = QUNS_ACCEPTS_NOTIFICATIONS;
        SHQueryUserNotificationState(&q);
        bool all = q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE ||
                   q == QUNS_NOT_PRESENT || (settings.restOnBattery && OnBattery());
        HWND front = GetForegroundWindow();
        MONITORINFO m{sizeof m};
        bool zoomed = front && IsZoomed(front) && !IsIconic(front) &&
                      GetMonitorInfoW(MonitorFromWindow(front, MONITOR_DEFAULTTONEAREST), &m);
        bool any = false;
        for (auto& s : screens) {
            s.resting = all || (zoomed && EqualRect(&m.rcMonitor, &s.area));
            any |= !s.resting;
        }
        if (media && any == resting) media->Pause(!any);
        resting = !any;
    }

    void Paint(bool even_resting = false) {
        if (media && media->Failed()) {
            Fail("Windows can't play that video. MP4 files with H.264 video work best.");
            Close();  // so the next check makes screens of the right size
            return;
        }
        double t = Now();
        float ease = float(1 - std::exp(-std::min(t - painted, .1) * 5));  // glides rather than jumps
        moving += std::min(t - painted, .1) * settings.speed / 100.;  // so a change of speed or a pause never jumps
        painted = t;
        bool ready = media && media->Update(t);
        POINT mouse{};
        if (settings.follow) GetCursorPos(&mouse);
        for (auto& s : screens) {
            if (s.resting && !even_resting) continue;
            if (settings.follow) {
                auto toward = [&](float& at, LONG now, LONG low, LONG high) {
                    at += (std::clamp(float(now - low) / std::max(high - low, 1L), 0.f, 1.f) * 2 - 1 - at) * ease;
                };
                toward(s.mx, mouse.x, s.area.left, s.area.right);
                toward(s.my, mouse.y, s.area.top, s.area.bottom);
                painter->mouseX = s.mx;
                painter->mouseY = s.my;
            }
            bool ok = !media   ? painter->DrawScene(settings.scene, moving, s.target.Get(), s.w, s.h)
                      : !ready ? false
                      : settings.scene == kArt && settings.motion
                          ? painter->DrawArt(media->view.Get(), media->w, media->h, moving, s.target.Get(), s.w, s.h)
                          : painter->DrawPicture(media->view.Get(), media->w, media->h, s.target.Get(), s.w, s.h);
            if (!ok) {
                const float dark[4] = {.043f, .035f, .063f, 1};
                ctx->ClearRenderTargetView(s.target.Get(), dark);
            }
            if (settings.effect) painter->DrawEffect(settings.effect, moving, s.target.Get(), s.w, s.h);
            s.swap->Present(0, 0);
        }
        auto lost = dev->GetDeviceRemovedReason();
        if (lost != S_OK) broken = true;
    }

    bool resting = false, broken = false;

private:
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    std::unique_ptr<Painter> painter;
    std::unique_ptr<Media> media;
    WallSettings settings;
    std::vector<Screen> screens;
    Place place;
    double tick = 0, moving = 20, painted = 0, moved = 0;
    LONGLONG begin = 0;
};

int WallpaperMain(bool neverRest) {
    // Lets an ordinary Nightsweep control one that was started as administrator, but nobody else's account
    SECURITY_ATTRIBUTES sa{sizeof sa};
    ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;OW)(A;;GA;;;IU)S:(ML;;NW;;;ME)", SDDL_REVISION_1,
                                                         &sa.lpSecurityDescriptor, nullptr);
    HANDLE one = CreateMutexW(&sa, FALSE, kMutex);
    if (!one || GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    HANDLE wait[] = {CreateEventW(&sa, TRUE, FALSE, kStop), CreateEventW(&sa, FALSE, FALSE, kChanged),
                     CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)};
    if (!wait[2]) wait[2] = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    LocalFree(sa.lpSecurityDescriptor);
    ResetEvent(wait[0]);  // in case it was left over from last time
    SetText(KEY, L"Running", Command() + W(kVersion));
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    for (bool again = true; again;) {
        again = false;
        Wall wall;
        if (!wall.Start()) break;
        auto beat = [&](int ms) {
            LARGE_INTEGER soon{};
            soon.QuadPart = -10'000ll * ms;
            SetWaitableTimer(wait[2], &soon, ms, nullptr, nullptr, FALSE);
        };
        int pace = 33;
        beat(pace);
        ULONGLONG checked = 0;
        for (;;) {
            DWORD r = MsgWaitForMultipleObjects(3, wait, FALSE, INFINITE, QS_ALLINPUT);
            if (r == WAIT_OBJECT_0 || r == WAIT_FAILED) break;
            if (r == WAIT_OBJECT_0 + 1) {
                wall.Load();
                wall.Close();
                checked = 0;
            }
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            if (r == WAIT_OBJECT_0 + 3) continue;
            if (GetTickCount64() - checked > 500) {
                wall.Fit();
                if (!neverRest) wall.CheckRest();
                wall.Change();
                checked = GetTickCount64();
                if (int want = wall.resting ? 600 : wall.Pace(); want != pace) beat(pace = want);
            }
            if (!wall.resting) wall.Paint();
            if (wall.broken) {  // the graphics driver restarted
                Sleep(1000);
                again = true;
                break;
            }
        }
        wall.Leave();
    }
    CoUninitialize();
    for (auto h : wait) CloseHandle(h);
    CloseHandle(one);
    return 0;
}
