// Extras: animated wallpaper, Windows tweaks and timers.
#include "../pages.h"
#include "misc_parts.h"
#include "library.h"
#include "media.h"
#include "online.h"
#include "painter.h"
#include "tools.h"
#include "trailers.h"
#include "wallpaper.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>
#include <cmath>
#include <future>
#include <map>
#include <random>

using namespace ui;

/* Small live pictures of each wallpaper. Only the one under the mouse moves, to save power. */

struct Thumb {
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    std::unique_ptr<Media> media;
    bool failed = false;
    double shown = -1;
    int used = 0;
};

static constexpr int kThumbW = 480, kThumbH = 270;

// "scene" is one of the built-in ones, or kArt or kFile with a picture to show
static ImTextureID Preview(int scene, const std::wstring& file, bool moving) {
    static std::unique_ptr<Painter> painter;
    static std::map<std::pair<int, std::wstring>, Thumb> all;
    static int madeOn = -1;
    static double clock = 0;
    auto& t = all[{scene, file}];
    t.used = ImGui::GetFrameCount();
    if (t.failed) return 0;
    if (!painter) painter = std::make_unique<Painter>(Graphics(), GraphicsContext());
    if (!t.view) {
        if (madeOn == ImGui::GetFrameCount()) {  // one a frame, so opening the page doesn't stutter
            animating = true;
            return 0;
        }
        madeOn = ImGui::GetFrameCount();
        if (all.size() > 60)  // forget pictures scrolled out of sight, so browsing doesn't fill the memory
            std::erase_if(all, [](auto& x) { return x.second.used < ImGui::GetFrameCount() - 2; });
        std::string why;
        if (scene < 0) t.media = OpenMedia(file, Graphics(), GraphicsContext(), why);
        D3D11_TEXTURE2D_DESC d{};
        d.Width = kThumbW;
        d.Height = kThumbH;
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> tex;
        t.failed = (scene < 0 && !t.media) || FAILED(Graphics()->CreateTexture2D(&d, nullptr, &tex));
        if (t.failed) return 0;
        Graphics()->CreateRenderTargetView(tex.Get(), nullptr, &t.target);
        Graphics()->CreateShaderResourceView(tex.Get(), nullptr, &t.view);
    }
    if (moving) {
        clock += std::min(ImGui::GetIO().DeltaTime, .1f);
        animating = true;
    }
    double want = 20 + (moving ? clock : 0);
    if (t.shown < 0 || (moving && want != t.shown)) {
        std::string why;
        if (scene < 0 && !t.media) t.media = OpenMedia(file, Graphics(), GraphicsContext(), why);
        auto* m = t.media.get();
        if (scene < 0 && !m) return (ImTextureID)(intptr_t)t.view.Get();  // it has been deleted since
        if (m && !m->Update(want)) {  // a video takes a moment to show its first picture
            if ((t.failed = m->Failed())) return 0;
            animating = true;
            return t.shown < 0 ? 0 : (ImTextureID)(intptr_t)t.view.Get();
        }
        if (!m)
            painter->DrawScene(scene, want, t.target.Get(), kThumbW, kThumbH);
        else if (scene == kArt)
            painter->DrawArt(m->view.Get(), m->w, m->h, want, t.target.Get(), kThumbW, kThumbH);
        else
            painter->DrawPicture(m->view.Get(), m->w, m->h, t.target.Get(), kThumbW, kThumbH);
        t.shown = want;
        if (m && m->w > 1000 && !moving) t.media.reset();  // full-size pictures take a lot of memory
    }
    return (ImTextureID)(intptr_t)t.view.Get();
}

