// A custom status for your Discord profile. Part of the Misc page.
#include "../pages.h"
#include "discord.h"
#include "misc_parts.h"

#include <algorithm>
#include <ctime>

using namespace ui;

// A box to type in. True once, when you have finished changing it.
static bool Field(const char* id, const char* hint, std::string* v, size_t most = 128) {
    char t[600];
    snprintf(t, sizeof t, "%s", v->c_str());
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint(id, hint, t, std::min(most + 1, sizeof t))) *v = t;
    return ImGui::IsItemDeactivatedAfterEdit();
}

// Roughly how it looks on a profile
static void Sample(const DiscordStatus& s, const LiveFacts& f) {
    BeginCard("sample");
    const char* kind = s.type == 2   ? "Listening to"
                       : s.type == 3 ? "Watching"
                       : s.type == 5 ? "Competing in"
                                     : "Playing";
    Text(kind, kMuted, bold, 14);
    float side = 84 * S;
    auto* d = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    d->AddRectFilled(p, {p.x + side, p.y + side}, Hex(0x1D1433), 10 * S);
    const char* glyph = s.image.empty() ? iGame : "\xEE\xA2\xB9";
    d->AddText(icon, 32 * S, {p.x + side / 2 - 16 * S, p.y + side / 2 - 16 * S}, kLilac, glyph);
    ImGui::Dummy({side, side});
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12 * S, 1 * S));
    float wide = ImGui::GetContentRegionAvail().x;
    Text("Your app's name", kText, bold);
    for (auto* t : {&s.details, &s.state})
        if (t->size() > 1) Text(Fit(FillIn(*t, f), wide).c_str(), kText, nullptr, 16);
    if (s.timer) {
        time_t now = time(nullptr);
        tm t{};
        localtime_s(&t, &now);
        char x[32];
        s.timer == 2 ? snprintf(x, sizeof x, "%d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec)
                     : snprintf(x, sizeof x, "0:12");
        Text(x, kGreen, nullptr, 15);
    }
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    for (auto* t : {&s.label1, &s.label2}) {
        if (t->empty()) continue;
        ImVec2 q = ImGui::GetCursorScreenPos();
        float h = 34 * S, w = ImGui::GetContentRegionAvail().x;
        d->AddRectFilled(q, {q.x + w, q.y + h}, kUp, 6 * S);
        auto ts = body->CalcTextSizeA(16 * S, FLT_MAX, 0, t->c_str());
        d->AddText(body, 16 * S, {q.x + (w - ts.x) / 2, q.y + (h - ts.y) / 2}, kText, t->c_str());
        ImGui::Dummy({w, h});
    }
    EndCard();
}

