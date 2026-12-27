// Debloat: remove built-in apps, Edge, antivirus and preinstalled programs, and get built-in apps back.
#include "../pages.h"

#include <imgui_internal.h>

#include <algorithm>

using namespace ui;

static void Look(App& a, std::stop_token st) {  // a.m must not be held
    auto found = FindBuiltIn(st);
    auto gone = RemovedApps();
    std::vector<Program> bundled, all = Programs();
    for (auto& p : all)
        if (IsBloat(p) != Bloat::No && !p.uninstall.empty()) bundled.push_back(p);
    if (st.stop_requested()) return;
    std::lock_guard l(a.m);
    for (auto& f : found)
        for (auto& old : a.builtIn)
            if (old.app == f.app) f.picked = old.picked;
    a.builtIn = std::move(found);
    a.removed = std::move(gone);
    a.bundled = std::move(bundled);
    a.programs = std::move(all);
    a.edge = HasEdge();
    a.edgeGone = EdgeRemoved();
    a.otherBrowser = OtherBrowser();
    a.oneDrive = HasOneDrive();
    a.debloatDone = true;
}

void AskUninstall(App& a, const Program& p) {
    bool guard = IsBloat(p) == Bloat::Antivirus;
    Confirm c;
    c.title = "Uninstall " + p.name + "?";
    c.text = "This opens its own uninstaller, which guides you through the rest. Nightsweep can't undo it.";
    if (guard) {
        c.whyTitle = "Before you remove an antivirus";
        c.why =
            "Windows' own antivirus is free and normally switches itself on when another one goes. Restart your PC "
            "afterwards. Nightsweep checks that you're still protected. If you pay for a subscription, cancel it with "
            "the company, as uninstalling doesn't.";
    }
    c.button = "Uninstall";
    c.danger = true;
    c.yes = [&a, p, guard] {
        a.Start("Uninstalling", [&a, p, guard](std::stop_token st) {
            auto why = RunUninstaller(p, st);
            bool gone = !StillThere(p);
            auto on = guard ? AntivirusOn() : Guard::Unknown;
            Look(a, {});
            std::lock_guard l(a.m);
            if (gone) a.Log({0, "Uninstalled", p.name, p.size});
            a.Say(!why.empty() ? p.name + " wasn't uninstalled. " + why
                  : !gone ? p.name + " is still installed. Finish its uninstaller, or restart your PC and look again."
                          : p.name + " is uninstalled.",
                  !gone);
            if (guard && gone && on != Guard::On) {
                Confirm w;
                w.title = "Check your antivirus";
                w.text = on == Guard::Off
                             ? "Windows says no antivirus is switched on at the moment. Restart your PC, then "
                               "open Windows Security and check that virus protection is on."
                             : "Nightsweep couldn't tell whether an antivirus is on. Restart your PC, then "
                               "check in Windows Security.";
                w.button = "Open Windows Security";
                w.yes = [] { Open(L"windowsdefender://threat"); };
                a.ask = w;
            }
        });
    };
    a.ask = c;
}

void AskRemoveEdge(App& a) {
    Confirm c;
    c.title = "Uninstall Microsoft Edge?";
    c.text =
        "This removes Edge for everyone who uses this PC, using Edge's own uninstaller. Save anything you have open in "
        "Edge first, as it will close.";
    c.whyTitle = "Before you remove it";
    c.why =
        "Microsoft doesn't support removing Edge in the UK. Favourites and passwords that aren't synced could be lost, "
        "so export them first. Web links from the Start menu and Widgets may stop opening. A Windows update may put "
        "Edge "
        "back. WebView2, which other apps need, stays.";
    c.button = "Uninstall Edge";
    c.danger = true;
    c.yes = [&a] {
        a.Start("Uninstalling Edge", [&a](std::stop_token st) {
            auto why = RemoveEdge(st);
            Look(a, {});
            std::lock_guard l(a.m);
            a.Log({0, why.empty() ? "Uninstalled" : "Couldn't remove", "Microsoft Edge", 0, 0, 0, why});
            a.Say(why.empty() ? "Microsoft Edge is uninstalled." : "Edge wasn't uninstalled. " + why, !why.empty());
        });
    };
    a.ask = c;
}

static void Remove(App& a, std::vector<FoundApp> list) {
    a.Start("Removing apps", [&a, list](std::stop_token st) {
        std::vector<std::string> failed;
        size_t done = 0;
        for (auto& f : list) {
            if (st.stop_requested()) break;
            auto why = RemoveBuiltIn(*f.app);
            std::lock_guard l(a.m);
            if (!why.empty()) {
                failed.push_back(f.app->name);
                a.Log({0, "Couldn't remove", f.app->name, 0, 0, 0, why});
                continue;
            }
            done++;
            a.Log({0, "Removed", f.app->name, f.size, 0, 0, "You can get it back from the Debloat page."});
            if (!strcmp(f.app->name, "Xbox Game Bar"))
                for (auto& t : a.tweaks)
                    if (t.id == "dvr" && !t.on && Apply(t, true)) a.Log({0, "Turned on", t.name});
        }
        Look(a, {});
        std::lock_guard l(a.m);
        a.Say(failed.empty() ? "Removed " + Plural(done, "app") + "."
              : failed.size() == 1
                  ? "Windows wouldn't remove " + failed[0] + ". The reason is on the Logs page."
                  : "Windows wouldn't remove " + Plural(failed.size(), "app") + ". The reasons are on the Logs page.",
              !failed.empty());
    });
}

