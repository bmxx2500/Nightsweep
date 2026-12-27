// Apps that open with Windows, each with a switch.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

void Startup(App& a) {
    Heading("Startup",
            "Fewer apps opening with Windows means a faster start. Turning one off doesn't uninstall it, and you can "
            "turn it back on here or in Task Manager.");
    AdminNote(a, "Apps set up for every user need administrator access to change.");
    if (a.startup.empty()) {
        Text("Nothing opens with Windows.", kMuted);
        return;
    }
    if (Table("start", {{"App", 0}, {"##t", 56}})) {
        int id = 0;
        for (auto& s : a.startup) {
            ImGui::PushID(id++);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            float w = ImGui::GetContentRegionAvail().x;
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            Text(Fit(s.name, w).c_str(), s.on ? kText : kMuted, bold);
            ImGui::PushFont(nullptr, 14);
            auto c = Fit(s.command, w);
            ImGui::PopFont();
            Text(c.c_str(), kMuted, nullptr, 14);
            ImGui::PopStyleVar();
            ImGui::TableNextColumn();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 7 * S);
            ImGui::BeginDisabled(s.needsAdmin && !a.admin);
            if (Toggle("t", s.on)) {
                if (SetStartup(s, !s.on)) {
                    a.Log({0, s.on ? "Turned on" : "Turned off", s.name + " at startup"});
                    a.Say(s.name + (s.on ? " will open with Windows." : " won't open with Windows any more."));
                } else
                    a.Say("Windows didn't allow that change.", true);
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
