// Background jobs, the menu, the window buttons, the confirmation box and messages.
#include "pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

void App::Init(HWND h) {
    wnd = h;
    admin = IsAdmin();
    junk = JunkGroups();
    startup = StartupApps();
    tweaks = Tweaks();
    misc = MiscTweaks();
    usb.tweaks = UsbTweaks();
    drives = Drives();
    rig = ThisPc();
    gameMode = rig.laptop && GameModeOn();
    Sample();
    std::fill(std::begin(mem), std::end(mem), mem[59]);
}

void App::Say(std::string s, bool bad) {
    toast = std::move(s);
    toastBad = bad;
    toastUntil = ImGui::GetTime() + 6;
}

void App::Start(std::string name, std::function<void(std::stop_token)> f) {
    if (busy.exchange(true)) return;
    if (job.joinable()) job.join();
    jobName = std::move(name);
    prog.files = prog.bytes = 0;
    freed = 0;
    job = std::jthread([this, f = std::move(f)](std::stop_token st) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        f(st);
        {
            std::lock_guard l(m);
            drives = Drives();
        }
        CoUninitialize();
        busy = false;
        PostMessageW(wnd, WM_NULL, 0, 0);
    });
}

void App::ScanAll(bool filesToo) {
    Start("Scanning your PC", [this, filesToo, g = junk](std::stop_token st) mutable {
        for (auto& x : g) ScanJunk(x, st);
        if (st.stop_requested()) return;
        {
            std::lock_guard l(m);
            for (size_t i = 0; i < g.size() && i < junk.size(); i++) {
                junk[i].size = g[i].size;
                junk[i].files = g[i].files;
            }
            junkDone = true;
        }
        auto gm = Games(st);
        auto pr = Programs();
        {
            std::lock_guard l(m);
            games = std::move(gm);
            programs = std::move(pr);
            gamesDone = true;
        }
        if (!filesToo) return;
        std::vector<std::wstring> roots;
        for (auto& d : Drives()) roots.push_back(d.root);
        auto s = ScanStorage(roots, st, prog);
        if (st.stop_requested()) return;
        {
            std::lock_guard l(m);
            files = std::move(s);
            filesDone = true;
        }
        std::vector<std::wstring> mine;
        for (auto* id : {&FOLDERID_Documents, &FOLDERID_Downloads, &FOLDERID_Desktop, &FOLDERID_Pictures,
                         &FOLDERID_Videos, &FOLDERID_Music})
            mine.push_back(UserFolder(*id));
        auto dl = OldFiles(mine[1], st);
        auto em = EmptyFolders(mine, st);
        auto sc = BrokenShortcuts({mine[2], UserFolder(FOLDERID_Programs)}, st);
        if (st.stop_requested()) return;
        {
            std::lock_guard l(m);
            downloads = std::move(dl);
            shortcuts = std::move(sc);
            empties.clear();
            for (auto& e : em) empties.push_back({e, false});
            extrasDone = true;
        }
        auto f = FolderSizes(roots, st, prog);
        if (st.stop_requested()) return;
        std::lock_guard l(m);
        folders = std::move(f);
        foldersDone = true;
    });
}

void App::ScanJunkOnly() {
    Start("Checking for junk", [this, g = junk](std::stop_token st) mutable {
        for (auto& x : g) ScanJunk(x, st);
        std::lock_guard l(m);
        for (size_t i = 0; i < g.size(); i++) {
            junk[i].size = g[i].size;
            junk[i].files = g[i].files;
        }
        junkDone = true;
    });
}

void App::Sample() {
    static uint64_t idle0, all0;
    FILETIME i, k, u;
    GetSystemTimes(&i, &k, &u);
    uint64_t idle = Ticks(i), all = Ticks(k) + Ticks(u);
    float c = all > all0 && all0 ? 1.f - float(idle - idle0) / float(all - all0) : 0;
    idle0 = idle;
    all0 = all;
    MEMORYSTATUSEX ms{sizeof ms};
    GlobalMemoryStatusEx(&ms);
    memTotal = ms.ullTotalPhys;
    memUsed = ms.ullTotalPhys - ms.ullAvailPhys;
    cpu[at] = std::clamp(c, 0.f, 1.f);
    mem[at] = float(memUsed) / float(memTotal);
    at = (at + 1) % 60;
    if (at == 0) mem[59] = float(memUsed) / float(memTotal);
    if (!mem[59]) mem[59] = float(memUsed) / float(memTotal);
}

