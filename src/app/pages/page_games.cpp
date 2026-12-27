// Installed games and apps, by size and when they were last played.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

void GamesPage(App& a) {
    Heading("Games and apps",
            "See what takes the most space and what you've stopped using. Uninstalling opens Steam, Epic or Windows, "
            "which asks you first.");
    if (!a.gamesDone) {
        NeedScan(a, "Scan to list your games and apps.");
        return;
    }
    static const char* names[] = {"Games", "Apps"};
    a.tab = std::min(a.tab, 1);
    Tabs(names, 2, &a.tab);
    if (a.tab == 0) {
        if (a.games.empty()) {
            Text("No Steam, Epic or GOG games found.", kMuted);
            return;
        }
        if (Table("games",
                  {{"Game", 0}, {"Store", 60}, {"Size", 80}, {"Last played", 150}, {"##u", 80}, {"##f", 30}})) {
            int id = 0;
            for (auto& g : a.games) {
                ImGui::PushID(id++);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                Text(Fit(g.name, ImGui::GetContentRegionAvail().x).c_str(), kText, bold);
                ImGui::TableNextColumn();
                Text(g.store.c_str(), kMuted);
                ImGui::TableNextColumn();
                Text(Bytes(g.size).c_str());
                ImGui::TableNextColumn();
                if (Unused(g))
                    Tag(Ago(g.lastPlayed).c_str(), kAmber);
                else
                    Text(g.lastPlayed         ? Ago(g.lastPlayed).c_str()
                         : g.store == "Steam" ? "Never on this PC"
                                              : "Not known",
                         kMuted);
                ImGui::TableNextColumn();
                if (Link("Uninstall") && !Open(g.uninstall))
                    a.Say(g.store + " didn't open. Uninstall it from there or from Windows Settings.", true);
                ImGui::TableNextColumn();
                auto p = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("dir", {22 * S, 22 * S}, ImGuiButtonFlags_EnableNav) &&
                    PathIsDirectoryW(g.folder.c_str()))
                    Open(g.folder);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    ImGui::SetTooltip("Open folder");
                }
                ImGui::GetWindowDrawList()->AddText(ui::icon, 17 * S, {p.x, p.y + 3 * S},
                                                    ImGui::IsItemHovered() ? kText : kLilac, iFolder);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    } else {
        ImGui::SameLine();
        Right(230 * S);
        if (Button("Uninstall in Windows Settings", false, 230 * S)) Open(L"ms-settings:appsfeatures");
        if (Table("apps", {{"App", 0}, {"Made by", 220}, {"Size", 90}, {"Installed", 130}})) {
            ImGuiListClipper c;
            c.Begin((int)a.programs.size());
            while (c.Step())
                for (int i = c.DisplayStart; i < c.DisplayEnd; i++) {
                    auto& p = a.programs[i];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    Text(Fit(p.name, ImGui::GetContentRegionAvail().x).c_str(), kText, bold);
                    ImGui::TableNextColumn();
                    Text(Fit(p.maker, ImGui::GetContentRegionAvail().x).c_str(), kMuted);
                    ImGui::TableNextColumn();
                    Text(p.size ? Bytes(p.size).c_str() : "Not given", p.size ? kText : kMuted);
                    ImGui::TableNextColumn();
                    Text(p.days < 0 ? "Not given" : Ago(NowTicks() - p.days * kDay).c_str(), kMuted);
                }
            ImGui::EndTable();
        }
    }
}
