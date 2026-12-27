// Extras: animated wallpaper, Windows tweaks and timers.
#include "../pages.h"
#include "painter.h"
#include "wallpaper.h"

#include <shlwapi.h>

#include <algorithm>
#include <cmath>

using namespace ui;

/* Small live pictures of each scene. Only the one under the mouse moves, to save power. */

struct Thumb {
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    double shown = -1;
};

static constexpr int kThumbW = 480, kThumbH = 270;

static ImTextureID Preview(int i, bool moving) {
    static std::unique_ptr<Painter> painter;
    static std::vector<Thumb> all(kScenes.size());
    static int madeOn = -1;
    static double clock = 0;
    auto& t = all[i];
    if (!painter) painter = std::make_unique<Painter>(Graphics(), GraphicsContext());
    if (!t.view) {
        if (madeOn == ImGui::GetFrameCount()) {  // one a frame, so opening the page doesn't stutter
            animating = true;
            return 0;
        }
        madeOn = ImGui::GetFrameCount();
        D3D11_TEXTURE2D_DESC d{};
        d.Width = kThumbW;
        d.Height = kThumbH;
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(Graphics()->CreateTexture2D(&d, nullptr, &tex))) return 0;
        Graphics()->CreateRenderTargetView(tex.Get(), nullptr, &t.target);
        Graphics()->CreateShaderResourceView(tex.Get(), nullptr, &t.view);
    }
    if (moving) {
        clock += std::min(ImGui::GetIO().DeltaTime, .1f);
        animating = true;
    }
    double want = 20 + (moving ? clock : 0);
    if (t.shown < 0 || (moving && want != t.shown)) {
        painter->DrawScene(i, want, t.target.Get(), kThumbW, kThumbH);
        t.shown = want;
    }
    return (ImTextureID)(intptr_t)t.view.Get();
}

// A picture with a name under it. True when clicked.
static bool SceneCard(const char* name, const std::string& about, int scene, bool chosen, float w) {
    float h = w * 9 / 16;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool hit = ImGui::InvisibleButton(name, {w, h + 54 * S}, ImGuiButtonFlags_EnableNav);
    bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    float k = Ease(ImGui::GetItemID(), over ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h + 54 * S}, Mix(kPanel, kUp, k), 10 * S);
    if (scene >= 0) {
        if (auto tex = Preview(scene, over))
            d->AddImageRounded(tex, p, {p.x + w, p.y + h}, {0, 0}, {1, 1}, IM_COL32_WHITE, 10 * S,
                               ImDrawFlags_RoundCornersTop);
    } else {
        d->AddRectFilled(p, {p.x + w, p.y + h}, Hex(0x1D1433), 10 * S, ImDrawFlags_RoundCornersTop);
        d->AddText(icon, 34 * S, {p.x + w / 2 - 17 * S, p.y + h / 2 - 17 * S}, kLilac, "\xEE\xA2\xB2");
    }
    d->AddText(bold, 16 * S, {p.x + 12 * S, p.y + h + 7 * S}, kText, name);
    ImGui::PushFont(body, 14);
    d->AddText(body, 14 * S, {p.x + 12 * S, p.y + h + 28 * S}, kMuted, Fit(about, w - 24 * S).c_str());
    ImGui::PopFont();
    d->AddRect(p, {p.x + w, p.y + h + 54 * S}, chosen ? kVioletHi : Mix(kLine, kViolet, k), 10 * S, 0,
               (chosen ? 2.5f : 1.f) * S);
    if (chosen) {
        ImVec2 c(p.x + w - 20 * S, p.y + 20 * S);
        d->AddCircleFilled(c, 12 * S, kViolet, 24);
        d->AddText(icon, 13 * S, {c.x - 6.5f * S, c.y - 6.5f * S}, kText, "\xEE\x9C\xBE");
    }
    if (over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

// Name and explanation on the left, and room for a control on the right
static void Row(const char* name, const char* about, float width, const std::function<void()>& control) {
    float y = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S));
    Text(name, kText, bold);
    Text(Fit(about, ImGui::GetContentRegionAvail().x - width - 20 * S).c_str(), kMuted, nullptr, 15);
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    ImGui::SameLine();
    Right(width);
    ImGui::SetCursorPosY(y + 6 * S);
    control();
    ImGui::SetCursorPosY(y + 42 * S);
    ImGui::Dummy({0, 0});
}