static float gDragRight = 0, gDragH = 0;

bool WindowButtonsHit(POINT p) { return p.y >= 0 && p.y < gDragH && p.x < gDragRight; }

static void TitleButtons(App& a, float W) {
    const char* g[] = {"\xEE\xA4\xA1", IsZoomed(a.wnd) ? "\xEE\xA4\xA3" : "\xEE\xA4\xA2", "\xEE\xA2\xBB"};
    const char* id[] = {"Minimise", "Maximise", "Close"};
    float w = 46 * S, h = 36 * S;
    gDragRight = W - 3 * w;
    gDragH = h;
    for (int i = 0; i < 3; i++) {
        ImGui::SetCursorPos({W - (3 - i) * w, 0});
        auto p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton(id[i], {w, h})) {
            if (i == 0) ShowWindow(a.wnd, SW_MINIMIZE);
            if (i == 1) ShowWindow(a.wnd, IsZoomed(a.wnd) ? SW_RESTORE : SW_MAXIMIZE);
            if (i == 2) PostMessageW(a.wnd, WM_CLOSE, 0, 0);
        }
        bool hv = ImGui::IsItemHovered();
        auto* d = ImGui::GetWindowDrawList();
        if (hv) d->AddRectFilled(p, {p.x + w, p.y + h}, i == 2 ? Hex(0xB3263A) : kUp);
        d->AddText(icon, 11 * S, {p.x + w / 2 - 5.5f * S, p.y + h / 2 - 5.5f * S}, hv ? kText : kMuted, g[i]);
    }
}