void AskRemove(App& a) {
    std::vector<FoundApp> list;
    std::string names, careful;
    for (auto& f : a.builtIn)
        if (f.picked) {
            list.push_back(f);
            names += (names.empty() ? "" : ", ") + std::string(f.app->name);
            if (f.app->careful)
                careful += (careful.empty() ? "" : "\n\n") + std::string(f.app->name) + ": " + f.app->careful;
        }
    if (list.empty()) return;
    Confirm c;
    c.title = list.size() == 1 ? "Remove " + std::string(list[0].app->name) + "?"
                               : "Remove " + Plural(list.size(), "app") + "?";
    c.text = (list.size() == 1 ? "" : names + ".\n\n") +
             std::string(
                 "This removes them for your Windows account only, along with their settings and anything saved "
                 "inside them. You can usually get them back free from the Microsoft Store.");
    if (list.size() == 1)
        c.text =
            "This removes it for your Windows account only, along with its settings and anything saved inside it. " +
            std::string(list[0].app->maybeGone ? "Microsoft has retired it, so you may not be able to get it back."
                                               : "You can usually get it back free from the Microsoft Store.");
    else if (std::any_of(list.begin(), list.end(), [](auto& f) { return f.app->maybeGone; }))
        c.text += " Apps marked Retired may not be there any more.";
    c.button = "Remove";
    c.danger = true;
    c.why = careful;
    c.whyTitle = "Before you remove " + std::string(list.size() == 1 ? "it" : "them");
    c.yes = [&a, list] { Remove(a, list); };
    a.ask = c;
}

static void Row(App& a, FoundApp& f) {
    ImGui::PushID(f.app->name);
    float y = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(y + 9 * S);
    ImGui::BeginDisabled(a.busy);
    Check("pick", &f.picked);
    ImGui::EndDisabled();
    ImGui::SameLine(0, 14 * S);
    ImGui::SetCursorPosY(y);
    ImGui::GetCurrentWindow()->DC.IsSameLine = false;  // or the labels line up with the tick box
    ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0;
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S));
    Text(f.app->name, kText, bold);
    if (f.app->suggested) {
        ImGui::SameLine();
        Text("Suggested", kLilac, nullptr, 14);
    }
    if (f.app->maybeGone) {
        ImGui::SameLine();
        Text("Retired", kAmber, nullptr, 14);
    }
    Text(Fit(f.app->about, ImGui::GetContentRegionAvail().x - 90 * S).c_str(), kMuted, nullptr, 15);
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    if (f.size) {
        auto s = Bytes(f.size);
        ImGui::SameLine();
        Right(ImGui::CalcTextSize(s.c_str()).x);
        ImGui::SetCursorPosY(y + 10 * S);
        Text(s.c_str(), kMuted);
    }
    ImGui::SetCursorPosY(y + 50 * S);
    ImGui::PopID();
}

// A title and explanation on the left, with room for something on the right
static float Line(const char* title, const char* text, float room) {
    float y = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    Text(title, kText, bold);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - room - 20 * S);
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::PushFont(nullptr, 15);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::SameLine();
    Right(room);
    ImGui::SetCursorPosY(y);
    return y;
}

