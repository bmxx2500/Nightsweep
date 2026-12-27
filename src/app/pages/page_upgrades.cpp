// Upgrades: parts that fit this PC, an FPS comparison and shop links.
#include "../pages.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

using namespace ui;

static const ImU32 kNow = Hex(0x9189A6), kThen = kViolet;

// A list with a search box. Returns true when something new is picked; -1 is this PC.
template <class T>
static bool Picker(const char* id, const std::vector<T>& items, int* pick, const std::string& mine, float width) {
    static char find[40];
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, 380 * S});
    if (ImGui::BeginCombo(id, *pick < 0 ? mine.c_str() : items[*pick].name)) {
        if (ImGui::IsWindowAppearing()) {
            find[0] = 0;
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##find", "Search", find, sizeof find);
        if (!find[0] && ImGui::Selectable((mine + "  (this PC)").c_str(), *pick < 0)) {
            changed = *pick >= 0;
            *pick = -1;
        }
        for (int i = 0; i < (int)items.size(); i++)
            if ((!find[0] || ImStristr(items[i].name, nullptr, find, nullptr)) &&
                ImGui::Selectable(items[i].name, *pick == i)) {
                changed = *pick != i;
                *pick = i;
            }
        ImGui::EndCombo();
    }
    return changed;
}

static std::string Gain(float g) {
    int p = (int)std::lround(g * 100);
    return p < 1 ? "No real change" : "+" + std::to_string(p) + "% FPS";
}

static void Key(const char* text, ImU32 col) {
    auto p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled({p.x, p.y + 6 * S}, {p.x + 12 * S, p.y + 18 * S}, col, 3 * S);
    ImGui::Dummy({12 * S, 0});
    ImGui::SameLine(0, 7 * S);
    Text(text, kText, nullptr, 15);
}

