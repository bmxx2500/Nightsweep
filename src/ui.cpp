#include "app.h"
#include "widgets.h"
#include <imgui_internal.h>
#include <shlwapi.h>
#include <algorithm>
using namespace ui;

namespace { const char *iHome = "\xEE\xA0\x8F", *iClean = "\xEE\xAA\x99", *iDisk = "\xEE\xB6\xA2", *iGame = "\xEE\x9F\xBC", *iPower = "\xEE\x9F\xA8", *iBoost = "\xEE\xB1\x8A", *iShield = "\xEE\xA8\x98", *iFolder = "\xEE\xA2\xB7", *iInfo = "\xEE\xA5\xB7", *iLog = "\xEE\xA0\x9C";
const ImU32 kKinds[KindCount] = {Hex(0x8A4DFF), Hex(0xD15ADB), Hex(0x5B8DEF), Hex(0xF2BD55), Hex(0xEF7D57), Hex(0x4FC3A1), Hex(0x6B6080)};
constexpr int kUnused = 90; }

std::string Ago(uint64_t t) { int d = DaysSince(t); return d < 1 ? "today" : d == 1 ? "yesterday" : d < 60 ? std::to_string(d) + " days ago" : d < 730 ? std::to_string(d / 30) + " months ago" : std::to_string(d / 365) + " years ago"; }
static std::string Plural(uint64_t n, const char* w) { return Count(n) + " " + w + (n == 1 ? "" : "s"); }
static bool Unused(const Game& g) { return g.lastPlayed && DaysSince(g.lastPlayed) >= kUnused; }
static uint64_t JunkSize(const App& a, bool picked) { uint64_t n = 0; for (auto& g : a.junk) if (g.picked && (!g.needsAdmin || a.admin) && (picked || !g.bin)) n += g.size; return n; }

void App::Init(HWND h) { wnd = h; admin = IsAdmin(); junk = JunkGroups(); startup = StartupApps(); tweaks = Tweaks(); drives = Drives(); Sample(); std::fill(std::begin(mem), std::end(mem), mem[59]); }
void App::Say(std::string s, bool bad) { toast = std::move(s); toastBad = bad; toastUntil = ImGui::GetTime() + 6; }
void App::Start(std::string name, std::function<void(std::stop_token)> f) {
    if (busy.exchange(true)) return;
    if (job.joinable()) job.join();
    jobName = std::move(name); prog.files = prog.bytes = 0; freed = 0;
    job = std::jthread([this, f = std::move(f)](std::stop_token st) { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); f(st); { std::lock_guard l(m); drives = Drives(); } CoUninitialize(); busy = false; PostMessageW(wnd, WM_NULL, 0, 0); });
}
void App::ScanAll(bool filesToo) {
    Start("Scanning your PC", [this, filesToo, g = junk](std::stop_token st) mutable {
        for (auto& x : g) ScanJunk(x, st);
        if (st.stop_requested()) return;
        { std::lock_guard l(m); for (size_t i = 0; i < g.size() && i < junk.size(); i++) { junk[i].size = g[i].size; junk[i].files = g[i].files; } junkDone = true; }
        auto gm = Games(st); auto pr = Programs();
        { std::lock_guard l(m); games = std::move(gm); programs = std::move(pr); gamesDone = true; }
        if (!filesToo) return;
        std::vector<std::wstring> roots; for (auto& d : Drives()) roots.push_back(d.root);
        auto s = ScanStorage(roots, st, prog);
        if (st.stop_requested()) return;
        { std::lock_guard l(m); files = std::move(s); filesDone = true; }
        std::vector<std::wstring> mine; for (auto* id : {&FOLDERID_Documents, &FOLDERID_Downloads, &FOLDERID_Desktop, &FOLDERID_Pictures, &FOLDERID_Videos, &FOLDERID_Music}) mine.push_back(UserFolder(*id));
        auto dl = OldFiles(mine[1], st); auto em = EmptyFolders(mine, st); auto sc = BrokenShortcuts({mine[2], UserFolder(FOLDERID_Programs)}, st);
        if (st.stop_requested()) return;
        { std::lock_guard l(m); downloads = std::move(dl); shortcuts = std::move(sc); empties.clear(); for (auto& e : em) empties.push_back({e, false}); extrasDone = true; }
        auto f = FolderSizes(roots, st, prog);
        if (st.stop_requested()) return;
        std::lock_guard l(m); folders = std::move(f); foldersDone = true;
    });
}
void App::ScanJunkOnly() {
    Start("Checking for junk", [this, g = junk](std::stop_token st) mutable { for (auto& x : g) ScanJunk(x, st); std::lock_guard l(m); for (size_t i = 0; i < g.size(); i++) { junk[i].size = g[i].size; junk[i].files = g[i].files; } junkDone = true; });
}
void App::Sample() {
    static uint64_t idle0, all0; FILETIME i, k, u; GetSystemTimes(&i, &k, &u); uint64_t idle = Ticks(i), all = Ticks(k) + Ticks(u);
    float c = all > all0 && all0 ? 1.f - float(idle - idle0) / float(all - all0) : 0; idle0 = idle; all0 = all;
    MEMORYSTATUSEX ms{sizeof ms}; GlobalMemoryStatusEx(&ms); memTotal = ms.ullTotalPhys; memUsed = ms.ullTotalPhys - ms.ullAvailPhys;
    cpu[at] = std::clamp(c, 0.f, 1.f); mem[at] = float(memUsed) / float(memTotal); at = (at + 1) % 60;
    if (at == 0) mem[59] = float(memUsed) / float(memTotal);
    if (!mem[59]) mem[59] = float(memUsed) / float(memTotal);
}

static void Heading(const char* t, const char* sub) { Text(t, kText, head, 30); if (sub) Wrapped(sub); ImGui::Dummy({0, 4 * S}); }
static void AdminNote(App& a, const char* why) {
    if (a.admin) return;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 0)); BeginCard("admin", 0, 62 * S); float y0 = ImGui::GetCursorPosY() - 6 * S; ImGui::SetCursorPosY(y0 + 10 * S); Icon(iShield, kLilac, 18); ImGui::SameLine(); ImGui::SetCursorPosY(y0 + 8 * S); float bw = 230 * S; ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw); ImGui::TextUnformatted(why); ImGui::PopTextWrapPos();
    ImGui::SameLine(); Right(212 * S); ImGui::SetCursorPosY(y0); if (Button("Restart as administrator", false, 212 * S)) if (RelaunchAsAdmin()) PostMessageW(a.wnd, WM_CLOSE, 0, 0);
    EndCard(); ImGui::PopStyleVar(); ImGui::Dummy({0, 0});
}
static void NeedScan(App& a, const char* what) {
    BeginCard("need"); ImGui::Dummy({0, 30 * S}); float w = ImGui::GetContentRegionAvail().x; auto ts = ImGui::CalcTextSize(what);
    ImGui::SetCursorPosX((w - ts.x) / 2 + 20 * S); Text(a.busy ? "Still looking. This fills in when the scan finishes." : what, kMuted); ImGui::SetCursorPosX((w - 160 * S) / 2 + 20 * S);
    ImGui::BeginDisabled(a.busy); if (Button("Scan my PC", true, 160 * S)) a.ScanAll(); ImGui::EndDisabled(); ImGui::Dummy({0, 30 * S}); EndCard();
}
static bool Table(const char* id, std::initializer_list<std::pair<const char*, int>> cols, float h = 0) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kPanel);
    bool ok = ImGui::BeginTable(id, (int)cols.size(), ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX, {0, h}); ImGui::PopStyleColor();
    if (ok) { ImGui::TableSetupScrollFreeze(0, 1); for (auto& [n, w] : cols) ImGui::TableSetupColumn(n, w ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch, w * S);
        ImGui::TableNextRow(); for (auto& [n, w] : cols) { ImGui::TableNextColumn(); if (n[0] != '#') Text(n, kMuted, nullptr, 15); } }
    return ok;
}

