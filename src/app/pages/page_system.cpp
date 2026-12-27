// What is inside this PC.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

void SystemPage(App& a) {
    if (a.info.empty()) a.info = SystemInfo();
    static double next = 0;
    if (ImGui::GetTime() > next) {
        next = ImGui::GetTime() + 2;
        a.busiest = TopMemory();
        for (auto& c : a.info)
            for (auto& r : c.rows)
                if (r.first == "On for") r.second = Uptime();
    }
    float top = ImGui::GetCursorPosY();
    Heading("System info", nullptr);
    float below = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(top);
    Right(130 * S);
    if (Button("Copy details", false, 130 * S)) {
        ImGui::SetClipboardText(InfoText(a.info).c_str());
        a.Say("Copied. Your name, PC name and serial numbers aren't included.");
    }
    ImGui::SetCursorPosY(below);
    float gap = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - gap) / 2;
    for (int col = 0; col < 2; col++) {
        if (col) ImGui::SameLine();
        ImGui::BeginGroup();
        for (auto& c : a.info)
            if (c.column == col) {
                BeginCard(c.title.c_str(), w);
                Text(c.title.c_str(), kText, bold, 18);
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 6 * S));
                for (auto& [k, v] : c.rows) {
                    Text(k.c_str(), kMuted);
                    ImGui::SameLine(130 * S);
                    Text(Fit(v, ImGui::GetContentRegionAvail().x).c_str());
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", v.c_str());
                }
                ImGui::PopStyleVar();
                EndCard();
            }
        if (!col && !a.busiest.empty()) {
            BeginCard("busy", w);
            Text("Using the most memory now", kText, bold, 18);
            for (auto& b : a.busiest) {
                Text(Fit(b.name + (b.count > 1 ? " (" + std::to_string(b.count) + ")" : ""),
                         ImGui::GetContentRegionAvail().x - 90 * S)
                         .c_str());
                auto t = Bytes(b.memory);
                ImGui::SameLine();
                Right(ImGui::CalcTextSize(t.c_str()).x);
                Text(t.c_str(), kMuted);
                Bar(float(b.memory) / float(a.busiest[0].memory), kViolet, 5);
            }
            EndCard();
        }
        ImGui::EndGroup();
    }
}