void DiscordTab(App& a) {
    static DiscordStatus s = LoadDiscord();
    static bool on = false, login = false;
    static std::string state;
    static LiveFacts facts;
    static double next = 0, starting = 0;
    if (ImGui::GetTime() > next) {
        on = DiscordOn() || ImGui::GetTime() < starting;
        login = DiscordAtLogin();
        state = DiscordState();
        facts = {RunningSteamGame(), int(a.cpu[(a.at + 59) % 60] * 100), a.memTotal ? int(a.memUsed * 100 / a.memTotal) : 0};
        next = ImGui::GetTime() + .5;
    }
    auto wrong = DiscordTrouble(s);
    auto save = [&] {
        if (JustLooking()) return;
        SaveDiscord(s);
        if (on) DiscordStart();
    };

    BeginCard("discordswitch");
    Row("Custom Discord status",
        on              ? (state.empty() ? "Starting..." : state.c_str())
        : wrong.empty() ? "Shows on your profile, and carries on if you close Nightsweep."
                        : wrong.c_str(),
        46 * S, [&] {
            ImGui::BeginDisabled(!on && !wrong.empty());
            if (Toggle("discord", on) && !JustLooking()) {
                if (on) {
                    starting = 0;
                    on = !DiscordStop();
                    a.Say(on ? "The status didn't stop. Try again." : "Your Discord status is back to normal.", on);
                } else {
                    SaveDiscord(s);
                    on = DiscordStart();
                    starting = ImGui::GetTime() + 4;
                    if (!on) a.Say("The Discord status couldn't start.", true);
                }
                a.Log({0, on ? "Turned on" : "Turned off", "Discord status"});
                next = 0;
            }
            ImGui::EndDisabled();
        });
    EndCard();

    BeginCard("discordapp");
    Text("Set up once", kText, bold);
    Wrapped(
        "1. Open Discord's developer site and press New Application. The name you give it is the title people see.\n"
        "2. Copy its Application ID and paste it here. It isn't a password, so it's safe to use.");
    if (Button("Open Discord's developer site", !ValidApp(s.app)) && !JustLooking())
        Open(L"https://discord.com/developers/applications");
    if (Field("##app", "Application ID", &s.app, 24)) {
        std::erase_if(s.app, [](char c) { return c == ' '; });
        save();
    }
    EndCard();

    Sample(s, facts);

    BeginCard("discordtext");
    Text("What it says", kText, bold);
    auto preset = [&](const char* name, int type, const char* one, const char* two, int timer) {
        if (Button(name, false)) {
            s.type = type;
            s.details = one;
            s.state = two;
            s.timer = timer;
            save();
        }
        ImGui::SameLine();
    };
    preset("Gaming", 0, "Now: {game}", "Come and join", 1);
    preset("PC stats", 0, "Processor {cpu}, memory {ram}", "Kept clean by Nightsweep", 1);
    preset("Chilling", 2, "Chilling", "Taking a break", 2);
    preset("Watching", 3, "Something good", "Back later", 1);
    ImGui::NewLine();
    if (Choice("type", {{"Playing", 0}, {"Listening", 2}, {"Watching", 3}, {"Competing", 5}}, &s.type, 100)) save();
    if (Field("##details", "First line", &s.details)) save();
    if (Field("##state", "Second line", &s.state)) save();
    Wrapped("{game} becomes the Steam game you're playing. {cpu} and {ram} become how busy your PC is.");
    ImGui::Separator();
    Row("Timer", "Counts up from when you turn it on, or shows the time of day.", 282 * S, [&] {
        if (Choice("timer", {{"None", 0}, {"Counts up", 1}, {"Clock", 2}}, &s.timer, 94)) save();
    });
    EndCard();

    BeginCard("discordextra");
    Text("Picture and buttons", kText, bold);
    if (Field("##image", "Picture: a web address starting with https://, or the name of one you uploaded to your app",
              &s.image, 256))
        save();
    if (Field("##imagetext", "Words that show when someone points at the picture", &s.imageText)) save();
    auto button = [&](const char* id, std::string* label, std::string* url) {
        ImGui::PushID(id);
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::BeginGroup();
        ImGui::PushItemWidth(w * .35f);
        char t[140];
        snprintf(t, sizeof t, "%s", label->c_str());
        if (ImGui::InputTextWithHint("##label", "Button name", t, sizeof t)) *label = t;
        bool done = ImGui::IsItemDeactivatedAfterEdit();
        ImGui::PopItemWidth();
        ImGui::EndGroup();
        ImGui::SameLine();
        done |= Field("##url", "https://", url, 512);
        ImGui::PopID();
        if (done) save();
    };
    button("one", &s.label1, &s.url1);
    button("two", &s.label2, &s.url2);
    Wrapped(
        "Leave these empty if you don't want them. Discord may not show you your own buttons, but other people see "
        "them.");
    EndCard();

    BeginCard("discordmore");
    Row("Start with Windows", "Brings your status back when you sign in.", 46 * S, [&] {
        ImGui::BeginDisabled(!login && !wrong.empty());
        if (Toggle("discordlogin", login) && !JustLooking()) {
            SaveDiscord(s);
            if (!SetDiscordAtLogin(!login)) a.Say("Windows didn't allow that change.", true);
            next = 0;
        }
        ImGui::EndDisabled();
    });
    ImGui::Separator();
    Wrapped(
        "Not showing? In Discord, open Settings, then Activity Privacy, and turn on sharing your activity. Nightsweep "
        "only "
        "talks to the Discord app on this PC. It never asks for your password or sees your messages.");
    EndCard();
}