static void Chart(const Cpu& c, const Gpu& g, const Cpu& c2, const Gpu& g2, bool two, bool at1440) {
    float now[16], then[16], top = 1;
    int n = std::min((int)kGameTests.size(), 16);
    for (int i = 0; i < n; i++) {
        now[i] = Fps(kGameTests[i], (float)c.score, g, at1440);
        then[i] = two ? Fps(kGameTests[i], (float)c2.score, g2, at1440) : now[i];
        top = std::max({top, now[i], then[i]});
    }
    auto* d = ImGui::GetWindowDrawList();
    float label = 178 * S, w = ImGui::GetContentRegionAvail().x - label - 44 * S, bar = 11 * S,
          rowH = (two ? 38 : 26) * S;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    for (int i = 0; i < n; i++) {
        auto& t = kGameTests[i];
        ImGui::PushID(i);
        auto p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("game", {ImGui::GetContentRegionAvail().x, rowH});
        bool over = ImGui::IsItemHovered();
        if (over) {
            d->AddRectFilled({p.x - 8 * S, p.y}, {p.x + ImGui::GetItemRectSize().x + 8 * S, p.y + rowH}, kUp, 6 * S);
            auto s = std::string(t.name) + ", " + t.settings + " settings\nNow: about " +
                     std::to_string((int)std::lround(now[i])) + " FPS";
            if (two)
                s += "\nWith the upgrade: about " + std::to_string((int)std::lround(then[i])) + " FPS (" +
                     Gain(then[i] / now[i] - 1) + ")";
            ImGui::SetTooltip("%s", s.c_str());
        }
        d->AddText(body, 16 * S, {p.x, p.y + rowH / 2 - 11 * S}, kText, t.name);
        auto one = [&](const char* id, float v, float y, ImU32 col, ImU32 text) {
            float len = Ease(ImGui::GetID(id), v / top, 9) * w;
            float x = p.x + label;
            d->AddRectFilled({x, y}, {x + std::max(len, 2.f), y + bar}, col, 4 * S, ImDrawFlags_RoundCornersRight);
            auto s = std::to_string((int)std::lround(v));
            d->AddText(bold, 14 * S, {x + len + 8 * S, y + bar / 2 - 9.5f * S}, text, s.c_str());
        };
        if (two) {
            one("a", now[i], p.y + 6 * S, kNow, kMuted);
            one("b", then[i], p.y + 8 * S + bar, kThen, kText);
        } else
            one("a", now[i], p.y + rowH / 2 - bar / 2, kNow, kText);
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
}

struct Offer {
    PartKind kind;
    std::string name, detail, gain, search;
    int floor = 0;
};

// One part: what it is, what you'd gain, and shop links. Returns true when its button is clicked.
static bool PartRow(const Offer& o, bool comparable, bool comparing) {
    ImGui::PushID(o.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    Text(o.name.c_str(), kText, bold);
    ImGui::PushFont(nullptr, 14);
    ImGui::PushTextWrapPos(0);
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextUnformatted(o.detail.c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::TableNextColumn();
    Text(o.gain.c_str(), o.gain[0] == '+' ? kGreen : kMuted, bold, 15);
    ImGui::TableNextColumn();
    bool first = true;
    for (auto& l : ShopLinks(o.kind, o.search, o.floor)) {
        if (!first) ImGui::SameLine(0, 14 * S);
        first = false;
        if (Link(l.shop)) Open(W(l.url));
    }
    ImGui::TableNextColumn();
    bool hit = comparable && Button(comparing ? "On graph" : "Compare", comparing, 100 * S);
    ImGui::PopID();
    return hit;
}

static std::vector<Offer> MemoryOffers(const Rig& r, bool mine, const Cpu& cpu, std::string& note) {
    std::string ddr = mine ? r.ddr : "";
    if (!mine) {
        std::string s = cpu.socket;
        ddr = s == "AM5" || s == "LGA1851" ? "DDR5" : s == "LGA1700" ? "" : "DDR4";
        if (ddr.empty()) note = "LGA1700 motherboards take either DDR4 or DDR5, never both. Check yours first.";
    }
    if (ddr.starts_with("LPDDR")) {
        note = "Your memory is soldered to the motherboard, so it can't be upgraded.";
        return {};
    }
    if (mine && ddr != "DDR4" && ddr != "DDR5") {
        note = ddr.empty() ? "Your PC doesn't say what kind of memory it uses."
                           : ddr + " is an older type of memory. A newer PC would be better value.";
        return {};
    }
    if (mine && r.memoryGb >= 32) {
        note = "You have " + std::to_string(r.memoryGb) + " GB, which is plenty for games.";
        return {};
    }
    bool so = mine && r.sodimm;
    std::vector<Offer> o;
    auto add = [&](const char* type, int each) {
        std::string speed = !strcmp(type, "DDR4") ? "3200" : so ? "5600" : "6000";
        std::string size = std::to_string(each * 2) + "GB (2 x " + std::to_string(each) + "GB) " + type + "-" + speed;
        std::string detail = so ? "Laptop size (SODIMM)." : "Desktop size (DIMM).";
        if (mine && r.sticks)
            detail += r.slots && r.sticks >= r.slots ? " Replaces the memory you have, as every slot is in use."
                                                     : " Best used instead of what you have, so the sticks match.";
        o.push_back({PartKind::Memory, size, detail, each * 2 >= 32 ? "Room for more" : "Smoother",
                     std::to_string(each * 2) + "GB 2x" + std::to_string(each) + "GB " + type + " " + speed +
                         (so ? " SODIMM" : " DIMM"),
                     each * 2 >= 32 ? 50 : 25});
    };
    for (auto* t : {"DDR4", "DDR5"})
        if (ddr.empty() || ddr == t) {
            if (!mine || r.memoryGb < 16) add(t, 8);
            add(t, 16);
        }
    if (mine) note = "You have " + std::to_string(r.memoryGb) + " GB. More stops stutter when games run out of memory.";
    return o;
}

void Upgrades(App& a) {
    Heading("Upgrades", "Parts that fit your PC, what you'd gain in games, and where to buy them new.");
    auto& r = a.rig;
    static int wantCpu = -1, wantGpu = -1, seenCpu = -2, seenGpu = -2, res = 0, part = 0;
    static bool auto1 = true;

    BeginCard("rig");
    float gap = ImGui::GetStyle().ItemSpacing.x, half = (ImGui::GetContentRegionAvail().x - gap) / 2;
    float top = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    Text("Processor", kMuted, nullptr, 15);
    if (Picker("##cpu", kCpus, &a.rigCpu, r.cpuName, half) && r.laptop) {
        // A desktop processor needs a desktop graphics card beside it, and the other way round
        if (a.rigCpu >= 0 && a.rigGpu < 0)
            for (int i = 0; i < (int)kGpus.size(); i++)
                if (!strcmp(kGpus[i].name, "RTX 3060")) a.rigGpu = i;
        if (a.rigCpu < 0) a.rigGpu = -1;
    }
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::SetCursorPosY(top);
    ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0;  // or the label lines up with the box beside it
    ImGui::BeginGroup();
    Text("Graphics card", kMuted, nullptr, 15);
    if (Picker("##gpu", kGpus, &a.rigGpu, r.gpuName, half) && r.laptop) {
        if (a.rigGpu >= 0 && a.rigCpu < 0)
            for (int i = 0; i < (int)kCpus.size(); i++)
                if (!strcmp(kCpus[i].name, "i5-12400F")) a.rigCpu = i;
        if (a.rigGpu < 0) a.rigCpu = -1;
    }
    ImGui::EndGroup();
    bool mine = a.rigCpu < 0, laptop = r.laptop && mine;
    Cpu cpu = mine ? r.cpu : kCpus[a.rigCpu];
    Gpu gpu = a.rigGpu < 0 ? r.gpu : kGpus[a.rigGpu];
    if (laptop)
        Wrapped(
            "This is a laptop, so its processor and graphics chip are built in and can't be swapped. Memory usually "
            "can. To plan for a desktop, choose its parts above.",
            kAmber);
    else if (mine && !cpu.score)
        Wrapped("Nightsweep doesn't have test results for your processor. Choose the closest one above.", kAmber);
    else if (!gpu.score)
        Wrapped("Nightsweep doesn't have test results for your graphics. Choose the closest one above.", kAmber);
    else {
        auto t = std::string("Socket ") + cpu.socket;
        if (mine && !r.board.empty()) t += ", motherboard " + r.board;
        Text(t.c_str(), kMuted, nullptr, 15);
    }
    EndCard();

    auto cpus = laptop ? std::vector<const Cpu*>{} : CpuUpgrades(cpu, mine ? r.board : "");
    auto gpus = laptop ? std::vector<const Gpu*>{} : GpuUpgrades(gpu);
    bool q = res == 1;
    if (seenCpu != a.rigCpu || seenGpu != a.rigGpu || auto1) {  // a different PC: start with its most useful upgrade
        seenCpu = a.rigCpu;
        seenGpu = a.rigGpu;
        auto1 = false;
        wantCpu = wantGpu = -1;
        float best = .03f;
        if (cpu.score && gpu.score) {
            if (!cpus.empty())
                if (float g = AverageGain(cpu, gpu, *cpus[0], gpu, q); g > best) {
                    best = g;
                    wantCpu = int(cpus[0] - kCpus.data());
                }
            for (auto* name : {"RTX 5060", "RX 9070", "RTX 5090"}) {  // the first sensible step up, not the priciest
                auto x = std::find_if(gpus.begin(), gpus.end(), [&](auto* g) { return !strcmp(g->name, name); });
                if (x == gpus.end()) continue;
                if (AverageGain(cpu, gpu, cpu, **x, q) > best) {
                    wantGpu = int(*x - kGpus.data());
                    wantCpu = -1;
                }
                break;
            }
            part = laptop ? 2 : wantGpu >= 0 ? 1 : 0;
        }
        if (laptop) part = 2;
    }

    if (cpu.score && gpu.score) {
        Cpu c2 = wantCpu >= 0 ? kCpus[wantCpu] : cpu;
        Gpu g2 = wantGpu >= 0 ? kGpus[wantGpu] : gpu;
        bool two = wantCpu >= 0 || wantGpu >= 0;
        BeginCard("fps");
        float y = ImGui::GetCursorPosY();
        Text(two ? (Gain(AverageGain(cpu, gpu, c2, g2, q)) + " on average").c_str() : "Estimated FPS in games", kText,
             head, 24);
        ImGui::SameLine();
        Right(196 * S);
        ImGui::SetCursorPosY(y);
        if (Button("1080p", !q, 92 * S)) res = 0;
        ImGui::SameLine(0, 8 * S);
        if (Button("1440p", q, 92 * S)) res = 1;
        Key("Now", kNow);
        if (two) {
            std::string t = "With ";
            if (wantCpu >= 0) t += c2.name;
            if (wantCpu >= 0 && wantGpu >= 0) t += " and ";
            if (wantGpu >= 0) t += g2.name;
            ImGui::SameLine(0, 24 * S);
            Key(t.c_str(), kThen);
        }
        Chart(cpu, gpu, c2, g2, two, q);
        ImGui::PushFont(nullptr, 14);
        Wrapped(laptop ? "Rough estimates in FPS, worked out from published tests of similar parts. Laptops vary more."
                       : "Estimates in FPS, worked out from TechSpot and Tom's Hardware tests. Your results will vary "
                         "with settings, memory and game updates.");
        ImGui::PopFont();
        EndCard();
    }

    static const char* names[] = {"Processors", "Graphics cards", "Memory", "Storage"};
    Tabs(names, 4, &part);
    BeginCard("parts");
    std::vector<Offer> offers;
    std::vector<int> index;
    std::string note;
    if (part == 0) {
        if (laptop)
            note = "Your laptop's processor is built in, so there isn't one to buy.";
        else if (cpus.empty())
            note = cpu.score ? "You already have about the fastest gaming processor for this socket. Going further "
                               "means a new motherboard, and usually new memory."
                             : "Choose your processor above to see what fits.";
        else
            note =
                "These use the same socket. Before you buy, check the exact model is on your motherboard maker's "
                "supported list, and update the BIOS first if it says to.";
        for (auto* c : cpus) {
            bool x3d = strstr(c->name, "X3D");
            std::string brand = strstr(c->name, "Ryzen") ? "AMD " : "Intel Core ";
            offers.push_back({PartKind::Processor, brand + c->name,
                              x3d ? "Extra cache, which suits games. Fits " + std::string(c->socket) + "."
                                  : "Fits " + std::string(c->socket) + ".",
                              gpu.score ? Gain(AverageGain(cpu, gpu, *c, gpu, q)) : "", brand + c->name,
                              PriceFloor(*c)});
            index.push_back(int(c - kCpus.data()));
        }
    } else if (part == 1) {
        if (laptop)
            note = "Your laptop's graphics chip is built in, so there isn't one to buy.";
        else if (gpus.empty())
            note = "Nothing on sale would be much faster than your card.";
        else
            note =
                "These fit any desktop with a full-size PCI Express slot. Windows can't see your power supply or "
                "case, so check both.";
        if (gpus.size() > 1 && cpu.score && gpu.score) {
            const Gpu* mid = nullptr;
            for (auto* g : gpus)
                if (!strcmp(g->name, "RTX 5060")) mid = g;
            if (mid && AverageGain(cpu, *mid, cpu, *gpus[0], q) < .2f)
                note += " Your processor holds the fastest cards back, so a mid-range one gets you most of the gain.";
        }
        for (auto* g : gpus) {
            std::string brand = strstr(g->name, "Arc")   ? "Intel "
                                : strstr(g->name, "RX ") ? "AMD Radeon "
                                                         : "NVIDIA GeForce ";
            offers.push_back({PartKind::Graphics, brand + g->name,
                              "Needs a power supply of about " + std::to_string(g->watts) + " W or more.",
                              cpu.score && gpu.score ? Gain(AverageGain(cpu, gpu, cpu, *g, q)) : "", g->name,
                              g->floor});
            index.push_back(int(g - kGpus.data()));
        }
    } else if (part == 2) {
        offers = MemoryOffers(r, mine, cpu, note);
        if (laptop && !offers.empty()) note += " Check your laptop maker's limit before buying.";
    } else {
        note = mine && r.hardDrive
                   ? "Windows is on a hard drive. Moving it to an SSD is the biggest everyday speed-up "
                     "you can buy."
                   : "An SSD won't raise your FPS, but it gives you room for games and shortens loading.";
        note += " NVMe drives need a free M.2 slot, which Windows can't check for you.";
        for (auto* s : {"1TB", "2TB"})
            offers.push_back({PartKind::Drive, std::string(s) + " NVMe SSD", "Fits an M.2 slot.", "Faster loading",
                              std::string(s) + " NVMe M.2 SSD", !strcmp(s, "1TB") ? 40 : 75});
        offers.push_back({PartKind::Drive, "1TB SATA SSD",
                          "Works in nearly any desktop, and laptops with a 2.5-inch bay.", "Faster loading",
                          "1TB SATA SSD 2.5", 35});
    }
    Wrapped(note.c_str());
    if (!offers.empty() && ImGui::BeginTable("offers", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("part", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("gain", ImGuiTableColumnFlags_WidthFixed, 120 * S);
        ImGui::TableSetupColumn("shops", ImGuiTableColumnFlags_WidthFixed, 262 * S);
        ImGui::TableSetupColumn("compare", ImGuiTableColumnFlags_WidthFixed, 104 * S);
        for (size_t i = 0; i < offers.size(); i++) {
            int* want = part == 0 ? &wantCpu : &wantGpu;
            bool can = part < 2 && cpu.score && gpu.score;
            bool on = can && *want == index[i];
            if (PartRow(offers[i], can, on)) *want = on ? -1 : index[i];
        }
        ImGui::EndTable();
    }
    ImGui::PushFont(nullptr, 14);
    Wrapped(
        "Links open in your browser and only include the part's name. Cheapest isn't always safest, so check the "
        "seller's rating and that the listing is for the part itself.");
    ImGui::PopFont();
    EndCard();
}