static void Home(App& a) {
    uint64_t junk = JunkSize(a, false), idle = 0; int unused = 0, on = 0; for (auto& g : a.games) if (Unused(g)) { unused++; idle += g.size; }
    for (auto& s : a.startup) on += s.on;
    uint64_t copies = 0; for (auto& c : a.files.copies) copies += c[0].size * (c.size() - 1);
    const Drive* sys = nullptr; for (auto& d : a.drives) if (d.system) sys = &d;
    BeginCard("hero"); float used = sys && sys->total ? 1.f - float(sys->free) / float(sys->total) : 0;
    auto freeText = sys ? Bytes(sys->free) : std::string("?"); Ring("ring", 92, used, a.busy, a.busy ? Count(a.prog.files).c_str() : freeText.c_str(), a.busy ? "files checked" : "free on Windows drive");
    ImGui::SameLine(0, 34 * S); ImGui::BeginGroup(); ImGui::Dummy({0, 14 * S}); ImGui::PushTextWrapPos(0);
    if (a.busy) { Text(a.jobName.c_str(), kText, head, 32); Text("Nothing is changed or deleted during a scan. You can keep using your PC.", kMuted); ImGui::PopTextWrapPos(); ImGui::Dummy({0, 6 * S}); if (Button("Stop", false)) a.job.request_stop(); }
    else if (!a.junkDone) { Text("Find out what's filling up your PC", kText, head, 32); Text("Checks for junk, big files, copies and games you've stopped playing. You choose what goes.", kMuted); ImGui::PopTextWrapPos(); ImGui::Dummy({0, 6 * S}); if (Button("Scan my PC")) a.ScanAll(); }
    else { Text((Bytes(junk) + " of junk to clear").c_str(), kText, head, 32); Text(idle ? (Bytes(idle) + " more is in games you haven't played for 3 months.").c_str() : "Review it first. Nothing goes until you say so.", kMuted); ImGui::PopTextWrapPos(); ImGui::Dummy({0, 6 * S});
        if (Button("Review and clean")) a.page = 1; ImGui::SameLine(); if (Button("Scan again", false)) a.ScanAll(); }
    ImGui::EndGroup(); EndCard();

    float gap = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - gap) / 2, h = 148 * S; char b[64];
    BeginCard("cpu", w, h); Text("Processor", kMuted); ImGui::SameLine(); snprintf(b, sizeof b, "%.0f%%", a.cpu[(a.at + 59) % 60] * 100); Right(ImGui::CalcTextSize(b).x); Text(b, kText, bold); Graph(a.cpu, 60, a.at, ImGui::GetContentRegionAvail(), kViolet); EndCard();
    ImGui::SameLine(); BeginCard("mem", w, h); Text("Memory", kMuted); ImGui::SameLine(); auto mt = Bytes(a.memUsed) + " of " + Bytes(a.memTotal); Right(ImGui::CalcTextSize(mt.c_str()).x); Text(mt.c_str(), kText, bold); Graph(a.mem, 60, a.at, ImGui::GetContentRegionAvail(), Hex(0xD15ADB)); EndCard();

    BeginCard("found");
    auto row = [&](const char* glyph, const std::string& t, const std::string& v, int page, int tab) {
        ImVec2 p = ImGui::GetCursorScreenPos(); float rw = ImGui::GetContentRegionAvail().x; ImGui::PushID(page * 10 + tab);
        if (ImGui::InvisibleButton("row", {rw, 40 * S}, ImGuiButtonFlags_EnableNav)) { a.page = page; a.tab = tab; }
        float k = Ease(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18); if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        auto* d = ImGui::GetWindowDrawList(); d->AddRectFilled({p.x - 10 * S, p.y}, {p.x + rw + 10 * S, p.y + 40 * S}, Mix(kPanel, kUp, k), 8 * S);
        d->AddText(ui::icon, 18 * S, {p.x, p.y + 11 * S}, kLilac, glyph); d->AddText({p.x + 34 * S, p.y + 9 * S}, kText, t.c_str()); auto vs = bold->CalcTextSizeA(17 * S, FLT_MAX, 0, v.c_str()); d->AddText(bold, 17 * S, {p.x + rw - vs.x, p.y + 9 * S}, kText, v.c_str()); ImGui::PopID(); };
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * S));
    row(iGame, "Games not played for 3 months", a.gamesDone ? Count(unused) : "Not checked", 3, 0); row(iDisk, "Copies of files you already have", a.filesDone ? Bytes(copies) : "Not checked", 2, 1);
    row(iPower, "Apps that open when your PC starts", Count(on), 4, 0); ImGui::PopStyleVar(); EndCard();
}
static void Clean(App& a) {
    Heading("Clean-up", "Tick what you want to clear. These files are deleted for good, so your own documents and photos are never listed here.");
    if (!a.junkDone) { NeedScan(a, "Scan first to see what can go."); return; }
    AdminNote(a, "Windows' own junk files need administrator access.");
    static double next = 0; if (ImGui::GetTime() > next) { next = ImGui::GetTime() + 3; for (auto& g : a.junk) g.open = !g.closeFirst.empty() && ProcessRunning(g.closeFirst); }
    uint64_t n = JunkSize(a, true); ImGui::BeginDisabled(a.busy || !n);
    if (Button(((n ? "Clear " + Bytes(n) : std::string("Nothing ticked")) + "###clean").c_str())) {
        std::string t; bool bin = false; for (auto& g : a.junk) if (g.picked && g.size && (!g.needsAdmin || a.admin)) { t += "•  " + g.name + ", " + Bytes(g.size) + (g.open ? " (close " + g.closeName + " first, or it's skipped)" : "") + "\n"; bin |= g.bin; }
        a.ask = Confirm{"Clear " + Bytes(n) + "?", t + "\nThis can't be undone." + (bin ? " Everything in your Recycle Bin will be gone for good." : "") + " Files in use are skipped.", "Clear it", true, [&a] {
            a.Start("Cleaning", [&a, g = a.junk, adm = a.admin](std::stop_token st) mutable {
                uint64_t freed = 0, skipped = 0; std::string notes;
                for (auto& x : g) if (x.picked && x.size && (!x.needsAdmin || adm) && !st.stop_requested()) {
                    auto r = CleanJunk(x, st, &a.freed); freed += r.freed; skipped += r.skipped; if (!r.note.empty()) notes += " " + x.name + ": " + r.note + ".";
                    std::lock_guard l(a.m); a.Log({0, r.note.empty() ? "Cleared" : "Skipped", x.name, r.freed, r.deleted, r.skipped, r.note, std::move(r.paths)}); }
                for (auto& x : g) ScanJunk(x, st);
                std::lock_guard l(a.m); for (size_t i = 0; i < g.size(); i++) { a.junk[i].size = g[i].size; a.junk[i].files = g[i].files; }
                a.Say("Cleared " + Bytes(freed) + "." + (skipped ? " " + Plural(skipped, "file") + " in use " + (skipped == 1 ? "was" : "were") + " left alone." : "") + notes + " See Logs for details.", freed == 0 && !notes.empty()); }); }}; }
    ImGui::EndDisabled();
    static const int days[] = {1, 3, 7, 30}; int pick = 1; for (int i = 0; i < 4; i++) if (days[i] == a.tempDays) pick = i;
    ImGui::SameLine(0, 22 * S); ImGui::AlignTextToFramePadding(); Text("Keep temporary files from the last", kMuted); ImGui::SameLine(); ImGui::SetNextItemWidth(110 * S); ImGui::BeginDisabled(a.busy);
    if (ImGui::Combo("##days", &pick, "1 day\0" "3 days\0" "7 days\0" "30 days\0")) { a.tempDays = days[pick]; for (auto& g : a.junk) SetAge(g, a.tempDays); a.ScanJunkOnly(); } ImGui::EndDisabled();
    std::string section;
    for (size_t k = 0; k < a.junk.size();) {
        section = a.junk[k].section; size_t e = k; uint64_t sum = 0; bool all = true, any = false;
        for (; e < a.junk.size() && a.junk[e].section == section; e++) { auto& g = a.junk[e]; sum += g.size; if (g.size && !(g.needsAdmin && !a.admin) && !g.bin) { any = true; all &= g.picked; } }
        ImGui::PushID(section.c_str()); ImGui::Dummy({0, 2 * S}); Text(section.c_str(), kText, bold, 18); if (any) { ImGui::SameLine(0, 14 * S); if (Link(all ? "Untick all" : "Tick all")) for (size_t i = k; i < e; i++) if (!a.junk[i].bin) a.junk[i].picked = !all; }
        auto st = Bytes(sum); ImGui::SameLine(); Right(ImGui::CalcTextSize(st.c_str()).x + 20 * S); Text(st.c_str(), kMuted);
        BeginCard("junk"); bool first = true;
        for (; k < e; k++) { auto& g = a.junk[k];
            ImGui::PushID(g.id.c_str()); if (!first) ImGui::Separator(); first = false; bool locked = g.needsAdmin && !a.admin; ImGui::BeginDisabled(locked || !g.size || a.busy);
            bool show = g.picked && !locked && g.size; float y = ImGui::GetCursorPosY(); ImGui::SetCursorPosY(y + 10 * S); if (Check("c", &show)) g.picked = show; ImGui::EndDisabled(); ImGui::SetCursorPos({ImGui::GetCursorStartPos().x + 38 * S, y});
            ImGui::BeginGroup(); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S)); Text(g.name.c_str(), kText, bold); if (g.open && g.size) { ImGui::SameLine(); Text((g.closeName + " is open").c_str(), kAmber, nullptr, 14); }
            Text(Fit(g.about, ImGui::GetContentRegionAvail().x - 160 * S).c_str(), kMuted, nullptr, 15); ImGui::PopStyleVar(); ImGui::EndGroup();
            ImGui::SameLine(); auto v = g.size ? Bytes(g.size) : locked ? std::string("Needs administrator") : std::string("Clean"); ImGui::PushFont(bold); float vw = ImGui::CalcTextSize(v.c_str()).x; ImGui::PopFont(); Right(vw); ImGui::SetCursorPosY(y + 11 * S); Text(v.c_str(), g.size ? kText : locked ? kMuted : kGreen, bold); ImGui::SetCursorPosY(y + 48 * S); ImGui::PopID(); }
        ImGui::Dummy({0, 0}); EndCard(); ImGui::PopID();
    }
}
static void Drop(App& a, std::vector<std::wstring> gone) {   // forget files that have moved
    std::sort(gone.begin(), gone.end()); auto out = [&](const auto& f) { return std::binary_search(gone.begin(), gone.end(), f.path); };
    std::erase_if(a.files.big, out); std::erase_if(a.downloads, out); std::erase_if(a.shortcuts, out); for (auto& c : a.files.copies) std::erase_if(c, out); std::erase_if(a.files.copies, [](auto& c) { return c.size() < 2; });
}
static std::vector<std::string> Names(const std::vector<std::wstring>& v) { std::vector<std::string> o; for (auto& x : v) { if (o.size() >= 300) break; o.push_back(U8(x)); } return o; }
static uint64_t SizeOf(const std::vector<std::pair<std::wstring, uint64_t>>& v, const std::vector<std::wstring>& gone) { uint64_t n = 0; for (auto& [p, s] : v) if (std::find(gone.begin(), gone.end(), p) != gone.end()) n += s; return n; }
using Picked = std::vector<std::pair<std::wstring, uint64_t>>;
static std::vector<std::wstring> Paths(const Picked& v) { std::vector<std::wstring> o; for (auto& x : v) o.push_back(x.first); return o; }
static void AskRecycle(App& a, Picked v, uint64_t size) {
    std::string t; for (size_t i = 0; i < v.size() && i < 6; i++) t += "•  " + U8(PathFindFileNameW(v[i].first.c_str())) + "\n";
    if (v.size() > 6) t += "and " + Count(v.size() - 6) + " more\n";
    a.ask = Confirm{"Move " + Plural(v.size(), "file") + " to the Recycle Bin?", t + "\nYou can restore them from there. The " + Bytes(size) + " is freed once you empty the bin.", "Move to Recycle Bin", false, [&a, v] {
        a.Start("Moving files", [&a, v](std::stop_token) {
            auto gone = Recycle(Paths(v), a.wnd); std::lock_guard l(a.m); if (!gone.empty()) a.Log({0, "Moved to Recycle Bin", Plural(gone.size(), "file"), SizeOf(v, gone), gone.size(), v.size() - gone.size(), "", Names(gone)});
            bool none = gone.empty(), some = gone.size() < v.size(); auto n = gone.size(); Drop(a, std::move(gone)); a.Say(none ? "Nothing was moved." : "Moved " + Plural(n, "file") + " to the Recycle Bin." + (some ? " The rest were in use or protected." : ""), none); }); }};
}
static void MoveTo(App& a, Picked v) {
    a.Start("Moving files", [&a, v](std::stop_token) {
        auto to = PickFolder(a.wnd); if (to.empty()) return;
        auto gone = MoveFiles(Paths(v), to, a.wnd); std::lock_guard l(a.m); if (!gone.empty()) a.Log({0, "Moved", Plural(gone.size(), "file"), SizeOf(v, gone), gone.size(), v.size() - gone.size(), "to " + U8(to), Names(gone)});
        bool none = gone.empty(); auto n = gone.size(); Drop(a, std::move(gone)); a.Say(none ? "Nothing was moved." : "Moved " + Plural(n, "file") + " to " + U8(to) + ".", none); });
}
static void Footer(App& a, const Picked& pick, bool move) {
    uint64_t size = 0; for (auto& p : pick) size += p.second;
    ImGui::BeginDisabled(pick.empty() || a.busy); if (Button((pick.empty() ? std::string("Move to Recycle Bin") : "Move " + Plural(pick.size(), "file") + " (" + Bytes(size) + ") to Recycle Bin").append("###move").c_str())) AskRecycle(a, pick, size);
    if (move) { ImGui::SameLine(); if (Button("Move to another folder…", false)) MoveTo(a, pick); } ImGui::EndDisabled();
}
static void FileRow(App& a, BigFile& f, bool lock) {
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::BeginDisabled(a.busy || lock); Check("c", &f.picked); ImGui::EndDisabled(); if (lock && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("One copy always stays");
    ImGui::TableNextColumn(); float w = ImGui::GetContentRegionAvail().x; ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0)); Text(Fit(U8(PathFindFileNameW(f.path.c_str())), w).c_str()); auto dir = U8(f.path.substr(0, f.path.rfind(L'\\')));
    ImGui::PushFont(nullptr, 14); auto dt = Fit(dir, w); ImGui::PopFont(); Text(dt.c_str(), kMuted, nullptr, 14); ImGui::PopStyleVar();
    ImGui::TableNextColumn(); Text(Bytes(f.size).c_str(), kText, bold); ImGui::TableNextColumn(); Text(Ago(f.changed).c_str(), kMuted); ImGui::TableNextColumn(); if (Link("Show")) ShowInFolder(f.path);
}
static float ListHeight(float foot = 54) { return std::max(220 * S, ImGui::GetContentRegionAvail().y - foot * S); }
static void FileList(App& a, std::vector<BigFile>& v, bool sizes) {
    static char find[80]; static int type = 0, size = 1, age = 0; float w = (ImGui::GetContentRegionAvail().x - 3 * 10 * S) / 4;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * S, 10 * S)); ImGui::SetNextItemWidth(w); ImGui::InputTextWithHint("##find", "Search names", find, sizeof find); ImGui::SameLine(); ImGui::SetNextItemWidth(w); ImGui::Combo("##type", &type, "All types\0Videos\0Pictures\0Music\0Archives\0Installers\0Documents\0Other\0");
    static const uint64_t mb[] = {10, 50, 100, 500, 1024}; static const int days[] = {0, 183, 365, 730}, dl[] = {30, 90, 183, 365};
    ImGui::SameLine(); ImGui::SetNextItemWidth(w); if (sizes) { ImGui::Combo("##size", &size, "Over 10 MB\0Over 50 MB\0Over 100 MB\0Over 500 MB\0Over 1 GB\0"); ImGui::SameLine(); }
    ImGui::SetNextItemWidth(w); ImGui::Combo("##age", &age, sizes ? "Any age\0Unchanged 6 months\0Unchanged 1 year\0Unchanged 2 years\0" : "Over 30 days old\0Over 3 months old\0Over 6 months old\0Over 1 year old\0"); ImGui::PopStyleVar();
    auto q = Lower(W(find)); std::vector<int> ix; for (int i = 0; i < (int)v.size(); i++) { auto& f = v[i]; if ((type && f.kind != type - 1) || (sizes && f.size < mb[size] << 20) || DaysSince(f.changed) < (sizes ? days : dl)[age] || (!q.empty() && Lower(PathFindFileNameW(f.path.c_str())).find(q) == std::wstring::npos)) continue; ix.push_back(i); }
    if (ix.empty()) Text(v.empty() ? "Nothing found here." : "No files match these filters.", kMuted);
    else if (Table("list", {{"##", 26}, {"File", 0}, {"Size", 80}, {"Last changed", 120}, {"##s", 50}}, ListHeight())) { ImGuiListClipper c; c.Begin((int)ix.size()); while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; i++) { ImGui::PushID(ix[i]); FileRow(a, v[ix[i]], false); ImGui::PopID(); } ImGui::EndTable(); }
    Picked pick; for (int i : ix) if (v[i].picked) pick.push_back({v[i].path, v[i].size});   // hidden files are never included
    Footer(a, pick, true); ImGui::SameLine(0, 18 * S); ImGui::BeginDisabled(a.busy || ix.empty()); bool all = !ix.empty() && pick.size() == ix.size(); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S); if (Link(all ? "Untick all" : "Tick all shown")) for (int i : ix) v[i].picked = !all; ImGui::EndDisabled();
}
static void Copies(App& a) {
    if (a.files.copies.empty()) { Text("No copies found among your videos, pictures, music, documents and archives over 1 MB.", kMuted); return; }
    uint64_t extra = 0; for (auto& c : a.files.copies) extra += c[0].size * (c.size() - 1); Text((Bytes(extra) + " in extra copies. One of each always stays.").c_str(), kMuted); ImGui::SameLine(); Right(ImGui::CalcTextSize("Tick newer copies").x);
    ImGui::BeginDisabled(a.busy); if (Link("Tick newer copies")) for (auto& c : a.files.copies) for (size_t i = 0; i < c.size(); i++) c[i].picked = i > 0; ImGui::EndDisabled();
    if (Table("copies", {{"##", 26}, {"Identical files", 0}, {"Size", 80}, {"Last changed", 120}, {"##s", 50}}, ListHeight())) {
        ImGuiListClipper k; std::vector<std::pair<int, int>> rows; for (int g = 0; g < (int)a.files.copies.size(); g++) for (int i = 0; i < (int)a.files.copies[g].size(); i++) rows.push_back({g, i});
        k.Begin((int)rows.size()); while (k.Step()) for (int r = k.DisplayStart; r < k.DisplayEnd; r++) { auto [g, i] = rows[r]; auto& c = a.files.copies[g]; size_t left = 0; for (auto& f : c) left += !f.picked; ImGui::PushID(r); FileRow(a, c[i], !c[i].picked && left == 1); if (g % 2) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, kUp); ImGui::PopID(); }
        ImGui::EndTable(); }
    Picked pick; for (auto& c : a.files.copies) for (auto& f : c) if (f.picked) pick.push_back({f.path, f.size}); Footer(a, pick, false);
}
static void Empties(App& a) {
    if (a.empties.empty()) { Text("No empty folders in Documents, Downloads, Desktop, Pictures, Videos or Music.", kMuted); return; }
    if (Table("empty", {{"##", 26}, {"Empty folder", 0}, {"##s", 50}}, ListHeight())) { ImGuiListClipper c; c.Begin((int)a.empties.size()); while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; i++) { auto& [p, on] = a.empties[i]; ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::BeginDisabled(a.busy); Check("c", &on); ImGui::EndDisabled(); ImGui::TableNextColumn(); Text(Fit(U8(p), ImGui::GetContentRegionAvail().x).c_str()); ImGui::TableNextColumn(); if (Link("Show")) ShowInFolder(p); ImGui::PopID(); } ImGui::EndTable(); }
    std::vector<std::wstring> v; for (auto& [p, on] : a.empties) if (on) v.push_back(p); ImGui::BeginDisabled(a.busy || v.empty());
    if (Button((v.empty() ? std::string("Remove folders") : "Remove " + Plural(v.size(), "folder")).append("###rm").c_str())) a.ask = Confirm{"Remove " + Plural(v.size(), "empty folder") + "?", "Each one is checked again first, and kept if there's anything inside.", "Remove", false, [&a, v] { a.Start("Removing folders", [&a, v](std::stop_token) { std::vector<std::wstring> gone; for (auto& p : v) if (RemoveEmpty(p)) gone.push_back(p);
        std::lock_guard l(a.m); if (!gone.empty()) a.Log({0, "Removed", Plural(gone.size(), "empty folder"), 0, gone.size(), v.size() - gone.size(), "", Names(gone)}); std::erase_if(a.empties, [&](auto& x) { return std::find(gone.begin(), gone.end(), x.first) != gone.end(); }); a.Say("Removed " + Plural(gone.size(), "empty folder") + ".", gone.empty()); }); }};
    ImGui::EndDisabled(); ImGui::SameLine(0, 18 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S); bool all = v.size() == a.empties.size(); if (Link(all ? "Untick all" : "Tick all")) for (auto& x : a.empties) x.second = !all;
}
static void Shortcuts(App& a) {
    if (a.shortcuts.empty()) { Text("No broken shortcuts on your desktop or Start menu.", kMuted); return; }
    if (Table("lnk", {{"##", 26}, {"Shortcut", 0}, {"##s", 50}}, ListHeight())) { int id = 0; for (auto& s : a.shortcuts) { ImGui::PushID(id++); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::BeginDisabled(a.busy); Check("c", &s.picked); ImGui::EndDisabled(); ImGui::TableNextColumn(); float w = ImGui::GetContentRegionAvail().x; auto n = U8(PathFindFileNameW(s.path.c_str())); n.resize(n.size() - 4);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0)); Text(Fit(n, w).c_str(), kText, bold); ImGui::PushFont(nullptr, 14); auto t = Fit("Missing: " + U8(s.target), w); ImGui::PopFont(); Text(t.c_str(), kMuted, nullptr, 14); ImGui::PopStyleVar(); ImGui::TableNextColumn(); if (Link("Show")) ShowInFolder(s.path); ImGui::PopID(); } ImGui::EndTable(); }
    Picked pick; for (auto& s : a.shortcuts) if (s.picked) pick.push_back({s.path, 0}); Footer(a, pick, false);
}
static void Folders(App& a) {
    if (!a.foldersDone) { Text(a.busy ? "Still measuring every folder. This can take a minute or two." : "Scan again to measure your folders.", kMuted); return; }
    if (a.inside.empty()) a.inside = a.drives.empty() ? L"C:" : a.drives[0].root.substr(0, 2);
    // Where you are, with each part clickable
    for (size_t at = 0, n = 0; at != std::wstring::npos; n++) { auto e = a.inside.find(L'\\', at); auto part = U8(a.inside.substr(at, e == std::wstring::npos ? e : e - at)); if (n) { ImGui::SameLine(0, 8 * S); Text("›", kMuted); ImGui::SameLine(0, 8 * S); }
        ImGui::PushID((int)n); if (e == std::wstring::npos) Text(part.c_str(), kText, bold); else if (Link(part.c_str())) { a.inside.resize(e); ImGui::PopID(); break; } ImGui::PopID(); at = e == std::wstring::npos ? e : e + 1; }
    if (a.drives.size() > 1) for (auto& d : a.drives) { ImGui::SameLine(0, 16 * S); if (Link(("Go to " + U8(d.root.substr(0, 2))).c_str())) a.inside = d.root.substr(0, 2); }
    auto it = a.folders.find(a.inside); if (it == a.folders.end()) { Text("There are no more folders to show in here.", kMuted); return; }
    std::wstring go; if (Table("folders", {{"Folder", 0}, {"Size", 90}, {"##bar", 220}, {"##s", 50}}, std::max(220 * S, ImGui::GetContentRegionAvail().y))) { int id = 0; double top = (double)it->second[0].size;
        for (auto& f : it->second) { if (id >= 100) break; ImGui::PushID(id++); ImGui::TableNextRow(); ImGui::TableNextColumn(); auto name = Fit(U8(f.path.substr(f.path.rfind(L'\\') + 1)), ImGui::GetContentRegionAvail().x); if (a.folders.contains(f.path)) { if (Link(name.c_str())) go = f.path; } else Text(name.c_str());
            ImGui::TableNextColumn(); Text(Bytes(f.size).c_str(), kText, bold); ImGui::TableNextColumn(); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S); Bar(float(f.size / top), kViolet); ImGui::TableNextColumn(); if (Link("Open")) Open(f.path + L"\\"); ImGui::PopID(); } ImGui::EndTable(); }
    if (!go.empty()) a.inside = go;
}
static void Storage(App& a) {
    Heading("Storage", nullptr);
    for (auto& d : a.drives) { ImGui::PushID(U8(d.root).c_str()); float u = 1.f - float(d.free) / float(d.total); Text((d.label + " (" + U8(d.root.substr(0, 2)) + ")").c_str(), kText, bold); ImGui::SameLine(); auto t = Bytes(d.free) + " free of " + Bytes(d.total); Right(ImGui::CalcTextSize(t.c_str()).x); Text(t.c_str(), kMuted); Bar(u, u > .9f ? kRed : kViolet); ImGui::PopID(); }
    if (!a.filesDone) { NeedScan(a, "Scan to find big files and copies in your personal folders."); return; }
    static const char* names[] = {"Big files", "Copies", "Folders", "Old downloads", "Empty folders", "Broken shortcuts"}; a.tab = std::min(a.tab, 5); Tabs(names, 6, &a.tab);
    if (a.tab == 2) { Folders(a); return; }
    if (a.tab == 1) { Copies(a); return; }
    if (a.tab >= 3) { if (!a.extrasDone) Text(a.busy ? "Still looking. This fills in when the scan finishes." : "Scan again to check this.", kMuted); else if (a.tab == 3) FileList(a, a.downloads, false); else if (a.tab == 4) Empties(a); else Shortcuts(a); return; }
    BeginCard("kinds"); Text((Bytes(a.files.bytes) + " in your personal files").c_str(), kText, bold); std::vector<std::pair<double, ImU32>> seg; for (int i = 0; i < KindCount; i++) seg.push_back({(double)a.files.kinds[i], kKinds[i]}); Segments(seg);
    bool first = true; for (int i = 0; i < KindCount; i++) if (a.files.kinds[i]) { auto t = std::string(kKindNames[i]) + "  " + Bytes(a.files.kinds[i]); float w = ImGui::CalcTextSize(t.c_str()).x + 18 * S;
        if (!first) { ImGui::SameLine(0, 22 * S); if (ImGui::GetContentRegionAvail().x < w) ImGui::NewLine(); } first = false; auto p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddRectFilled({p.x, p.y + 6 * S}, {p.x + 11 * S, p.y + 17 * S}, kKinds[i], 3 * S); ImGui::Dummy({12 * S, 0}); ImGui::SameLine(0, 6 * S); Text(t.c_str(), kMuted, nullptr, 15); }
    EndCard();
    FileList(a, a.files.big, true);
}
static void GamesPage(App& a) {
    Heading("Games and apps", "See what takes the most space and what you've stopped using. Uninstalling opens Steam, Epic or Windows, which asks you first.");
    if (!a.gamesDone) { NeedScan(a, "Scan to list your games and apps."); return; }
    static const char* names[] = {"Games", "Apps"}; a.tab = std::min(a.tab, 1); Tabs(names, 2, &a.tab);
    if (a.tab == 0) {
        if (a.games.empty()) { Text("No Steam, Epic or GOG games found.", kMuted); return; }
        if (Table("games", {{"Game", 0}, {"Store", 60}, {"Size", 80}, {"Last played", 150}, {"##u", 80}, {"##f", 30}})) {
            int id = 0; for (auto& g : a.games) { ImGui::PushID(id++); ImGui::TableNextRow(); ImGui::TableNextColumn(); Text(Fit(g.name, ImGui::GetContentRegionAvail().x).c_str(), kText, bold); ImGui::TableNextColumn(); Text(g.store.c_str(), kMuted); ImGui::TableNextColumn(); Text(Bytes(g.size).c_str());
                ImGui::TableNextColumn(); if (Unused(g)) Tag(Ago(g.lastPlayed).c_str(), kAmber); else Text(g.lastPlayed ? Ago(g.lastPlayed).c_str() : g.store == "Steam" ? "Never on this PC" : "Not known", kMuted);
                ImGui::TableNextColumn(); if (Link("Uninstall") && !Open(g.uninstall)) a.Say(g.store + " didn't open. Uninstall it from there or from Windows Settings.", true); ImGui::TableNextColumn(); auto p = ImGui::GetCursorScreenPos(); if (ImGui::InvisibleButton("dir", {22 * S, 22 * S}, ImGuiButtonFlags_EnableNav) && PathIsDirectoryW(g.folder.c_str())) Open(g.folder);
                if (ImGui::IsItemHovered()) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); ImGui::SetTooltip("Open folder"); } ImGui::GetWindowDrawList()->AddText(ui::icon, 17 * S, {p.x, p.y + 3 * S}, ImGui::IsItemHovered() ? kText : kLilac, iFolder); ImGui::PopID(); }
            ImGui::EndTable(); }
    } else {
        ImGui::SameLine(); Right(230 * S); if (Button("Uninstall in Windows Settings", false, 230 * S)) Open(L"ms-settings:appsfeatures");
        if (Table("apps", {{"App", 0}, {"Made by", 220}, {"Size", 90}, {"Installed", 130}})) { ImGuiListClipper c; c.Begin((int)a.programs.size()); while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; i++) { auto& p = a.programs[i]; ImGui::TableNextRow(); ImGui::TableNextColumn(); Text(Fit(p.name, ImGui::GetContentRegionAvail().x).c_str(), kText, bold);
            ImGui::TableNextColumn(); Text(Fit(p.maker, ImGui::GetContentRegionAvail().x).c_str(), kMuted); ImGui::TableNextColumn(); Text(p.size ? Bytes(p.size).c_str() : "Not given", p.size ? kText : kMuted); ImGui::TableNextColumn(); Text(p.days < 0 ? "Not given" : Ago(NowTicks() - p.days * kDay).c_str(), kMuted); } ImGui::EndTable(); }
    }
}
static void Startup(App& a) {
    Heading("Startup", "Fewer apps opening with Windows means a faster start. Turning one off doesn't uninstall it, and you can turn it back on here or in Task Manager.");
    AdminNote(a, "Apps set up for every user need administrator access to change.");
    if (a.startup.empty()) { Text("Nothing opens with Windows.", kMuted); return; }
    if (Table("start", {{"App", 0}, {"##t", 56}})) { int id = 0; for (auto& s : a.startup) { ImGui::PushID(id++); ImGui::TableNextRow(); ImGui::TableNextColumn(); float w = ImGui::GetContentRegionAvail().x; ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0)); Text(Fit(s.name, w).c_str(), s.on ? kText : kMuted, bold); ImGui::PushFont(nullptr, 14); auto c = Fit(s.command, w); ImGui::PopFont(); Text(c.c_str(), kMuted, nullptr, 14); ImGui::PopStyleVar();
        ImGui::TableNextColumn(); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 7 * S); ImGui::BeginDisabled(s.needsAdmin && !a.admin); if (Toggle("t", s.on)) { if (SetStartup(s, !s.on)) { a.Log({0, s.on ? "Turned on" : "Turned off", s.name + " at startup"}); a.Say(s.name + (s.on ? " will open with Windows." : " won't open with Windows any more.")); } else a.Say("Windows didn't allow that change.", true); } ImGui::EndDisabled(); ImGui::PopID(); } ImGui::EndTable(); }
}
static void Boost(App& a) {
    Heading("Boost", "Settings that make a real difference. Each one can be switched back at any time.");
    int left = 0; for (auto& t : a.tweaks) left += t.recommended && !t.on; ImGui::BeginDisabled(!left || a.busy);
    if (Button(left ? "Turn on recommended###rec" : "Recommended settings are on###rec")) { bool ok = true; for (auto& t : a.tweaks) if (t.recommended && !t.on) { bool x = Apply(t, true); ok &= x; if (x) a.Log({0, "Turned on", t.name}); } a.Say(ok ? "Recommended settings are on." : "Some settings couldn't be changed.", !ok); } ImGui::EndDisabled();
    ImGui::SameLine(); static int changed = -1; static double next = 0; if (ImGui::GetTime() > next) { changed = Changed(a.tweaks); next = ImGui::GetTime() + .5; } ImGui::BeginDisabled(changed <= 0); if (Button("Put my settings back", false)) { bool ok = PutBack(a.tweaks); next = 0; a.Log({0, "Put back", "Boost settings"}); a.Say(ok ? "Your settings are back to how they were." : "Some settings need administrator access to put back.", !ok); } ImGui::EndDisabled();
    AdminNote(a, "Hibernation and drive tuning need administrator access."); BeginCard("tweaks"); bool first = true;
    for (auto& t : a.tweaks) { ImGui::PushID(t.id.c_str()); if (!first) ImGui::Separator(); first = false; float y = ImGui::GetCursorPosY(); ImGui::BeginGroup(); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S)); Text(t.name.c_str(), kText, bold); if (t.recommended) { ImGui::SameLine(); Text("Recommended", kLilac, nullptr, 14); }
        static uint64_t hib = HibernateSize(); auto about = t.about + (t.id == "hibernate" && hib && !t.on ? " Frees " + Bytes(hib) + "." : ""); Text(Fit(about, ImGui::GetContentRegionAvail().x - 80 * S).c_str(), kMuted, nullptr, 15); ImGui::PopStyleVar(); ImGui::EndGroup();
        ImGui::SameLine(); Right(46 * S); ImGui::SetCursorPosY(y + 10 * S); ImGui::BeginDisabled((t.needsAdmin && !a.admin) || a.busy); if (Toggle("t", t.on)) { if (Apply(t, !t.on)) a.Log({0, t.on ? "Turned on" : "Turned off", t.name}); else a.Say("Windows didn't allow that change.", true); } ImGui::EndDisabled(); ImGui::SetCursorPosY(y + 50 * S); ImGui::PopID(); }
    ImGui::Dummy({0, 0}); EndCard();
    BeginCard("tools"); auto tool = [&](const char* n, const char* d, const char* b, bool adm, std::function<void()> f) { ImGui::PushID(n); float y = ImGui::GetCursorPosY(); ImGui::BeginGroup(); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S)); Text(n, kText, bold); Text(d, kMuted, nullptr, 15); ImGui::PopStyleVar(); ImGui::EndGroup(); ImGui::SameLine(); Right(110 * S); ImGui::SetCursorPosY(y + 2 * S); ImGui::BeginDisabled(a.busy || (adm && !a.admin)); if (Button(b, false, 110 * S)) f(); ImGui::EndDisabled(); ImGui::PopID(); };
    tool("Tune the Windows drive", "Uses Windows' own tool: trims SSDs and defragments hard drives.", "Tune", true, [&a] { a.Start("Tuning the drive", [&a](std::stop_token) { bool ok = RunHidden(L"defrag.exe", Env(L"SystemDrive") + L" /O"); std::lock_guard l(a.m); a.Say(ok ? "Your Windows drive is tuned." : "Windows couldn't tune the drive.", !ok); }); });
    ImGui::Separator(); tool("Clear the internet address cache", "Can fix websites that won't load. Safe to do at any time.", "Clear", false, [&a] { bool ok = RunHidden(L"ipconfig.exe", L"/flushdns"); a.Say(ok ? "Address cache cleared." : "Windows couldn't clear it.", !ok); }); EndCard();
}

