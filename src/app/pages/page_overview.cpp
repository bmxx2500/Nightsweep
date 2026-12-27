// The first page: free space, live processor and memory graphs, and what the scan found.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

struct Tip {
    const char* glyph;
    std::string text, button;
    std::function<void()> go;
};

// Things worth doing now, most useful first
static std::vector<Tip> Tips(App& a) {
    std::vector<Tip> t;
    static double next = 0;
    static bool restart = false;
    if (ImGui::GetTime() >= next) {
        next = ImGui::GetTime() + 60;
        restart = RestartNeeded();
    }
    for (auto& d : a.drives)
        if (d.total && d.free < d.total / 10)
            t.push_back({iDisk, U8(d.root.substr(0, 2)) + " is nearly full. " + Bytes(d.free) + " is left.",
                         "Find space", [&a] { a.page = 2, a.tab = 0; }});
    if (restart)
        t.push_back({iPower, "Windows needs a restart to finish updating.", "Open Windows Update",
                     [] { Open(L"ms-settings:windowsupdate"); }});
    else if (auto days = GetTickCount64() / 86'400'000; days >= 5)
        t.push_back(
            {iPower, "Your PC has been on for " + Plural(days, "day") + ". A restart can speed it up.", "", {}});
    for (auto& g : a.junk)
        if (g.bin && g.size > (1ull << 30))
            t.push_back({iClean, "Your Recycle Bin is holding " + Bytes(g.size) + ".", "Look inside",
                         [] { Open(L"shell:RecycleBinFolder"); }});
    int on = 0;
    for (auto& s : a.startup) on += s.on;
    if (on > 6)
        t.push_back({iPower, Count(on) + " apps open with Windows, which slows down starting up.", "Choose apps",
                     [&a] { a.page = 4; }});
    if (t.size() > 3) t.resize(3);
    return t;
}

void Home(App& a) {
    uint64_t junk = JunkSize(a, false), idle = 0;
    int unused = 0, on = 0;
    for (auto& g : a.games)
        if (Unused(g)) {
            unused++;
            idle += g.size;
        }
    for (auto& s : a.startup) on += s.on;
    uint64_t copies = 0;
    for (auto& c : a.files.copies) copies += c[0].size * (c.size() - 1);
    const Drive* sys = nullptr;
    for (auto& d : a.drives)
        if (d.system) sys = &d;
    BeginCard("hero");
    float used = sys && sys->total ? 1.f - float(sys->free) / float(sys->total) : 0;
    auto freeText = sys ? Bytes(sys->free) : std::string("?");
    Ring("ring", 92, used, a.busy, a.busy ? Count(a.prog.files).c_str() : freeText.c_str(),
         a.busy ? "files checked" : "free on Windows drive");
    ImGui::SameLine(0, 34 * S);
    ImGui::BeginGroup();
    ImGui::Dummy({0, 14 * S});
    ImGui::PushTextWrapPos(0);
    if (a.busy) {
        Text(a.jobName.c_str(), kText, head, 32);
        Text("Nothing is changed or deleted during a scan. You can keep using your PC.", kMuted);
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0, 6 * S});
        if (Button("Stop", false)) a.job.request_stop();
    } else if (!a.junkDone) {
        Text("Find out what's filling up your PC", kText, head, 32);
        Text("Checks for junk, big files, copies and games you've stopped playing. You choose what goes.", kMuted);
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0, 6 * S});
        if (Button("Scan my PC")) a.ScanAll();
    } else {
        Text((Bytes(junk) + " of junk to clear").c_str(), kText, head, 32);
        Text(idle ? (Bytes(idle) + " more is in games you haven't played for 3 months.").c_str()
                  : "Review it first. Nothing goes until you say so.",
             kMuted);
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0, 6 * S});
        if (Button("Review and clean")) a.page = 1;
        ImGui::SameLine();
        if (Button("Scan again", false)) a.ScanAll();
    }
    ImGui::EndGroup();
    EndCard();

    if (auto tips = Tips(a); !tips.empty()) {
        BeginCard("tips");
        Text("Worth doing", kText, bold, 18);
        for (auto& t : tips) {
            ImGui::PushID(t.text.c_str());
            Icon(t.glyph, kAmber, 16);
            ImGui::SameLine();
            Text(t.text.c_str());
            if (!t.button.empty()) {
                ImGui::SameLine();
                Right(ImGui::CalcTextSize(t.button.c_str()).x);
                if (Link(t.button.c_str())) t.go();
            }
            ImGui::PopID();
        }
        EndCard();
    }

    float gap = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - gap) / 2, h = 148 * S;
    char b[64];
    BeginCard("cpu", w, h);
    Text("Processor", kMuted);
    ImGui::SameLine();
    snprintf(b, sizeof b, "%.0f%%", a.cpu[(a.at + 59) % 60] * 100);
    Right(ImGui::CalcTextSize(b).x);
    Text(b, kText, bold);
    Graph(a.cpu, 60, a.at, ImGui::GetContentRegionAvail(), kViolet);
    EndCard();
    ImGui::SameLine();
    BeginCard("mem", w, h);
    Text("Memory", kMuted);
    ImGui::SameLine();
    auto mt = Bytes(a.memUsed) + " of " + Bytes(a.memTotal);
    Right(ImGui::CalcTextSize(mt.c_str()).x);
    Text(mt.c_str(), kText, bold);
    Graph(a.mem, 60, a.at, ImGui::GetContentRegionAvail(), Hex(0xD15ADB));
    EndCard();

    BeginCard("found");
    auto row = [&](const char* glyph, const std::string& t, const std::string& v, int page, int tab) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float rw = ImGui::GetContentRegionAvail().x;
        ImGui::PushID(page * 10 + tab);
        if (ImGui::InvisibleButton("row", {rw, 40 * S}, ImGuiButtonFlags_EnableNav)) {
            a.page = page;
            a.tab = tab;
        }
        float k = Ease(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18);
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        auto* d = ImGui::GetWindowDrawList();
        d->AddRectFilled({p.x - 10 * S, p.y}, {p.x + rw + 10 * S, p.y + 40 * S}, Mix(kPanel, kUp, k), 8 * S);
        d->AddText(ui::icon, 18 * S, {p.x, p.y + 11 * S}, kLilac, glyph);
        d->AddText({p.x + 34 * S, p.y + 9 * S}, kText, t.c_str());
        auto vs = bold->CalcTextSizeA(17 * S, FLT_MAX, 0, v.c_str());
        d->AddText(bold, 17 * S, {p.x + rw - vs.x, p.y + 9 * S}, kText, v.c_str());
        ImGui::PopID();
    };
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * S));
    row(iGame, "Games not played for 3 months", a.gamesDone ? Count(unused) : "Not checked", 3, 0);
    row(iDisk, "Copies of files you already have", a.filesDone ? Bytes(copies) : "Not checked", 2, 1);
    row(iPower, "Apps that open when your PC starts", Count(on), 4, 0);
    ImGui::PopStyleVar();
    EndCard();
}