// A picture with a name under it. True when clicked.
static bool WallCard(const char* id, const std::string& name, const std::string& about, int scene, std::wstring picture,
                     bool chosen, float w, const std::function<std::wstring()>& fetch = {}) {
    float h = w * 9 / 16;
    ImVec2 p = ImGui::GetCursorScreenPos(), end(p.x + w, p.y + h + 54 * S);
    bool hit = ImGui::InvisibleButton(id, {w, h + 54 * S}, ImGuiButtonFlags_EnableNav);
    if (!ImGui::IsRectVisible(p, end)) return hit;  // don't draw or load what can't be seen
    if (fetch) picture = fetch();
    bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    float k = Ease(ImGui::GetItemID(), over ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, end, Mix(kPanel, kUp, k), 10 * S);
    auto tex = scene >= 0 || !picture.empty() ? Preview(scene, picture, over) : ImTextureID(0);
    if (tex)
        d->AddImageRounded(tex, p, {p.x + w, p.y + h}, {0, 0}, {1, 1}, IM_COL32_WHITE, 10 * S,
                           ImDrawFlags_RoundCornersTop);
    else {
        d->AddRectFilled(p, {p.x + w, p.y + h}, Hex(0x1D1433), 10 * S, ImDrawFlags_RoundCornersTop);
        if (scene < 0) d->AddText(icon, 34 * S, {p.x + w / 2 - 17 * S, p.y + h / 2 - 17 * S}, kLilac, "\xEE\xA2\xB2");
    }
    ImGui::PushFont(bold, 16);
    d->AddText(bold, 16 * S, {p.x + 12 * S, p.y + h + 7 * S}, kText, Fit(name, w - 24 * S).c_str());
    ImGui::PopFont();
    ImGui::PushFont(body, 14);
    d->AddText(body, 14 * S, {p.x + 12 * S, p.y + h + 28 * S}, kMuted, Fit(about, w - 24 * S).c_str());
    ImGui::PopFont();
    d->AddRect(p, end, chosen ? kVioletHi : Mix(kLine, kViolet, k), 10 * S, 0, (chosen ? 2.5f : 1.f) * S);
    if (chosen) {
        ImVec2 c(p.x + w - 20 * S, p.y + 20 * S);
        d->AddCircleFilled(c, 12 * S, kViolet, 24);
        d->AddText(icon, 13 * S, {c.x - 6.5f * S, c.y - 6.5f * S}, kText, "\xEE\x9C\xBE");
    }
    if (over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit;
}

// The style filter: a row of buttons that wraps. True when it changes.
static bool Chips(const char** now) {
    auto* d = ImGui::GetWindowDrawList();
    bool changed = false;
    float h = 32 * S, right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    auto chip = [&](const char* name, const char* value) {
        auto ts = body->CalcTextSizeA(15 * S, FLT_MAX, 0, name);
        float w = ts.x + 26 * S;
        if (value) {
            if (ImGui::GetItemRectMax().x + 8 * S + w <= right) ImGui::SameLine(0, 8 * S);
        }
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton(name, {w, h}, ImGuiButtonFlags_EnableNav) && *now != value) {
            *now = value;
            changed = true;
        }
        bool on = *now == value, over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        d->AddRectFilled(p, {p.x + w, p.y + h}, on ? kViolet : over ? kLine : kUp, h / 2);
        d->AddText(body, 15 * S, {p.x + 13 * S, p.y + (h - ts.y) / 2}, on ? kText : kMuted, name);
        if (over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    };
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * S, 8 * S));
    chip("All styles", nullptr);
    for (auto* s : kStyles) chip(s, s);
    ImGui::PopStyleVar();
    return changed;
}