void Debloat(App& a) {
    Heading("Debloat",
            "Remove apps that came with Windows or your PC. Nothing is removed until you tick it and confirm.");
    if (!a.debloatDone) {
        if (!a.look.joinable())
            a.look = std::jthread([&a](std::stop_token st) {
                Look(a, st);
                PostMessageW(a.wnd, WM_NULL, 0, 0);
            });
        Text("Looking for built-in apps…", kMuted);
        animating = true;
        return;
    }
    size_t n = 0, suggested = 0;
    uint64_t size = 0;
    for (auto& f : a.builtIn) {
        if (f.picked) n++, size += f.size;
        suggested += f.app->suggested && !f.picked;
    }
    ImGui::BeginDisabled(!n || a.busy);
    auto label = n ? "Remove " + Plural(n, "app") + (size ? " (" + Bytes(size) + ")" : "") : "Remove apps";
    if (Button((label + "###remove").c_str())) AskRemove(a);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(a.busy || (!suggested && !n));
    if (Button(suggested ? "Tick suggested###tick" : "Untick all###tick", false))
        for (auto& f : a.builtIn) f.picked = suggested ? f.picked || f.app->suggested : false;
    ImGui::EndDisabled();
    if (a.busy) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        Text("You can remove apps when the current job finishes.", kMuted, nullptr, 15);
    }

    static const char* titles[] = {"Xbox and games", "Extras from Microsoft", "Everyday tools", "From your PC's maker"};
    for (int g = 0; g < 4; g++) {
        bool first = true;
        for (auto& f : a.builtIn) {
            if ((int)f.app->group != g) continue;
            if (first) {
                ImGui::PushID(g);
                BeginCard("group");
                Text(titles[g], kText, head, 20);
            } else
                ImGui::Separator();
            first = false;
            Row(a, f);
        }
        if (!first) {
            ImGui::Dummy({0, 0});
            EndCard();
            ImGui::PopID();
        }
    }
    if (a.builtIn.empty()) Text("None of the apps Nightsweep can remove are installed.", kMuted);

    BeginCard("bundled");
    Text("Antivirus and preinstalled programs", kText, head, 20);
    if (a.bundled.empty()) Text("None found.", kMuted);
    for (auto& p : a.bundled) {
        ImGui::PushID(p.name.c_str());
        auto about =
            std::string(IsBloat(p) == Bloat::Antivirus ? "Security software. " : "Often comes with new PCs. ") +
            (p.maker.empty() ? "" : "Made by " + p.maker + (p.maker.back() == '.' ? "" : "."));
        float y = Line(p.name.c_str(), about.c_str(), 120 * S);
        ImGui::BeginDisabled(a.busy);
        if (Button("Uninstall", false, 120 * S)) AskUninstall(a, p);
        ImGui::EndDisabled();
        ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), y + 46 * S));
        ImGui::Separator();
        ImGui::PopID();
    }
    if (Link("See every program on this PC")) {
        a.page = 3;
        a.tab = 1;
    }
    EndCard();

    if (a.edge || a.oneDrive) {
        BeginCard("settings");
        Text("Edge and OneDrive", kText, head, 20);
        if (a.edge) {
            float top = Line("Microsoft Edge",
                             a.otherBrowser ? "Uninstalls Edge completely. The parts other apps rely on stay. Needs "
                                              "administrator access."
                                            : "Install another browser first, so you can still get online.",
                             120 * S);
            ImGui::BeginDisabled(!a.admin || a.busy || !a.otherBrowser);
            if (Button("Uninstall##edge", false, 120 * S)) AskRemoveEdge(a);
            ImGui::EndDisabled();
            ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), top + 46 * S));
            for (auto& t : a.tweaks)
                if (t.id == "edge") {
                    ImGui::Separator();
                    float y = Line(t.name.c_str(), (t.about + (a.admin ? "" : " Needs administrator access.")).c_str(),
                                   46 * S);
                    ImGui::SetCursorPosY(y + 10 * S);
                    ImGui::BeginDisabled(!a.admin || a.busy);
                    if (Toggle("edge", t.on)) {
                        if (Apply(t, !t.on))
                            a.Log({0, t.on ? "Turned on" : "Turned off", t.name});
                        else
                            a.Say("Windows didn't allow that change.", true);
                    }
                    ImGui::EndDisabled();
                    ImGui::SetCursorPosY(y + 50 * S);
                    ImGui::Dummy({0, 0});
                }
        }
        if (a.oneDrive) {
            if (a.edge) ImGui::Separator();
            Line("OneDrive",
                 "Before you uninstall it, check your Desktop, Documents and Pictures aren't kept only in OneDrive. "
                 "Files "
                 "that are online stay online.",
                 170 * S);
            if (Button("Open Settings##od", false, 170 * S)) Open(L"ms-settings:appsfeatures");
        }
        EndCard();
        if (a.edge) AdminNote(a, "Uninstalling or changing Edge needs administrator access.");
    }

    if (!a.removed.empty() || a.edgeGone) {
        BeginCard("back");
        Text("Removed with Nightsweep", kText, head, 20);
        bool first = !a.edgeGone;
        if (a.edgeGone) {
            float y = Line("Microsoft Edge", "Downloads from Microsoft's website.", 130 * S);
            if (Button("Get it back##edge", false, 130 * S)) Open(L"https://www.microsoft.com/edge/download");
            ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), y + 46 * S));
        }
        for (auto* b : a.removed) {
            ImGui::PushID(b->name);
            if (!first) ImGui::Separator();
            first = false;
            float y =
                Line(b->name, b->maybeGone ? "Retired, so the Store may not have it any more." : b->about, 130 * S);
            if (Button("Get it back", false, 130 * S) && !GetBack(*b)) a.Say("The Microsoft Store didn't open.", true);
            ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), y + 46 * S));
            ImGui::PopID();
        }
        ImGui::Dummy({0, 0});
        EndCard();
    }
    ImGui::PushFont(nullptr, 14);
    Wrapped(
        "Apps other things rely on aren't listed, such as the Microsoft Store, Windows Security and Xbox sign-in. A "
        "big Windows update can bring some apps back.");
    ImGui::PopFont();
}