static void Wallpaper(App& a) {
    static WallSettings set = LoadWall();
    static bool running = false, login = false;
    static std::string problem;
    static double next = 0, starting = 0;
    if (ImGui::GetTime() > next) {
        running = WallRunning() || ImGui::GetTime() < starting;
        login = WallAtLogin();
        problem = WallProblem();
        next = ImGui::GetTime() + .5;
    }
    auto start = [&] {
        SaveWall(set);
        problem.clear();
        if (WallStart()) {
            running = true;
            starting = ImGui::GetTime() + 4;
        } else
            a.Say("The wallpaper couldn't start.", true);
    };
    BeginCard("wallswitch");
    Row("Animated wallpaper",
        running ? "It carries on if you close Nightsweep." : "Pick a scene below, or use your own video or GIF.",
        46 * S, [&] {
            if (Toggle("wall", running)) {
                if (!running) {
                    start();
                    a.Log({0, "Turned on", "Animated wallpaper"});
                } else {
                    starting = 0;
                    running = !WallStop();
                    a.Log({0, "Turned off", "Animated wallpaper"});
                    a.Say(running ? "The wallpaper didn't stop. Try again." : "Your usual wallpaper is back.", running);
                }
            }
        });
    if (!problem.empty() && running) Wrapped((problem + " Showing a built-in scene instead.").c_str(), kAmber);
    EndCard();

    float gap = 14 * S, all = ImGui::GetContentRegionAvail().x;
    int across = all > 700 * S ? 3 : 2;
    float w = std::floor((all - gap * (across - 1)) / across);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    int n = 0;
    for (int i = 0; i < (int)kScenes.size(); i++) {
        if (n++ % across) ImGui::SameLine();
        if (SceneCard(kScenes[i].name, kScenes[i].about, i, set.scene == i, w)) {
            set.scene = i;
            start();
        }
    }
    if (n++ % across) ImGui::SameLine();
    auto file =
        set.file.empty() ? std::string("Choose a video, GIF or picture") : U8(PathFindFileNameW(set.file.c_str()));
    if (SceneCard("Your own", file, -1, set.scene < 0, w)) {
        auto v = PickFiles(a.wnd, Pick::Wallpaper);
        if (!v.empty()) {
            set.file = v[0];
            set.scene = -1;
            start();
        }
    }
    ImGui::PopStyleVar();

    BeginCard("walloptions");
    if (a.rig.laptop) {
        Row("Rest on battery", "Stops moving while your laptop is unplugged.", 46 * S, [&] {
            if (Toggle("rest", set.restOnBattery)) {
                set.restOnBattery = !set.restOnBattery;
                SaveWall(set);
                if (running) WallStart();
            }
        });
        ImGui::Separator();
    }
    Row("Start with Windows", "Brings your animated wallpaper back when you sign in.", 46 * S, [&] {
        if (Toggle("login", login)) {
            if (!SetWallAtLogin(!login)) a.Say("Windows didn't allow that change.", true);
            next = 0;
        }
    });
    ImGui::Separator();
    Wrapped("It pauses by itself behind full-screen games and maximised windows, so it doesn't slow your games down.");
    EndCard();
}

static void Look(App& a) {
    static int changed = 0;
    static double next = 0;
    if (ImGui::GetTime() > next) {
        changed = Changed(a.misc);
        next = ImGui::GetTime() + .5;
    }
    ImGui::BeginDisabled(!changed);
    if (Button("Put my settings back", false)) {
        bool ok = PutBack(a.misc);
        next = 0;
        a.Log({0, "Put back", "Windows tweaks"});
        a.Say(ok ? "Your settings are back to how they were." : "Some settings couldn't be put back.", !ok);
    }
    ImGui::EndDisabled();
    TweakRows(a, a.misc);
}

static void Timers(App& a) {
    static const int kMinutes[] = {15, 30, 60, 120, 180};
    static const char* const kNames[] = {"15 min", "30 min", "1 hour", "2 hours", "3 hours"};
    BeginCard("off");
    Text("Turn off my PC", kText, head, 22);
    if (int left = ShutdownSecondsLeft()) {
        char t[64];
        snprintf(t, sizeof t, "%d:%02d:%02d", left / 3600, left / 60 % 60, left % 60);
        Text(t, kLilac, head, 40);
        Wrapped("Windows is counting down, even if you close Nightsweep. Save your work before it reaches zero.");
        if (Button("Cancel the timer")) {
            bool ok = StopShutdown();
            if (ok) a.Log({0, "Cancelled", "Turn-off timer"});
            a.Say(ok ? "Timer cancelled. Your PC will stay on." : "Windows couldn't cancel the timer.", !ok);
        }
    } else {
        Wrapped("Handy for downloads or falling asleep to a film. You can cancel it at any time.");
        for (int i = 0; i < 5; i++) {
            if (i) ImGui::SameLine();
            if (Button(kNames[i], false, 96 * S)) {
                bool ok = ShutdownIn(kMinutes[i]);
                if (ok) a.Log({0, "Set", std::string("Turn-off timer, ") + kNames[i]});
                a.Say(ok ? std::string("Your PC will turn off in ") + kNames[i] + "."
                         : "Windows couldn't set the timer. A shutdown may already be planned.",
                      !ok);
            }
        }
    }
    EndCard();
    BeginCard("more");
    Row("Keep my PC awake", "Stops the screen turning off and the PC going to sleep, while Nightsweep is open.", 46 * S,
        [&] {
            if (Toggle("awake", a.stayAwake)) a.stayAwake = !a.stayAwake;
        });
    if (a.rig.laptop) {
        ImGui::Separator();
        Row("Battery health report", "Windows' own report. Compare full charge capacity with design capacity.", 110 * S,
            [&] {
                ImGui::BeginDisabled(a.busy);
                if (Button("Create", false, 110 * S))
                    a.Start("Checking the battery", [&a](std::stop_token st) {
                        bool ok = BatteryReport(st);
                        std::lock_guard l(a.m);
                        a.Say(ok ? "The report is open in your browser." : "Windows couldn't make the report.", !ok);
                    });
                ImGui::EndDisabled();
            });
    }
    EndCard();
}

void Misc(App& a) {
    Heading("Misc", "Extras to make your PC feel like yours.");
    static const char* const tabs[] = {"Wallpaper", "Windows tweaks", "Timers"};
    Tabs(tabs, 3, &a.tab);
    if (a.tab == 1)
        Look(a);
    else if (a.tab == 2)
        Timers(a);
    else
        Wallpaper(a);
}
