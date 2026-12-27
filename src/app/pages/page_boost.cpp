// Windows settings that can be switched and put back.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

static void SetGameMode(App& a, bool on) {
    a.Start(on ? "Getting ready to play" : "Putting settings back", [&a, on](std::stop_token st) {
        std::vector<Game> games;
        if (on) {
            {
                std::lock_guard l(a.m);
                games = a.games;
            }
            if (games.empty()) games = Games(st);
        }
        bool ok;
        {
            std::lock_guard l(a.m);
            ok = on ? GameModeStart(a.tweaks) : GameModeStop(a.tweaks);
            a.gameMode = GameModeOn();
        }
        if (on)
            for (auto& g : games)
                for (auto& exe : GameExes(g.folder, st)) ok &= UseFastGraphics(exe);
        std::lock_guard l(a.m);
        a.Log({0, on ? "Turned on" : "Turned off", "Laptop game mode"});
        a.Say(!ok  ? "Some settings couldn't be changed."
              : on ? "Laptop game mode is on. Restart any game that's already open."
                   : "Laptop game mode is off and your settings are back.",
              !ok);
    });
}

static void LaptopCard(App& a) {
    BeginCard("laptop");
    float y = ImGui::GetCursorPosY();
    Text("Laptop game mode", kText, head, 22);
    ImGui::SameLine();
    Right(46 * S);
    ImGui::SetCursorPosY(y + 2 * S);
    ImGui::BeginDisabled(a.busy);
    if (Toggle("laptop", a.gameMode)) SetGameMode(a, !a.gameMode);
    ImGui::EndDisabled();
    ImGui::SetCursorPosY(y + 36 * S);
    Wrapped("Gets your laptop ready to play. Switching it off puts everything back how it was.");
    static int count = 0;
    static bool battery = false;
    static double next = 0;
    if (ImGui::GetTime() > next) {
        count = FastGraphicsCount();
        battery = OnBattery();
        next = ImGui::GetTime() + 1;
    }
    auto line = [&](const std::string& t) {
        Icon(a.gameMode ? "\xEE\x9C\xBE" : "\xEE\xA4\x95", a.gameMode ? kGreen : kMuted, 14);
        ImGui::SameLine(0, 10 * S);
        Text(t.c_str(), a.gameMode ? kText : kMuted, nullptr, 16);
    };
    line("Stops the screen turning off and the laptop going to sleep, while Nightsweep is open");
    line("Runs the processor at full power");
    line("Runs your games on " + (a.rig.gpuName.empty() ? "the fastest graphics chip" : a.rig.gpuName) +
         (a.gameMode && count ? " (" + Plural(count, "game program") + " set)" : ""));
    line("Turns on Game Mode and windowed game optimisations, and stops background recording");
    if (a.gameMode && battery)
        Wrapped("You're on battery. Plug in, as most laptops slow their graphics down a lot without the charger.",
                kAmber);
    if (a.gameMode) {
        ImGui::BeginDisabled(a.busy);
        if (Button("Add a game…", false)) {
            auto v = PickFiles(a.wnd, true);
            bool ok = !v.empty();
            for (auto& f : v) ok &= UseFastGraphics(f);
            next = 0;
            if (!v.empty())
                a.Say(ok ? "It'll use the fast graphics chip next time you open it."
                         : "Windows didn't allow that change.",
                      !ok);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        Text("Steam, Epic and GOG games are added for you.", kMuted, nullptr, 15);
    }
    EndCard();
}

void Boost(App& a) {
    Heading("Boost", "Settings that make a real difference. Each one can be switched back at any time.");
    if (a.rig.laptop) LaptopCard(a);
    int left = 0;
    for (auto& t : a.tweaks) left += t.recommended && !t.on;
    ImGui::BeginDisabled(!left || a.busy);
    if (Button(left ? "Turn on recommended###rec" : "Recommended settings are on###rec")) {
        bool ok = true;
        for (auto& t : a.tweaks)
            if (t.recommended && !t.on) {
                bool x = Apply(t, true);
                ok &= x;
                if (x) a.Log({0, "Turned on", t.name});
            }
        a.Say(ok ? "Recommended settings are on." : "Some settings couldn't be changed.", !ok);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    static int changed = -1;
    static double next = 0;
    if (ImGui::GetTime() > next) {
        changed = Changed(a.tweaks);
        next = ImGui::GetTime() + .5;
    }
    ImGui::BeginDisabled(changed <= 0);
    if (Button("Put my settings back", false)) {
        bool ok = PutBack(a.tweaks);
        next = 0;
        a.Log({0, "Put back", "Boost settings"});
        a.Say(ok ? "Your settings are back to how they were." : "Some settings need administrator access to put back.",
              !ok);
    }
    ImGui::EndDisabled();
    AdminNote(a, "Hibernation and some Windows tools need administrator access.");
    BeginCard("tweaks");
    bool first = true;
    for (auto& t : a.tweaks) {
        ImGui::PushID(t.id.c_str());
        if (!first) ImGui::Separator();
        first = false;
        float y = ImGui::GetCursorPosY();
        ImGui::BeginGroup();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S));
        Text(t.name.c_str(), kText, bold);
        if (t.recommended) {
            ImGui::SameLine();
            Text("Recommended", kLilac, nullptr, 14);
        }
        static uint64_t hib = HibernateSize();
        auto about = t.about + (t.id == "hibernate" && hib && !t.on ? " Frees " + Bytes(hib) + "." : "");
        Text(Fit(about, ImGui::GetContentRegionAvail().x - 80 * S).c_str(), kMuted, nullptr, 15);
        ImGui::PopStyleVar();
        ImGui::EndGroup();
        ImGui::SameLine();
        Right(46 * S);
        ImGui::SetCursorPosY(y + 10 * S);
        ImGui::BeginDisabled((t.needsAdmin && !a.admin) || a.busy);
        if (Toggle("t", t.on)) {
            if (Apply(t, !t.on))
                a.Log({0, t.on ? "Turned on" : "Turned off", t.name});
            else
                a.Say("Windows didn't allow that change.", true);
        }
        ImGui::EndDisabled();
        ImGui::SetCursorPosY(y + 50 * S);
        ImGui::PopID();
    }
    ImGui::Dummy({0, 0});
    EndCard();
    BeginCard("tools");
    auto tool = [&](const char* n, const char* d, const char* b, bool adm, std::function<void()> f) {
        ImGui::PushID(n);
        float y = ImGui::GetCursorPosY();
        ImGui::BeginGroup();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S));
        Text(n, kText, bold);
        Text(d, kMuted, nullptr, 15);
        ImGui::PopStyleVar();
        ImGui::EndGroup();
        ImGui::SameLine();
        Right(110 * S);
        ImGui::SetCursorPosY(y + 2 * S);
        ImGui::BeginDisabled(a.busy || (adm && !a.admin));
        if (Button(b, false, 110 * S)) f();
        ImGui::EndDisabled();
        ImGui::PopID();
    };
    tool("Tune the Windows drive", "Uses Windows' own tool: trims SSDs and defragments hard drives.", "Tune", true,
         [&a] {
             a.Start("Tuning the drive", [&a](std::stop_token st) {
                 bool ok = RunHidden(L"defrag.exe", Env(L"SystemDrive") + L" /O", st);
                 std::lock_guard l(a.m);
                 a.Say(ok ? "Your Windows drive is tuned." : "Windows couldn't tune the drive.", !ok);
             });
         });
    ImGui::Separator();
    tool("Create a restore point", "Lets you take Windows' settings back to today if something goes wrong.", "Create",
         true, [&a] {
             a.Start("Creating a restore point", [&a](std::stop_token st) {
                 bool ok = RunHidden(L"WindowsPowerShell\\v1.0\\powershell.exe",
                                     L"-NoProfile -Command \"try { Checkpoint-Computer -Description Nightsweep "
                                     L"-RestorePointType MODIFY_SETTINGS -ErrorAction Stop -WarningAction Stop } catch "
                                     L"{ exit 1 }\"",
                                     st);
                 std::lock_guard l(a.m);
                 if (ok) a.Log({0, "Created", "Restore point"});
                 a.Say(ok ? "Restore point created."
                          : "Windows couldn't create one. It allows one a day, and System Protection must be on.",
                       !ok);
             });
         });
    ImGui::Separator();
    tool("Check Windows files", "Finds and repairs damaged Windows files. Can take 15 minutes or more.", "Check", true,
         [&a] {
             a.Start("Checking Windows files", [&a](std::stop_token st) {
                 bool ok = RunHidden(L"sfc.exe", L"/scannow", st);
                 std::lock_guard l(a.m);
                 a.Log({0, ok ? "Checked" : "Couldn't finish checking", "Windows files"});
                 a.Say(ok ? "Windows finished checking its files."
                          : "The check stopped or found something it couldn't repair. Restart your PC and try again.",
                       !ok);
             });
         });
    ImGui::Separator();
    tool("Clear the internet address cache", "Can fix websites that won't load. Safe to do at any time.", "Clear",
         false, [&a] {
             bool ok = RunHidden(L"ipconfig.exe", L"/flushdns");
             a.Say(ok ? "Address cache cleared." : "Windows couldn't clear it.", !ok);
         });
    EndCard();
}
