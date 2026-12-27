// Temporary files and caches, with a tick box for each kind.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

void Clean(App& a) {
    Heading("Clean-up",
            "Tick what you want to clear. These files are deleted for good, so your own documents and photos are never "
            "listed here.");
    if (!a.junkDone) {
        NeedScan(a, "Scan first to see what can go.");
        return;
    }
    AdminNote(a, "Windows' own junk files need administrator access.");
    static double next = 0;
    if (ImGui::GetTime() > next) {
        next = ImGui::GetTime() + 3;
        for (auto& g : a.junk) g.open = !g.closeFirst.empty() && ProcessRunning(g.closeFirst);
    }
    uint64_t n = JunkSize(a, true);
    ImGui::BeginDisabled(a.busy || !n);
    if (Button(((n ? "Clear " + Bytes(n) : std::string("Nothing ticked")) + "###clean").c_str())) {
        std::string t;
        bool bin = false;
        for (auto& g : a.junk)
            if (g.picked && g.size && (!g.needsAdmin || a.admin)) {
                t += "•  " + g.name + ", " + Bytes(g.size) +
                     (g.open ? " (close " + g.closeName + " first, or it's skipped)" : "") + "\n";
                bin |= g.bin;
            }
        a.ask = Confirm{"Clear " + Bytes(n) + "?",
                        t + "\nThis can't be undone." +
                            (bin ? " Everything in your Recycle Bin will be gone for good." : "") +
                            " Files in use are skipped.",
                        "Clear it", true, [&a] {
                            a.Start("Cleaning", [&a, g = a.junk, adm = a.admin](std::stop_token st) mutable {
                                uint64_t freed = 0, skipped = 0;
                                std::string notes;
                                for (auto& x : g)
                                    if (x.picked && x.size && (!x.needsAdmin || adm) && !st.stop_requested()) {
                                        auto r = CleanJunk(x, st, &a.freed);
                                        freed += r.freed;
                                        skipped += r.skipped;
                                        if (!r.note.empty()) notes += " " + x.name + ": " + r.note + ".";
                                        std::lock_guard l(a.m);
                                        a.Log({0, r.note.empty() ? "Cleared" : "Skipped", x.name, r.freed, r.deleted,
                                               r.skipped, r.note, std::move(r.paths)});
                                    }
                                for (auto& x : g) ScanJunk(x, st);
                                std::lock_guard l(a.m);
                                for (size_t i = 0; i < g.size(); i++) {
                                    a.junk[i].size = g[i].size;
                                    a.junk[i].files = g[i].files;
                                }
                                a.Say("Cleared " + Bytes(freed) + "." +
                                          (skipped ? " " + Plural(skipped, "file") + " in use " +
                                                         (skipped == 1 ? "was" : "were") + " left alone."
                                                   : "") +
                                          notes + " See Logs for details.",
                                      freed == 0 && !notes.empty());
                            });
                        }};
    }
    ImGui::EndDisabled();
    static const int days[] = {1, 3, 7, 30};
    int pick = 1;
    for (int i = 0; i < 4; i++)
        if (days[i] == a.tempDays) pick = i;
    ImGui::SameLine(0, 22 * S);
    ImGui::AlignTextToFramePadding();
    Text("Keep temporary files from the last", kMuted);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110 * S);
    ImGui::BeginDisabled(a.busy);
    if (ImGui::Combo("##days", &pick,
                     "1 day\0"
                     "3 days\0"
                     "7 days\0"
                     "30 days\0")) {
        a.tempDays = days[pick];
        for (auto& g : a.junk) SetAge(g, a.tempDays);
        a.ScanJunkOnly();
    }
    ImGui::EndDisabled();
    std::string section;
    for (size_t k = 0; k < a.junk.size();) {
        section = a.junk[k].section;
        size_t e = k;
        uint64_t sum = 0;
        bool all = true, any = false;
        for (; e < a.junk.size() && a.junk[e].section == section; e++) {
            auto& g = a.junk[e];
            sum += g.size;
            if (g.size && !(g.needsAdmin && !a.admin) && !g.bin) {
                any = true;
                all &= g.picked;
            }
        }
        ImGui::PushID(section.c_str());
        ImGui::Dummy({0, 2 * S});
        Text(section.c_str(), kText, bold, 18);
        if (any) {
            ImGui::SameLine(0, 14 * S);
            if (Link(all ? "Untick all" : "Tick all"))
                for (size_t i = k; i < e; i++)
                    if (!a.junk[i].bin) a.junk[i].picked = !all;
        }
        auto st = Bytes(sum);
        ImGui::SameLine();
        Right(ImGui::CalcTextSize(st.c_str()).x + 20 * S);
        Text(st.c_str(), kMuted);
        BeginCard("junk");
        bool first = true;
        for (; k < e; k++) {
            auto& g = a.junk[k];
            ImGui::PushID(g.id.c_str());
            if (!first) ImGui::Separator();
            first = false;
            bool locked = g.needsAdmin && !a.admin;
            ImGui::BeginDisabled(locked || !g.size || a.busy);
            bool show = g.picked && !locked && g.size;
            float y = ImGui::GetCursorPosY();
            ImGui::SetCursorPosY(y + 10 * S);
            if (Check("c", &show)) g.picked = show;
            ImGui::EndDisabled();
            ImGui::SetCursorPos({ImGui::GetCursorStartPos().x + 38 * S, y});
            ImGui::BeginGroup();
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S));
            Text(g.name.c_str(), kText, bold);
            if (g.open && g.size) {
                ImGui::SameLine();
                Text((g.closeName + " is open").c_str(), kAmber, nullptr, 14);
            }
            Text(Fit(g.about, ImGui::GetContentRegionAvail().x - 160 * S).c_str(), kMuted, nullptr, 15);
            ImGui::PopStyleVar();
            ImGui::EndGroup();
            ImGui::SameLine();
            auto v = g.size ? Bytes(g.size) : locked ? std::string("Needs administrator") : std::string("Clean");
            ImGui::PushFont(bold);
            float vw = ImGui::CalcTextSize(v.c_str()).x;
            ImGui::PopFont();
            Right(vw);
            ImGui::SetCursorPosY(y + 11 * S);
            Text(v.c_str(), g.size ? kText : locked ? kMuted : kGreen, bold);
            ImGui::SetCursorPosY(y + 48 * S);
            ImGui::PopID();
        }
        ImGui::Dummy({0, 0});
        EndCard();
        ImGui::PopID();
    }
}