bool Choice(const char* id, std::initializer_list<std::pair<const char*, int>> all, int* now, float wide) {
    auto* d = ImGui::GetWindowDrawList();
    bool changed = false;
    float each = wide * S, h = 32 * S;
    ImGui::PushID(id);
    ImVec2 at = ImGui::GetCursorScreenPos();
    d->AddRectFilled(at, {at.x + each * all.size(), at.y + h}, kUp, 8 * S);
    int i = 0;
    for (auto& [name, value] : all) {
        ImVec2 p(at.x + each * i++, at.y);
        ImGui::SetCursorScreenPos(p);
        if (ImGui::InvisibleButton(name, {each, h}, ImGuiButtonFlags_EnableNav) && *now != value) {
            *now = value;
            changed = true;
        }
        bool on = *now == value, over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        if (on || over) d->AddRectFilled(p, {p.x + each, p.y + h}, on ? kViolet : kLine, 8 * S);
        auto ts = body->CalcTextSizeA(15 * S, FLT_MAX, 0, name);
        d->AddText(body, 15 * S, {p.x + (each - ts.x) / 2, p.y + (h - ts.y) / 2}, on ? kText : kMuted, name);
        if (over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    ImGui::PopID();
    return changed;
}

void Row(const char* name, const char* about, float width, const std::function<void()>& control) {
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

bool JustLooking() {
#ifdef NIGHTSWEEP_SHOTS
    return true;
#else
    return false;
#endif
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
        if (JustLooking()) return;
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
        running ? "It carries on if you close Nightsweep." : "Pick one below, or use your own video or GIF.", 46 * S,
        [&] {
            if (Toggle("wall", running) && !JustLooking()) {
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

    // Looked up once, away from the interface, because a sleeping drive can take a few seconds
    static std::future<std::vector<FoundWall>> looking = std::async(std::launch::async, [wnd = a.wnd] {
        auto v = GameArt(SteamFolder());
        PostMessageW(wnd, WM_NULL, 0, 0);
        return v;
    });
    static std::vector<FoundWall> mineArt;
    static std::vector<std::pair<std::string, int>> games;  // for the filter, with how many each has
    static std::string game;
    static const char* style = nullptr;
    static char find[40];
    static int show = 12;
    static OnlineWalls online(a.wnd);
    static LiveWalls live(a.wnd);
    static bool liveOn = false;
    static int liveShow = 6, part = (int)Part::Middle;
    static LiveGame open;  // the game whose trailers are showing
    static std::vector<LiveGame> liveGames;
    static const wchar_t kKey[] = L"Software\\Nightsweep\\Wallpaper";
    static bool asked = false, counted = false, moved = false, allSaved = false;
    static std::vector<FoundWall> saved;
    static double look = 0;
    if (ImGui::GetTime() > look) {  // you can add or delete files in the folder yourself
        saved = Downloads();
        look = ImGui::GetTime() + 3;
    }
    if (looking.valid() && looking.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        mineArt = looking.get();
        counted = false;
    }
    if (!asked) {
        asked = true;
        bool on = RegDword(HKEY_CURRENT_USER, kKey, L"Online").value_or(0) == 1;
        liveOn = RegDword(HKEY_CURRENT_USER, kKey, L"Live").value_or(0) == 1;
#ifdef NIGHTSWEEP_SHOTS
        on = !Env(L"NIGHTSWEEP_ONLINE").empty();
        liveOn = !Env(L"NIGHTSWEEP_LIVE").empty();
#endif
        if (on) online.Load();
    }
    auto state = online.Now();
    static auto was = state;
    if (state != was || !counted) {
        was = state;
        counted = true;
        std::map<std::string, int> n;
        for (auto& f : mineArt) n[SortGame(f.name).first]++;
        if (state == OnlineWalls::Ready)
            for (auto& w : online.List()) n[w.game]++;
        liveGames = InstalledLive(mineArt);  // yours first
        for (auto& g : kLiveGames)
            if (std::none_of(liveGames.begin(), liveGames.end(), [&](auto& x) { return x.id == g.id; }))
                liveGames.push_back(g);
        if (liveOn)
            for (auto& g : liveGames) n[SortGame(g.name).first]++;
        games.assign(n.begin(), n.end());
        std::sort(games.begin(), games.end(),
                  [](auto& x, auto& y) { return _stricmp(x.first.c_str(), y.first.c_str()) < 0; });
    }
    std::wstring file;
    if (online.TakePicked(&file)) {
        if (file.empty())
            a.Say("That wallpaper couldn't be downloaded. Check your internet connection.", true);
        else {
            set.scene = kArt;
            set.file = file;
            start();
            look = 0;
            a.Log({0, "Downloaded", U8(file)});
        }
    }
    if (live.TakePicked(&file)) {
        if (file.empty())
            a.Say("That trailer couldn't be downloaded. Check your internet connection and free space.", true);
        else {
            set.scene = kFile;
            set.file = file;
            start();
            look = 0;
            a.Log({0, "Downloaded", U8(file)});
        }
    }

    // Version 1.6 kept downloads out of sight, so bring them to the new folder
    if (state == OnlineWalls::Ready && !moved && !JustLooking()) {
        moved = true;
        for (auto& o : online.List()) {
            auto old = OnlineWalls::OldFile(o), to = OnlineWalls::FullFile(o);
            if (GetFileAttributesW(old.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
            DownloadFolder(true);
            to = OnlineWalls::FullFile(o);
            if (!CopyFileW(old.c_str(), to.c_str(), TRUE) && GetLastError() != ERROR_FILE_EXISTS) continue;
            if (Lower(set.file) == Lower(old)) {
                set.file = to;
                WallRunning() ? start() : SaveWall(set);
            }
            DeleteFileW(old.c_str());
            look = 0;
        }
    }

    BeginCard("filters");
    bool changed = false;
    float half = (ImGui::GetContentRegionAvail().x - 12 * S) / 2;
    ImGui::SetNextItemWidth(half);
    changed |= ImGui::InputTextWithHint("##search", "Search wallpapers", find, sizeof find);
    ImGui::SameLine(0, 12 * S);
    ImGui::SetNextItemWidth(half);
    ImGui::SetNextWindowSizeConstraints({half, 0}, {half, 420 * S});
    if (ImGui::BeginCombo("##game", game.empty() ? "All games" : game.c_str())) {
        static char type[40];
        if (ImGui::IsWindowAppearing()) {
            type[0] = 0;
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##type", "Type a game", type, sizeof type);
        auto pick = [&](const std::string& name, const std::string& label) {
            if (ImGui::Selectable(label.c_str(), game == name)) {
                game = name;
                changed = true;
            }
        };
        if (!type[0]) pick("", "All games");
        for (auto& [name, count] : games)
            if (!type[0] || ImStristr(name.c_str(), nullptr, type, nullptr))
                pick(name, name + "  (" + std::to_string(count) + ")");
        ImGui::EndCombo();
    }
    changed |= Chips(&style);
    if (changed) {
        show = 12;
        liveShow = 6;
        open = {};
    }
    bool surprise = Button("Surprise me", false);
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    Text("Picks one at random from what's showing.", kMuted, nullptr, 15);
    std::vector<std::function<void()>> options;
    EndCard();

    bool any = find[0] || !game.empty() || style;
    auto fits = [&](const std::string& name, const std::string& g, const std::string& s) {
        return (game.empty() || game == g) && (!style || s == style) &&
               (!find[0] || ImStristr(name.c_str(), nullptr, find, nullptr) ||
                ImStristr(g.c_str(), nullptr, find, nullptr));
    };
    float gap = 14 * S, all = ImGui::GetContentRegionAvail().x;
    int across = all > 700 * S ? 3 : 2, n = 0, shown = 0;
    float w = std::floor((all - gap * (across - 1)) / across);
    auto title = [&](const char* t) {
        ImGui::Dummy({0, 2 * S});
        Text(t, kText, head, 22);
        n = 0;
    };
    auto place = [&] {
        if (n++ % across) ImGui::SameLine(0, gap);
        shown++;
    };
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));

    // Clips from the official trailers on Steam, for real movement
    auto thumb = [&](const Trailer& t) { return live.Thumb(t); };
    if (!liveOn) {
        if (!any) {
            BeginCard("live");
            Text("Live game wallpapers", kText, bold);
            Wrapped(
                "Real moving video for GTA V, Call of Duty, Cyberpunk 2077, Elden Ring and any other game on Steam. "
                "Nightsweep connects to Steam's store and cuts a silent clip from the official trailer you pick.");
            if (Button("Show live wallpapers")) {
                if (!JustLooking()) SetRegDword(HKEY_CURRENT_USER, kKey, L"Live", 1);
                liveOn = true;
                counted = false;
            }
            EndCard();
        }
    } else if (open.id) {
        title(("Live: " + open.name).c_str());
        if (Button("Back to all games", false)) {
            open = {};
        } else {
            ImGui::SameLine();
            Choice("part", {{"Start", 0}, {"Middle", 1}, {"End", 2}, {"All of it", 3}}, &part, 84);
            Wrapped(part == (int)Part::All
                        ? "Click a trailer to use it. All of it can be a download of 150 MB."
                        : "Click a trailer to use 30 seconds of it. Not the bit you wanted? Try another part.");
            auto found = live.Trailers(open.id);
            if (found->failed)
                Wrapped("Steam didn't answer. Trying again in half a minute.");
            else if (!found->ready)
                Wrapped("Getting the trailers from Steam...");
            else if (found->trailers.empty())
                Wrapped("This game doesn't have any trailers on Steam.");
            for (auto& t : found->trailers) {
                place();
                ImGui::PushID(t.id);
                int done = live.Progress(t);
                auto to = LiveWalls::File(open.name, t, (Part)part);
                auto name = t.name;  // without the game's name, which is already at the top
                if (!_strnicmp(name.c_str(), open.name.c_str(), open.name.size())) name.erase(0, open.name.size());
                name.erase(0, name.find_first_not_of(" |:-"));
                if (WallCard("t", name.empty() ? open.name : name,
                             done >= 0 ? "Downloading... " + std::to_string(done) + "%" : "Official trailer", kArt, {},
                             set.scene == kFile && Lower(set.file) == Lower(to), w, [&] { return thumb(t); }))
                    if (!JustLooking()) live.Pick(open.name, t, (Part)part);
                ImGui::PopID();
            }
        }
    } else {
        // Anything typed is also looked up on Steam, once you pause
        static std::string typed;
        static double since = 0;
        if (typed != find) {
            typed = find;
            since = ImGui::GetTime();
        }
        bool ask = typed.size() > 2;
        if (ask && ImGui::GetTime() - since > .7) live.Search(typed);
        if (ask && ImGui::GetTime() - since <= .7) animating = true;
        std::vector<LiveGame> matches;
        for (auto& g : liveGames) {
            auto [series, s] = SortGame(g.name);
            if (fits(g.name, series, s)) matches.push_back(g);
        }
        if (ask)
            for (auto& g : live.Results()) {
                auto [series, s] = SortGame(g.name);
                if ((game.empty() || game == series) && (!style || s == style) &&
                    std::none_of(matches.begin(), matches.end(), [&](auto& x) { return x.id == g.id; }))
                    matches.push_back(g);
            }
        if (!matches.empty() || (ask && live.Searching())) title("Live game wallpapers");
        for (int i = 0; i < std::min(liveShow, (int)matches.size()); i++) {
            auto& g = matches[i];
            place();
            ImGui::PushID(g.id);
            std::shared_ptr<const LiveWalls::Found> found;
            if (ImGui::IsRectVisible({w, w * 9 / 16})) found = live.Trailers(g.id);
            int n2 = found && found->ready ? (int)found->trailers.size() : -1;
            if (WallCard("g", g.name,
                         n2 == 0  ? "No trailers on Steam"
                         : n2 > 0 ? Plural(n2, "trailer") + " to choose from"
                                  : "Official trailers",
                         kArt, {}, false, w, [&] { return n2 > 0 ? thumb(found->trailers[0]) : std::wstring(); }))
                open = g;
            ImGui::PopID();
        }
        if ((int)matches.size() > liveShow &&
            Button(("Show more (" + std::to_string(matches.size() - liveShow) + " left)##live").c_str(), false))
            liveShow += 12;
        if (ask && live.Searching()) Wrapped("Looking for more on Steam...");
        if (!matches.empty() && !any) Wrapped("Type any game in the search box to find it on Steam.");
    }

    bool first = true;
    for (auto& f : mineArt) {
        auto [g, s] = SortGame(f.name);
        if (!fits(f.name, g, s)) continue;
        if (first) title("Your games");
        first = false;
        if (surprise)
            options.push_back([&set = set, &start, &f] {
                set.scene = kArt;
                set.file = f.file;
                start();
            });
        place();
        ImGui::PushID(&f);
        if (WallCard("f", f.name, "Moving artwork from your Steam library", kArt, f.file,
                     set.scene == kArt && set.file == f.file, w)) {
            set.scene = kArt;
            set.file = f.file;
            start();
        }
        ImGui::PopID();
    }

    int kept = 0;
    for (auto& f : saved) {
        auto [g, s] = SortGame(f.name);
        if (!fits(f.name, g, s)) continue;
        if (!kept) title("Downloaded");
        if (++kept > across && !allSaved) continue;
        place();
        ImGui::PushID(U8(f.file).c_str());
        bool still = IsStill(f.file);
        int kind = still ? kArt : kFile;
        if (WallCard("d", f.name, still ? "Picture on this PC" : "Video or GIF on this PC", kind, f.file,
                     set.scene < 0 && Lower(set.file) == Lower(f.file), w)) {
            set.scene = kind;
            set.file = f.file;
            start();
        }
        ImGui::PopID();
    }
    if (kept) {
        if (Button("Open the folder", false)) Open(DownloadFolder());
        if (kept > across) {
            ImGui::SameLine();
            if (Button(allSaved ? "Show fewer" : ("Show all " + std::to_string(kept)).c_str(), false))
                allSaved = !allSaved;
        }
    }

    if (state == OnlineWalls::Ready) {
        int found = 0;
        for (auto& o : online.List()) {
            if (!fits(o.name, o.game, o.style)) continue;
            if (!found) title("Online");
            if (surprise)
                options.push_back([&o] {
                    if (!JustLooking()) online.Pick(o);
                });
            if (++found > show) continue;
            place();
            ImGui::PushID(&o);
            bool busy = online.Picking(o);
            if (WallCard("o", o.name,
                         busy               ? "Downloading..."
                         : o.game == o.name ? o.style
                                            : o.game,
                         kArt, {}, set.scene == kArt && set.file == OnlineWalls::FullFile(o), w,
                         [&] { return online.Preview(o); }))
                if (!JustLooking()) online.Pick(o);
            ImGui::PopID();
        }
        if (found > show && Button(("Show more (" + std::to_string(found - show) + " left)").c_str(), false))
            show += 24;
        if (found)
            Wrapped(
                "Official wallpapers from xbox.com/wallpapers, free for personal use. Nightsweep adds the movement.");
    } else if (!any || state == OnlineWalls::Failed) {
        BeginCard("online");
        Text("Free online wallpapers", kText, bold);
        if (state == OnlineWalls::Loading) {
            Wrapped("Getting the list from Xbox...");
        } else {
            Wrapped(
                state == OnlineWalls::Failed
                    ? "The list couldn't be loaded. Check your internet connection and try again."
                    : "Hundreds of official wallpapers for Call of Duty, Halo, Minecraft, Forza and more, brought to "
                      "life with movement. Nightsweep connects to Xbox's website to show them.");
            if (Button(state == OnlineWalls::Failed ? "Try again" : "Show online wallpapers")) {
                if (!JustLooking()) SetRegDword(HKEY_CURRENT_USER, kKey, L"Online", 1);
                online.Load();
            }
        }
        EndCard();
    }

    first = true;
    for (int i = 0; i < (int)kScenes.size(); i++) {
        auto& s = kScenes[i];
        if (!game.empty() || !fits(s.name, s.about, s.style)) continue;
        if (first) title("Animated scenes");
        first = false;
        if (surprise)
            options.push_back([&set = set, &start, i] {
                set.scene = i;
                start();
            });
        place();
        if (WallCard(s.name, s.name, s.about, i, {}, set.scene == i, w)) {
            set.scene = i;
            start();
        }
    }
    if (!options.empty()) {
        static std::mt19937 dice(std::random_device{}());
        options[dice() % options.size()]();
    }
    if (any && !shown) Wrapped("Nothing matches. Try a different game or style.");

    if (!any) {
        title("Your own");
        place();
        auto same = [&](const std::vector<FoundWall>& v) {
            return std::any_of(v.begin(), v.end(), [&](auto& f) { return Lower(f.file) == Lower(set.file); });
        };
        bool mine = set.scene < 0 && !same(saved) && !same(mineArt);
        if (WallCard("own", "Choose a file", mine ? U8(PathFindFileNameW(set.file.c_str())) : "A video, GIF or picture",
                     IsStill(set.file) ? kArt : kFile, mine && IsStill(set.file) ? set.file : L"", mine, w)) {
            auto v = PickFiles(a.wnd, Pick::Wallpaper);
            if (!v.empty()) {
                set.file = v[0];
                set.scene = IsStill(v[0]) ? kArt : kFile;
                start();
            }
        }
    }
    ImGui::PopStyleVar();
    BeginCard("findmore");
    Text("Find more", kText, bold);
    Wrapped(("Save a wallpaper from these sites in " + U8(DownloadFolder()) +
             " and it shows up under Downloaded. GTA art comes from Rockstar.")
                .c_str());
    for (auto& [name, url] : {std::pair{"GTA and Red Dead", L"https://www.rockstargames.com/downloads?collection=3"},
                              std::pair{"Pexels videos", L"https://www.pexels.com/search/videos/gaming%20background/"},
                              std::pair{"Pixabay videos", L"https://pixabay.com/videos/search/gaming%20background/"},
                              std::pair{"Mixkit videos", L"https://mixkit.co/free-stock-video/gaming/"}}) {
        if (Button(name, false)) Open(url);
        ImGui::SameLine();
    }
    if (Button("Open the folder") && !JustLooking()) Open(DownloadFolder(true));
    EndCard();

    BeginCard("walloptions");
    auto apply = [&] {
        if (JustLooking()) return;
        SaveWall(set);
        if (running) WallStart();
    };
    Row("Speed", "How fast scenes and game artwork move. Videos keep their own speed.", 228 * S, [&] {
        if (Choice("speed", {{"Slow", 50}, {"Normal", 100}, {"Fast", 175}}, &set.speed)) apply();
    });
    ImGui::Separator();
    Row("Brightness", "Dim it to make your desktop icons easier to read.", 228 * S, [&] {
        if (Choice("light", {{"Dark", 45}, {"Dim", 70}, {"Full", 100}}, &set.light)) apply();
    });
    ImGui::Separator();
    Row("Add movement to pictures", "Slow panning, sparks and light. Turn it off for a still picture.", 46 * S, [&] {
        if (Toggle("motion", set.motion)) {
            set.motion = !set.motion;
            apply();
        }
    });
    ImGui::Separator();
    Row("Weather and lights", "Falls over any wallpaper, even videos.", 6 * 72 * S, [&] {
        if (Choice("effect", {{"None", 0}, {"Rain", 1}, {"Snow", 2}, {"Embers", 3}, {"Fog", 4}, {"Fireflies", 5}},
                   &set.effect, 72))
            apply();
    });
    ImGui::Separator();
    Row("Follow the mouse", "Pictures and videos lean gently towards your pointer.", 46 * S, [&] {
        if (Toggle("follow", set.follow)) {
            set.follow = !set.follow;
            apply();
        }
    });
    ImGui::Separator();
    Row("Change by itself", "How often it moves on to the next wallpaper.", 304 * S, [&] {
        if (Choice("change", {{"Never", 0}, {"10 min", 10}, {"30 min", 30}, {"1 hour", 60}}, &set.change)) apply();
    });
    if (set.change) {
        ImGui::Separator();
        Row("Change between",
            set.from == kFromDownloads && saved.size() < 2 ? "Download at least two wallpapers first."
            : set.from == kFromGames && mineArt.size() < 2 ? "Needs artwork for at least two Steam games."
                                                           : "What it picks the next one from.",
            342 * S, [&] {
                if (Choice("from", {{"Scenes", kFromScenes}, {"Downloads", kFromDownloads}, {"Your games", kFromGames}},
                           &set.from, 114))
                    apply();
            });
    }
    ImGui::Separator();
    Row("Extra smooth", "60 pictures a second instead of 30. Uses about twice the power.", 46 * S, [&] {
        if (Toggle("smooth", set.smooth)) {
            set.smooth = !set.smooth;
            apply();
        }
    });
    ImGui::Separator();
    if (a.rig.laptop) {
        Row("Rest on battery", "Stops moving while your laptop is unplugged.", 46 * S, [&] {
            if (Toggle("rest", set.restOnBattery)) {
                set.restOnBattery = !set.restOnBattery;
                apply();
            }
        });
        ImGui::Separator();
    }
    Row("Start with Windows", "Brings your animated wallpaper back when you sign in.", 46 * S, [&] {
        if (Toggle("login", login) && !JustLooking()) {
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

static void Tools(App& a) {
    static std::vector<PingTarget> results;  // guarded by a.m, like everything a job hands over
    constexpr int kTimes = 30;
    BeginCard("ping");
    Text("Connection test for gaming", kText, head, 22);
    Wrapped(
        "Sends 30 tiny messages to your router, Cloudflare and Google, and times the replies. Takes about 10 seconds.");
    size_t done = results.empty() ? 0 : results[1].times.size();
    ImGui::BeginDisabled(a.busy);
    if (Button(done ? "Test again" : "Test my connection")) {
        results = PingTargets();
        a.Start("Testing your connection", [&a](std::stop_token st) {
            std::vector<uint32_t> to;
            {
                std::lock_guard l(a.m);
                for (auto& t : results) to.push_back(t.address);
            }
            for (int i = 0; i < kTimes && !st.stop_requested(); i++) {
                auto began = GetTickCount64();
                std::vector<std::future<int>> all;  // together, so a slow one doesn't hold up the others
                for (auto x : to) all.push_back(std::async(std::launch::async, [x] { return PingOnce(x); }));
                std::vector<int> ms;
                for (auto& f : all) ms.push_back(f.get());
                {
                    std::lock_guard l(a.m);
                    for (size_t k = 0; k < ms.size(); k++) results[k].times.push_back(ms[k]);
                }
                PostMessageW(a.wnd, WM_NULL, 0, 0);
                auto took = GetTickCount64() - began;
                if (took < 300) Sleep(DWORD(300 - took));
            }
        });
    }
    ImGui::EndDisabled();
    if (done) {
        for (auto& t : results) {
            ImGui::Separator();
            bool silent = t.Lost() == 100;
            char v[96];
            snprintf(v, sizeof v, "%.0f ms   varies %.0f ms   %d%% lost", t.Average(), t.Jitter(), t.Lost());
            std::string say = !silent ? v : &t == &results[0] ? "Doesn't answer tests" : "No reply";
            float wide = body->CalcTextSizeA(18 * S, FLT_MAX, 0, say.c_str()).x;
            Row(t.name, t.about, wide, [&] { Text(say.c_str(), silent ? kMuted : t.Lost() > 2 ? kAmber : kText); });
        }
        float line[kTimes]{};
        auto& times = results[1].times;
        int top = 40;
        for (int t : times) top = std::max(top, t);
        for (int i = 0; i < kTimes; i++) line[i] = i < (int)times.size() && times[i] > 0 ? (float)times[i] / top : 0;
        Text(("Ping to Cloudflare, up to " + std::to_string(top) + " ms. Lower and flatter is better.").c_str(), kMuted,
             nullptr, 15);
        Graph(line, kTimes, 0, {ImGui::GetContentRegionAvail().x, 70 * S}, kVioletHi);
        if (done >= kTimes) Text(PingAdvice(results).c_str(), kLilac, bold);
    }
    EndCard();

    BeginCard("fixes");
    auto tool = [&](const char* name, const char* about, const char* button, const std::function<void()>& run) {
        Row(name, about, 110 * S, [&] {
            ImGui::PushID(name);
            ImGui::BeginDisabled(a.busy);
            if (Button(button, false, 110 * S) && !JustLooking()) run();
            ImGui::EndDisabled();
            ImGui::PopID();
        });
    };
    tool("Restart File Explorer", "Fixes a frozen taskbar, Start menu or desktop.", "Restart", [&] {
        a.ask =
            Confirm{"Restart File Explorer?",
                    "Your taskbar and desktop disappear for a few seconds, and open folder windows close. Your apps "
                    "and games stay open. Wait for any file copying to finish first.",
                    "Restart", false, [&a] {
                        a.Start("Restarting File Explorer", [&a](std::stop_token st) {
                            bool ok = RestartExplorer(st);
                            std::lock_guard l(a.m);
                            if (ok) a.Log({0, "Restarted", "File Explorer"});
                            a.Say(ok ? "File Explorer has restarted." : "File Explorer couldn't be restarted.", !ok);
                        });
                    }};
    });
    ImGui::Separator();
    tool("Clear the clipboard", "Forgets what you copied, including Windows' clipboard history.", "Clear", [&] {
        bool ok = ClearClipboard(a.wnd);
        a.Say(ok ? "Your clipboard is empty." : "Another app is using the clipboard. Try again.", !ok);
    });
    ImGui::Separator();
    tool("Turn the screen off", "Your PC keeps running. Move the mouse to turn it back on.", "Turn off",
         [&] { TurnScreenOff(a.wnd); });
    EndCard();
}

void Misc(App& a) {
    Heading("Misc", "Extras to make your PC feel like yours.");
    static const char* const tabs[] = {"Wallpaper", "Discord", "Windows tweaks", "Timers", "Quick tools"};
    Tabs(tabs, 5, &a.tab);
    if (a.tab == 1)
        DiscordTab(a);
    else if (a.tab == 2)
        Look(a);
    else if (a.tab == 3)
        Timers(a);
    else if (a.tab == 4)
        Tools(a);
    else
        Wallpaper(a);
}