static void SystemPage(App& a) {
    if (a.info.empty()) a.info = SystemInfo();
    static double next = 0; if (ImGui::GetTime() > next) { next = ImGui::GetTime() + 2; a.busiest = TopMemory(); for (auto& c : a.info) for (auto& r : c.rows) if (r.first == "On for") r.second = Uptime(); }
    float top = ImGui::GetCursorPosY(); Heading("System info", nullptr); float below = ImGui::GetCursorPosY(); ImGui::SetCursorPosY(top); Right(130 * S); if (Button("Copy details", false, 130 * S)) { ImGui::SetClipboardText(InfoText(a.info).c_str()); a.Say("Copied. Your name, PC name and serial numbers aren't included."); }
    ImGui::SetCursorPosY(below);
    float gap = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - gap) / 2;
    for (int col = 0; col < 2; col++) { if (col) ImGui::SameLine(); ImGui::BeginGroup();
        for (auto& c : a.info) if (c.column == col) { BeginCard(c.title.c_str(), w); Text(c.title.c_str(), kText, bold, 18); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 6 * S));
            for (auto& [k, v] : c.rows) { Text(k.c_str(), kMuted); ImGui::SameLine(130 * S); Text(Fit(v, ImGui::GetContentRegionAvail().x).c_str()); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", v.c_str()); } ImGui::PopStyleVar(); EndCard(); }
        if (!col && !a.busiest.empty()) { BeginCard("busy", w); Text("Using the most memory now", kText, bold, 18); for (auto& b : a.busiest) { Text(Fit(b.name + (b.count > 1 ? " (" + std::to_string(b.count) + ")" : ""), ImGui::GetContentRegionAvail().x - 90 * S).c_str()); auto t = Bytes(b.memory); ImGui::SameLine(); Right(ImGui::CalcTextSize(t.c_str()).x); Text(t.c_str(), kMuted); Bar(float(b.memory) / float(a.busiest[0].memory), kViolet, 5); } EndCard(); }
        ImGui::EndGroup(); }
}
static std::string When(uint64_t t, bool day) { FILETIME f{(DWORD)t, (DWORD)(t >> 32)}; SYSTEMTIME u, l; FileTimeToSystemTime(&f, &u); SystemTimeToTzSpecificLocalTime(nullptr, &u, &l); wchar_t b[80]; if (day) GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &l, L"dddd d MMMM yyyy", b, 80, nullptr); else GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &l, nullptr, b, 80); return U8(b); }
static void Logs(App& a) {
    Heading("Logs", "What Nightsweep has cleared, moved and changed. This stays on your PC."); auto& h = a.history.entries;
    if (h.empty()) { BeginCard("none"); Text("Nothing yet. Clean-ups, moved files and changed settings will show up here.", kMuted); EndCard(); return; }
    uint64_t freed = 0, files = 0; for (auto& e : h) if (e.action == "Cleared") { freed += e.bytes; files += e.files; }
    Text((Bytes(freed) + " cleared").c_str(), kText, head, 24); ImGui::SameLine(0, 14 * S); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6 * S); Text(("from " + Plural(files, "file") + " so far").c_str(), kMuted);
    ImGui::SameLine(); Right(238 * S); float by = ImGui::GetCursorPosY() - 6 * S; ImGui::SetCursorPosY(by); if (Button("Open log file", false)) Open(a.history.File()); ImGui::SameLine(); ImGui::SetCursorPosY(by); ImGui::BeginDisabled(a.busy); if (Button("Clear logs", false)) a.ask = Confirm{"Clear the logs?", "This deletes the list of what was cleaned. It doesn't affect your files.", "Clear logs", true, [&a] { a.Say(a.history.Clear() ? "Logs cleared." : "The log file couldn't be deleted."); }}; ImGui::EndDisabled();
    static uint64_t open = 0; std::string day; bool in = false; int id = 0;
    for (auto& e : h) { if (id >= 200) break; auto d = When(e.when, true); if (d != day) { if (in) EndCard(); day = d; Text(d.c_str(), kText, bold, 18); BeginCard(("d" + d).c_str()); in = true; } else ImGui::Separator();
        ImGui::PushID(id++); float y = ImGui::GetCursorPosY(); Text(When(e.when, false).c_str(), kMuted); ImGui::SameLine(80 * S); ImGui::BeginGroup(); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * S, 2 * S)); Text((e.what).c_str(), kText, bold);
        std::string t = e.action; if (e.action == "Cleared") t += " " + Plural(e.files, "file"); if (e.skipped) t += ", " + Count(e.skipped) + " skipped"; if (!e.note.empty()) t += (e.action == "Skipped" ? ": " : " ") + e.note; Text(Fit(t, ImGui::GetContentRegionAvail().x - 190 * S).c_str(), e.action == "Skipped" ? kAmber : kMuted, nullptr, 15); ImGui::PopStyleVar(); ImGui::EndGroup();
        ImGui::SameLine(); auto v = e.bytes ? Bytes(e.bytes) : std::string(); ImGui::PushFont(bold); float vw = ImGui::CalcTextSize(v.c_str()).x; ImGui::PopFont(); Right(90 * S + vw); ImGui::SetCursorPosY(y + 8 * S); Text(v.c_str(), kText, bold); if (!e.paths.empty()) { ImGui::SameLine(); Right(68 * S); ImGui::SetCursorPosY(y + 8 * S); bool o = open == e.when + id; if (Link(o ? "Hide files" : "Files")) open = o ? 0 : e.when + id; }
        ImGui::SetCursorPosY(y + 46 * S); if (open == e.when + id && !e.paths.empty()) { ImGui::PushStyleColor(ImGuiCol_ChildBg, kBg); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 10 * S)); ImGui::BeginChild("paths", {0, std::min(190.f, 26.f * e.paths.size() + 24) * S}, ImGuiChildFlags_AlwaysUseWindowPadding); ImGui::PopStyleVar(); ImGui::PopStyleColor(); ImGui::PushFont(nullptr, 14); ImGuiListClipper c; c.Begin((int)e.paths.size()); while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; i++) Text(Fit(e.paths[i], ImGui::GetContentRegionAvail().x).c_str(), kMuted, nullptr, 14); ImGui::PopFont();
            if (e.files > e.paths.size()) Text(("and " + Count(e.files - e.paths.size()) + " more").c_str(), kMuted, nullptr, 14); ImGui::EndChild(); } else ImGui::Dummy({0, 0});
        ImGui::PopID(); }
    if (in) EndCard();
}
static float gDragRight = 0, gDragH = 0;
bool WindowButtonsHit(POINT p) { return p.y >= 0 && p.y < gDragH && p.x < gDragRight; }
static void TitleButtons(App& a, float W) {
    const char* g[] = {"\xEE\xA4\xA1", IsZoomed(a.wnd) ? "\xEE\xA4\xA3" : "\xEE\xA4\xA2", "\xEE\xA2\xBB"}; const char* id[] = {"Minimise", "Maximise", "Close"}; float w = 46 * S, h = 36 * S; gDragRight = W - 3 * w; gDragH = h;
    for (int i = 0; i < 3; i++) { ImGui::SetCursorPos({W - (3 - i) * w, 0}); auto p = ImGui::GetCursorScreenPos(); if (ImGui::InvisibleButton(id[i], {w, h})) { if (i == 0) ShowWindow(a.wnd, SW_MINIMIZE); if (i == 1) ShowWindow(a.wnd, IsZoomed(a.wnd) ? SW_RESTORE : SW_MAXIMIZE); if (i == 2) PostMessageW(a.wnd, WM_CLOSE, 0, 0); }
        bool hv = ImGui::IsItemHovered(); auto* d = ImGui::GetWindowDrawList(); if (hv) d->AddRectFilled(p, {p.x + w, p.y + h}, i == 2 ? Hex(0xB3263A) : kUp); d->AddText(icon, 11 * S, {p.x + w / 2 - 5.5f * S, p.y + h / 2 - 5.5f * S}, hv ? kText : kMuted, g[i]); }
}
void App::Draw() {
    std::lock_guard l(m); auto* vp = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(vp->Pos); ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus); float side = 226 * S;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kSide); ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 22 * S)); ImGui::BeginChild("side", {side, 0}, ImGuiChildFlags_AlwaysUseWindowPadding); ImGui::PopStyleVar(2); ImGui::PopStyleColor();
    { auto p = ImGui::GetCursorScreenPos(); auto* d = ImGui::GetWindowDrawList(); ImVec2 c(p.x + 21 * S, p.y + 13 * S); d->AddCircleFilled(c, 13 * S, kViolet, 32); d->AddCircleFilled({c.x + 6 * S, c.y - 4 * S}, 10.5f * S, kSide, 32); d->AddText(head, 22 * S, {p.x + 44 * S, p.y}, kText, "Nightsweep"); ImGui::Dummy({0, 40 * S}); }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * S)); struct N { int p; const char *g, *n; }; static const N nav[] = {{0, iHome, "Overview"}, {6, iInfo, "System info"}, {1, iClean, "Clean-up"}, {2, iDisk, "Storage"}, {3, iGame, "Games and apps"}, {4, iPower, "Startup"}, {5, iBoost, "Boost"}, {7, iLog, "Logs"}};
    auto js = Bytes(JunkSize(*this, false)); static int tabs[8]; for (auto& i : nav) if (NavItem(i.g, i.n, page == i.p, i.p == 1 && junkDone ? js.c_str() : nullptr) && page != i.p) { tabs[page] = tab; page = i.p; tab = tabs[page]; }
    ImGui::PopStyleVar(); ImGui::SetCursorPosY(ImGui::GetWindowHeight() - (busy ? 86 : 48) * S);
    if (busy) { Text(jobName.c_str(), kText, bold, 15); Text(jobName == "Cleaning" ? (Bytes(freed) + " cleared").c_str() : (Count(prog.files) + " files").c_str(), kMuted, nullptr, 14); animating = true; }
    else Text(admin ? "Running as administrator" : "Running as a normal user", kMuted, nullptr, 14);
    ImGui::EndChild(); ImGui::SameLine(0, 0);

    float w = vp->Size.x - side; ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30 * S, 40 * S)); ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0); ImGui::PushID(page); ImGui::BeginChild("page", {w, 0}, ImGuiChildFlags_AlwaysUseWindowPadding); ImGui::PopStyleVar(2);
    float in = Ease(ImGui::GetID("in"), 1); static int last = -1; static double since = 0; if (last != page) { last = page; since = ImGui::GetTime(); } in = std::min(1.f, float(ImGui::GetTime() - since) / .18f); if (in < 1) animating = true;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, .2f + .8f * in); switch (page) { case 0: Home(*this); break; case 1: Clean(*this); break; case 2: Storage(*this); break; case 3: GamesPage(*this); break; case 4: Startup(*this); break; case 6: SystemPage(*this); break; case 7: Logs(*this); break; default: Boost(*this); } ImGui::PopStyleVar(); ImGui::EndChild(); ImGui::PopID();

    // The title bar sits in its own layer, so its buttons stay above the page.
    ImGui::SetCursorPos({0, 0}); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0)); ImGui::SetCursorPos({vp->Size.x - 138 * S, 0}); ImGui::BeginChild("bar", {138 * S, 36 * S}); TitleButtons(*this, 138 * S); gDragRight = vp->Size.x - 138 * S; ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::End();

    if (ask && !ImGui::IsPopupOpen("ask")) ImGui::OpenPopup("ask");
    ImGui::SetNextWindowPos(vp->GetCenter(), 0, {.5f, .5f}); ImGui::SetNextWindowSize({480 * S, 0}); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26 * S, 24 * S)); ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12 * S);
    if (ImGui::BeginPopupModal("ask", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) { if (ask) { ImGui::PushTextWrapPos(0); Text(ask->title.c_str(), kText, head, 24); ImGui::PopTextWrapPos(); Wrapped(ask->text.c_str()); ImGui::Dummy({0, 4 * S}); bool yes = ask->danger ? Danger(ask->button.c_str()) : Button(ask->button.c_str()); ImGui::SameLine(); bool no = Button("Cancel", false) || ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (yes || no) { auto f = ask->yes; ask.reset(); ImGui::CloseCurrentPopup(); if (yes) f(); } } else ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
    ImGui::PopStyleVar(2);
    if (ImGui::GetTime() < toastUntil) { auto* d = ImGui::GetForegroundDrawList(); float tw = std::min(620 * S, body->CalcTextSizeA(17 * S, FLT_MAX, 0, toast.c_str()).x); auto ts = body->CalcTextSizeA(17 * S, FLT_MAX, tw + 1, toast.c_str()); float k = Ease(ImHashStr("toast"), 1); (void)k; ImVec2 p(vp->Size.x - ts.x - 70 * S, vp->Size.y - ts.y - 48 * S);
        d->AddRectFilled(p, {p.x + ts.x + 44 * S, p.y + ts.y + 26 * S}, toastBad ? Hex(0x4A1720) : Hex(0x2C1A58), 9 * S); d->AddText(body, 17 * S, {p.x + 22 * S, p.y + 13 * S}, kText, toast.c_str(), nullptr, tw + 1); }
}