void App::Draw() {
    std::lock_guard l(m);
    static bool awake = false;
    if (bool want = gameMode || stayAwake; awake != want) KeepAwake(awake = want);
    auto* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    float side = 226 * S;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kSide);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 22 * S));
    ImGui::BeginChild("side", {side, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    {
        auto p = ImGui::GetCursorScreenPos();
        auto* d = ImGui::GetWindowDrawList();
        ImVec2 c(p.x + 21 * S, p.y + 13 * S);
        d->AddCircleFilled(c, 13 * S, kViolet, 32);
        d->AddCircleFilled({c.x + 6 * S, c.y - 4 * S}, 10.5f * S, kSide, 32);
        d->AddText(head, 22 * S, {p.x + 44 * S, p.y}, kText, "Nightsweep");
        ImGui::Dummy({0, 40 * S});
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * S));

    struct N {
        int p;
        const char *g, *n;
    };

    static const N nav[] = {{0, iHome, "Overview"},       {6, iInfo, "System info"}, {1, iClean, "Clean-up"},
                            {9, iBin, "Debloat"},         {2, iDisk, "Storage"},     {11, iUsb, "USB drives"},
                            {3, iGame, "Games and apps"}, {4, iPower, "Startup"},    {5, iBoost, "Boost"},
                            {8, iCart, "Upgrades"},       {10, iMisc, "Misc"},       {7, iLog, "Logs"}};
    auto js = Bytes(JunkSize(*this, false));
    static int tabs[12];
    for (auto& i : nav)
        if (NavItem(i.g, i.n, page == i.p, i.p == 1 && junkDone ? js.c_str() : nullptr) && page != i.p) {
            tabs[page] = tab;
            page = i.p;
            tab = tabs[page];
        }
    ImGui::PopStyleVar();
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - (busy ? 86 : 48) * S);
    if (busy) {
        Text(jobName.c_str(), kText, bold, 15);
        Text(jobName == "Cleaning" ? (Bytes(freed) + " cleared").c_str()
             : prog.files          ? (Count(prog.files) + " files").c_str()
                                   : "Working…",
             kMuted, nullptr, 14);
        animating = true;
    } else
        Text((std::string("Version ") + kVersion + (admin ? ", administrator" : "")).c_str(), kMuted, nullptr, 14);
    ImGui::EndChild();
    ImGui::SameLine(0, 0);

    float w = vp->Size.x - side;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30 * S, 40 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    ImGui::PushID(page);
    ImGui::BeginChild("page", {w, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar(2);
    float in = Ease(ImGui::GetID("in"), 1);
    static int last = -1;
    static double since = 0;
    if (last != page) {
        last = page;
        since = ImGui::GetTime();
    }
    in = std::min(1.f, float(ImGui::GetTime() - since) / .18f);
    if (in < 1) animating = true;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, .2f + .8f * in);
    switch (page) {
        case 0:
            Home(*this);
            break;
        case 1:
            Clean(*this);
            break;
        case 2:
            Storage(*this);
            break;
        case 3:
            GamesPage(*this);
            break;
        case 4:
            Startup(*this);
            break;
        case 6:
            SystemPage(*this);
            break;
        case 7:
            Logs(*this);
            break;
        case 9:
            Debloat(*this);
            break;
        case 10:
            Misc(*this);
            break;
        case 11:
            Usb(*this);
            break;
        case 8:
            Upgrades(*this);
            break;
        default:
            Boost(*this);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopID();

    // The title bar sits in its own layer, so its buttons stay above the page.
    ImGui::SetCursorPos({0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::SetCursorPos({vp->Size.x - 138 * S, 0});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kBg);  // so a scrolled page passes behind the buttons
    ImGui::BeginChild("bar", {138 * S, 36 * S});
    ImGui::PopStyleColor();
    TitleButtons(*this, 138 * S);
    gDragRight = vp->Size.x - 138 * S;
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::End();

    if (ask && !ImGui::IsPopupOpen("ask")) ImGui::OpenPopup("ask");
    ImGui::SetNextWindowPos(vp->GetCenter(), 0, {.5f, .5f});
    ImGui::SetNextWindowSize({480 * S, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * S, 24 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12 * S);
    if (ImGui::BeginPopupModal(
            "ask", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        if (ask) {
            ImGui::PushTextWrapPos(0);
            Text(ask->title.c_str(), kText, head, 24);
            ImGui::PopTextWrapPos();
            Wrapped(ask->text.c_str());
            if (!ask->why.empty()) {
                ImGui::PushStyleColor(ImGuiCol_ChildBg, Hex(0x2A2114));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * S, 14 * S));
                ImGui::BeginChild("why", {0, 0}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                Text(ask->whyTitle.c_str(), kAmber, bold);
                Wrapped(ask->why.c_str(), kText);
                ImGui::EndChild();
            }
            ImGui::Dummy({0, 4 * S});
            bool yes = false, no = false, other = false;
            auto go = [&] { yes = ask->danger ? Danger(ask->button.c_str()) : Button(ask->button.c_str()); };
            if (ask->keep.empty()) {
                go();
                ImGui::SameLine();
                no = Button("Cancel", false);
            } else {
                no = Button(ask->keep.c_str());
                ImGui::SameLine();
                go();
                if (!ask->others.empty()) {
                    ImGui::SameLine();
                    other = Button(ask->others.c_str(), false);
                }
            }
            no |= ImGui::IsKeyPressed(ImGuiKey_Escape, false);
            if (yes || no || other) {
                auto f = no ? ask->no : yes ? ask->yes : ask->other;
                ask.reset();
                ImGui::CloseCurrentPopup();
                if (f) f();  // may ask the next question
            }
        } else
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    if (ImGui::GetTime() < toastUntil) {
        auto* d = ImGui::GetForegroundDrawList();
        float tw = std::min(620 * S, body->CalcTextSizeA(17 * S, FLT_MAX, 0, toast.c_str()).x);
        auto ts = body->CalcTextSizeA(17 * S, FLT_MAX, tw + 1, toast.c_str());
        float k = Ease(ImHashStr("toast"), 1);
        (void)k;
        ImVec2 p(vp->Size.x - ts.x - 70 * S, vp->Size.y - ts.y - 48 * S);
        d->AddRectFilled(p, {p.x + ts.x + 44 * S, p.y + ts.y + 26 * S}, toastBad ? Hex(0x4A1720) : Hex(0x2C1A58),
                         9 * S);
        d->AddText(body, 17 * S, {p.x + 22 * S, p.y + 13 * S}, kText, toast.c_str(), nullptr, tw + 1);
    }
}
