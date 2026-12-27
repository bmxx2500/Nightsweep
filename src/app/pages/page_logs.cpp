// The history of what was cleaned, moved and changed.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

static std::string When(uint64_t t, bool day) {
    FILETIME f{(DWORD)t, (DWORD)(t >> 32)};
    SYSTEMTIME u, l;
    FileTimeToSystemTime(&f, &u);
    SystemTimeToTzSpecificLocalTime(nullptr, &u, &l);
    wchar_t b[80];
    if (day)
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &l, L"dddd d MMMM yyyy", b, 80, nullptr);
    else
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &l, nullptr, b, 80);
    return U8(b);
}

void Logs(App& a) {
    float top = ImGui::GetCursorPosY();
    Right(180 * S);
    if (Button("Open Recycle Bin", false, 180 * S)) Open(L"shell:RecycleBinFolder");
    ImGui::SetCursorPosY(top);
    Heading("Logs", "What Nightsweep has cleared, moved and changed. This stays on your PC.");
    auto& h = a.history.entries;
    if (h.empty()) {
        BeginCard("none");
        Text("Nothing yet. Clean-ups, moved files and changed settings will show up here.", kMuted);
        EndCard();
        return;
    }
    uint64_t freed = 0, files = 0;
    for (auto& e : h)
        if (e.action == "Cleared") {
            freed += e.bytes;
            files += e.files;
        }
    Text((Bytes(freed) + " cleared").c_str(), kText, head, 24);
    ImGui::SameLine(0, 14 * S);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6 * S);
    Text(("from " + Plural(files, "file") + " so far").c_str(), kMuted);
    ImGui::SameLine();
    Right(238 * S);
    float by = ImGui::GetCursorPosY() - 6 * S;
    ImGui::SetCursorPosY(by);
    if (Button("Open log file", false)) Open(a.history.File());
    ImGui::SameLine();
    ImGui::SetCursorPosY(by);
    ImGui::BeginDisabled(a.busy);
    if (Button("Clear logs", false))
        a.ask = Confirm{"Clear the logs?", "This deletes the list of what was cleaned. It doesn't affect your files.",
                        "Clear logs", true,
                        [&a] { a.Say(a.history.Clear() ? "Logs cleared." : "The log file couldn't be deleted."); }};
    ImGui::EndDisabled();
    static uint64_t open = 0;
    std::string day;
    bool in = false;
    int id = 0;
    for (auto& e : h) {
        if (id >= 200) break;
        auto d = When(e.when, true);
        if (d != day) {
            if (in) EndCard();
            day = d;
            Text(d.c_str(), kText, bold, 18);
            BeginCard(("d" + d).c_str());
            in = true;
        } else
            ImGui::Separator();
        ImGui::PushID(id++);
        float y = ImGui::GetCursorPosY();
        Text(When(e.when, false).c_str(), kMuted);
        ImGui::SameLine(80 * S);
        ImGui::BeginGroup();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * S, 2 * S));
        Text((e.what).c_str(), kText, bold);
        std::string t = e.action;
        if (e.action == "Cleared") t += " " + Plural(e.files, "file");
        if (e.skipped) t += ", " + Count(e.skipped) + " skipped";
        if (!e.note.empty()) t += (e.action == "Skipped" ? ": " : " ") + e.note;
        Text(Fit(t, ImGui::GetContentRegionAvail().x - 190 * S).c_str(), e.action == "Skipped" ? kAmber : kMuted,
             nullptr, 15);
        ImGui::PopStyleVar();
        ImGui::EndGroup();
        ImGui::SameLine();
        auto v = e.bytes ? Bytes(e.bytes) : std::string();
        ImGui::PushFont(bold);
        float vw = ImGui::CalcTextSize(v.c_str()).x;
        ImGui::PopFont();
        Right(90 * S + vw);
        ImGui::SetCursorPosY(y + 8 * S);
        Text(v.c_str(), kText, bold);
        if (!e.paths.empty()) {
            ImGui::SameLine();
            Right(68 * S);
            ImGui::SetCursorPosY(y + 8 * S);
            bool o = open == e.when + id;
            if (Link(o ? "Hide files" : "Files")) open = o ? 0 : e.when + id;
        }
        ImGui::SetCursorPosY(y + 46 * S);
        if (open == e.when + id && !e.paths.empty()) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, kBg);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 10 * S));
            ImGui::BeginChild("paths", {0, std::min(190.f, 26.f * e.paths.size() + 24) * S},
                              ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PushFont(nullptr, 14);
            ImGuiListClipper c;
            c.Begin((int)e.paths.size());
            while (c.Step())
                for (int i = c.DisplayStart; i < c.DisplayEnd; i++)
                    Text(Fit(e.paths[i], ImGui::GetContentRegionAvail().x).c_str(), kMuted, nullptr, 14);
            ImGui::PopFont();
            if (e.files > e.paths.size())
                Text(("and " + Count(e.files - e.paths.size()) + " more").c_str(), kMuted, nullptr, 14);
            ImGui::EndChild();
        } else
            ImGui::Dummy({0, 0});
        ImGui::PopID();
    }
    if (in) EndCard();
}
