#include "pages.h"

using namespace ui;

std::string Ago(uint64_t t) {
    int d = DaysSince(t);
    return d < 1     ? "today"
           : d == 1  ? "yesterday"
           : d < 60  ? std::to_string(d) + " days ago"
           : d < 730 ? std::to_string(d / 30) + " months ago"
                     : std::to_string(d / 365) + " years ago";
}

std::string Plural(uint64_t n, const char* w) { return Count(n) + " " + w + (n == 1 ? "" : "s"); }

bool Unused(const Game& g) { return g.lastPlayed && DaysSince(g.lastPlayed) >= kUnused; }

uint64_t JunkSize(const App& a, bool withBin) {
    uint64_t n = 0;
    for (auto& g : a.junk)
        if (g.picked && (!g.needsAdmin || a.admin) && (withBin || !g.bin)) n += g.size;
    return n;
}

void Heading(const char* t, const char* sub) {
    Text(t, kText, head, 30);
    if (sub) Wrapped(sub);
    ImGui::Dummy({0, 4 * S});
}

void AdminNote(App& a, const char* why) {
    if (a.admin) return;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 0));
    BeginCard("admin", 0, 62 * S);
    float y0 = ImGui::GetCursorPosY() - 6 * S;
    ImGui::SetCursorPosY(y0 + 10 * S);
    Icon(iShield, kLilac, 18);
    ImGui::SameLine();
    ImGui::SetCursorPosY(y0 + 8 * S);
    float bw = 230 * S;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw);
    ImGui::TextUnformatted(why);
    ImGui::PopTextWrapPos();
    ImGui::SameLine();
    Right(212 * S);
    ImGui::SetCursorPosY(y0);
    if (Button("Restart as administrator", false, 212 * S))
        if (RelaunchAsAdmin()) PostMessageW(a.wnd, WM_CLOSE, 0, 0);
    EndCard();
    ImGui::PopStyleVar();
    ImGui::Dummy({0, 0});
}

void NeedScan(App& a, const char* what) {
    BeginCard("need");
    ImGui::Dummy({0, 30 * S});
    float w = ImGui::GetContentRegionAvail().x;
    auto ts = ImGui::CalcTextSize(what);
    ImGui::SetCursorPosX((w - ts.x) / 2 + 20 * S);
    Text(a.busy ? "Still looking. This fills in when the scan finishes." : what, kMuted);
    ImGui::SetCursorPosX((w - 160 * S) / 2 + 20 * S);
    ImGui::BeginDisabled(a.busy);
    if (Button("Scan my PC", true, 160 * S)) a.ScanAll();
    ImGui::EndDisabled();
    ImGui::Dummy({0, 30 * S});
    EndCard();
}

bool Table(const char* id, std::initializer_list<std::pair<const char*, int>> cols, float h) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kPanel);
    bool ok =
        ImGui::BeginTable(id, (int)cols.size(),
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX, {0, h});
    ImGui::PopStyleColor();
    if (ok) {
        ImGui::TableSetupScrollFreeze(0, 1);
        for (auto& [n, w] : cols)
            ImGui::TableSetupColumn(n, w ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch,
                                    w * S);
        ImGui::TableNextRow();
        for (auto& [n, w] : cols) {
            ImGui::TableNextColumn();
            if (n[0] != '#') Text(n, kMuted, nullptr, 15);
        }
    }
    return ok;
}
