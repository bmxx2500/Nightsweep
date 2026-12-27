// Big files, copies, folder sizes, old downloads, empty folders and broken shortcuts.
#include "../pages.h"

#include <imgui_internal.h>
#include <shlwapi.h>

#include <algorithm>

using namespace ui;

static const ImU32 kKinds[KindCount] = {Hex(0x8A4DFF), Hex(0xD15ADB), Hex(0x5B8DEF), Hex(0xF2BD55),
                                        Hex(0xEF7D57), Hex(0x4FC3A1), Hex(0x6B6080)};

static void Drop(App& a, std::vector<std::wstring> gone) {  // forget files that have moved
    std::sort(gone.begin(), gone.end());
    auto out = [&](const auto& f) { return std::binary_search(gone.begin(), gone.end(), f.path); };
    std::erase_if(a.files.big, out);
    std::erase_if(a.downloads, out);
    std::erase_if(a.shortcuts, out);
    for (auto& c : a.files.copies) std::erase_if(c, out);
    std::erase_if(a.files.copies, [](auto& c) { return c.size() < 2; });
}

static std::vector<std::string> Names(const std::vector<std::wstring>& v) {
    std::vector<std::string> o;
    for (auto& x : v) {
        if (o.size() >= 300) break;
        o.push_back(U8(x));
    }
    return o;
}

static uint64_t SizeOf(const std::vector<std::pair<std::wstring, uint64_t>>& v, const std::vector<std::wstring>& gone) {
    uint64_t n = 0;
    for (auto& [p, s] : v)
        if (std::find(gone.begin(), gone.end(), p) != gone.end()) n += s;
    return n;
}

using Picked = std::vector<std::pair<std::wstring, uint64_t>>;

static std::vector<std::wstring> Paths(const Picked& v) {
    std::vector<std::wstring> o;
    for (auto& x : v) o.push_back(x.first);
    return o;
}

static void RecycleNow(App& a, Picked v, size_t important) {
    a.Start("Moving files", [&a, v, important](std::stop_token) {
        auto gone = Recycle(Paths(v), a.wnd);
        std::lock_guard l(a.m);
        if (!gone.empty())
            a.Log({0, "Moved to Recycle Bin", Plural(gone.size(), "file"), SizeOf(v, gone), gone.size(),
                   v.size() - gone.size(), important ? "after a warning about important files" : "", Names(gone)});
        bool none = gone.empty(), some = gone.size() < v.size();
        auto n = gone.size();
        Drop(a, std::move(gone));
        a.Say(none ? "Nothing was moved. The files may be in use or protected by Windows."
                   : "Moved " + Plural(n, "file") + " to the Recycle Bin." +
                         (some ? " The rest were in use or protected." : ""),
              none);
    });
}

static void AskRecycle(App& a, const Picked& v, size_t important) {
    std::string t;
    uint64_t size = 0;
    size_t cloud = 0;
    for (size_t i = 0; i < v.size(); i++) {
        if (i < 6) t += "•  " + U8(PathFindFileNameW(v[i].first.c_str())) + "\n";
        size += v[i].second;
        cloud += InOneDrive(v[i].first);
    }
    if (v.size() > 6) t += "and " + Count(v.size() - 6) + " more\n";
    t += "\nYou can restore them from there. The " + Bytes(size) + " is freed once you empty the bin.";
    if (cloud)
        t += "\n\n" + Plural(cloud, "file") + (cloud == 1 ? " is" : " are") + " in OneDrive, so deleting removes " +
             (cloud == 1 ? "it" : "them") + " from your other devices too.";
    a.ask = Confirm{"Move " + Plural(v.size(), "file") + " to the Recycle Bin?", t, "Move to Recycle Bin", false,
                    [&a, v, important] { RecycleNow(a, v, important); }};
}

static void MoveTo(App& a, Picked v) {
    a.Start("Moving files", [&a, v](std::stop_token) {
        auto to = PickFolder(a.wnd);
        if (to.empty()) return;
        auto gone = MoveFiles(Paths(v), to, a.wnd);
        std::lock_guard l(a.m);
        if (!gone.empty())
            a.Log({0, "Moved", Plural(gone.size(), "file"), SizeOf(v, gone), gone.size(), v.size() - gone.size(),
                   "to " + U8(to), Names(gone)});
        bool none = gone.empty();
        auto n = gone.size();
        Drop(a, std::move(gone));
        a.Say(none ? "Nothing was moved." : "Moved " + Plural(n, "file") + " to " + U8(to) + ".", none);
    });
}

// Every delete and move starts here. Each important file gets its own question, and keeping it is the easy answer.
struct Risky {
    std::wstring path;
    uint64_t size;
    std::string why;
};

static void AskEach(App& a, Picked ok, std::vector<Risky> check, size_t at, size_t agreed, bool move) {
    if (at == check.size()) {
        if (ok.empty())
            a.Say("Nothing was " + std::string(move ? "moved" : "deleted") + ". Your important files are safe.");
        else if (move)
            MoveTo(a, ok);
        else
            AskRecycle(a, ok, agreed);
        return;
    }
    auto& f = check[at];
    std::string verb = move ? "move" : "delete", name = U8(PathFindFileNameW(f.path.c_str()));
    Confirm c;
    c.title = "Hey, this is important";
    c.text = (check.size() > 1 ? "File " + std::to_string(at + 1) + " of " + std::to_string(check.size()) + ": " : "") +
             name + "\n" + U8(f.path.substr(0, f.path.rfind(L'\\'))) + "\n\nAre you sure you want to " + verb + " " +
             name + "?";
    c.why = f.why;
    c.danger = true;
    c.keep = "Keep it";
    c.button = move ? "Move it" : "Delete it";
    c.no = [=, &a] { AskEach(a, ok, check, at + 1, agreed, move); };
    c.yes = [=, &a] {
        auto more = ok;
        more.push_back({check[at].path, check[at].size});
        AskEach(a, more, check, at + 1, agreed + 1, move);
    };
    if (check.size() - at > 1) {
        c.others = "Keep all important files";
        c.other = [=, &a] { AskEach(a, ok, check, check.size(), agreed, move); };
    }
    a.ask = c;
}

static void Begin(App& a, const Picked& v, bool move) {
    Picked ok;
    std::vector<Risky> check;
    for (auto& [p, size] : v)
        if (auto why = WhyImportant(p))
            check.push_back({p, size, *why});
        else
            ok.push_back({p, size});
    AskEach(a, ok, check, 0, 0, move);
}

void AskDelete(App& a, const std::vector<std::wstring>& files) {
    Picked v;
    for (auto& f : files) {
        WIN32_FILE_ATTRIBUTE_DATA d{};
        GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d);
        v.push_back({f, (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow});
    }
    if (!v.empty()) Begin(a, v, false);
}

static void Footer(App& a, const Picked& pick, bool move) {
    uint64_t size = 0;
    for (auto& p : pick) size += p.second;
    ImGui::BeginDisabled(pick.empty() || a.busy);
    if (Button((pick.empty() ? std::string("Move to Recycle Bin")
                             : "Move " + Plural(pick.size(), "file") + " (" + Bytes(size) + ") to Recycle Bin")
                   .append("###move")
                   .c_str()))
        Begin(a, pick, false);
    if (move) {
        ImGui::SameLine();
        if (Button("Move to another folder…", false)) Begin(a, pick, true);
    }
    ImGui::EndDisabled();
}

static void FileRow(App& a, BigFile& f, bool lock) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(a.busy || lock);
    Check("c", &f.picked);
    ImGui::EndDisabled();
    if (lock && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("One copy always stays");
    ImGui::TableNextColumn();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    auto why = WhyImportant(f.path, false);
    Text(Fit(U8(PathFindFileNameW(f.path.c_str())), w - (why ? 90 * S : 0)).c_str());
    if (why) {
        ImGui::SameLine(0, 10 * S);
        Text("Important", kAmber, nullptr, 14);
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(320 * S);
            ImGui::TextUnformatted(why->c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }
    auto dir = U8(f.path.substr(0, f.path.rfind(L'\\')));
    ImGui::PushFont(nullptr, 14);
    auto dt = Fit(dir, w);
    ImGui::PopFont();
    Text(dt.c_str(), kMuted, nullptr, 14);
    ImGui::PopStyleVar();
    ImGui::TableNextColumn();
    Text(Bytes(f.size).c_str(), kText, bold);
    ImGui::TableNextColumn();
    Text(Ago(f.changed).c_str(), kMuted);
    ImGui::TableNextColumn();
    if (Link("Show")) ShowInFolder(f.path);
}

static float ListHeight(float foot = 54) { return std::max(220 * S, ImGui::GetContentRegionAvail().y - foot * S); }

static void FileList(App& a, std::vector<BigFile>& v, bool sizes) {
    static char find[80];
    static int type = 0, size = 1, age = 0;
    float w = (ImGui::GetContentRegionAvail().x - 3 * 10 * S) / 4;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * S, 10 * S));
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##find", "Search names", find, sizeof find);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    ImGui::Combo("##type", &type, "All types\0Videos\0Pictures\0Music\0Archives\0Installers\0Documents\0Other\0");
    static const uint64_t mb[] = {10, 50, 100, 500, 1024};
    static const int days[] = {0, 183, 365, 730}, dl[] = {30, 90, 183, 365};
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    if (sizes) {
        ImGui::Combo("##size", &size, "Over 10 MB\0Over 50 MB\0Over 100 MB\0Over 500 MB\0Over 1 GB\0");
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(w);
    ImGui::Combo("##age", &age,
                 sizes ? "Any age\0Unchanged 6 months\0Unchanged 1 year\0Unchanged 2 years\0"
                       : "Over 30 days old\0Over 3 months old\0Over 6 months old\0Over 1 year old\0");
    ImGui::PopStyleVar();
    auto q = Lower(W(find));
    std::vector<int> ix;
    for (int i = 0; i < (int)v.size(); i++) {
        auto& f = v[i];
        if ((type && f.kind != type - 1) || (sizes && f.size < mb[size] << 20) ||
            DaysSince(f.changed) < (sizes ? days : dl)[age] ||
            (!q.empty() && Lower(PathFindFileNameW(f.path.c_str())).find(q) == std::wstring::npos))
            continue;
        ix.push_back(i);
    }
    if (ix.empty())
        Text(v.empty() ? "Nothing found here." : "No files match these filters.", kMuted);
    else if (Table("list", {{"##", 26}, {"File", 0}, {"Size", 80}, {"Last changed", 120}, {"##s", 50}}, ListHeight())) {
        ImGuiListClipper c;
        c.Begin((int)ix.size());
        while (c.Step())
            for (int i = c.DisplayStart; i < c.DisplayEnd; i++) {
                ImGui::PushID(ix[i]);
                FileRow(a, v[ix[i]], false);
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    Picked pick;
    for (int i : ix)
        if (v[i].picked) pick.push_back({v[i].path, v[i].size});  // hidden files are never included
    Footer(a, pick, true);
    ImGui::SameLine(0, 18 * S);
    ImGui::BeginDisabled(a.busy || ix.empty());
    bool all = !ix.empty() && pick.size() == ix.size();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S);
    if (Link(all ? "Untick all" : "Tick all shown"))
        for (int i : ix) v[i].picked = !all;
    ImGui::EndDisabled();
}

static void Copies(App& a) {
    if (a.files.copies.empty()) {
        Text("No copies found among your videos, pictures, music, documents and archives over 1 MB.", kMuted);
        return;
    }
    uint64_t extra = 0;
    for (auto& c : a.files.copies) extra += c[0].size * (c.size() - 1);
    Text((Bytes(extra) + " in extra copies. One of each always stays.").c_str(), kMuted);
    ImGui::SameLine();
    Right(ImGui::CalcTextSize("Tick newer copies").x);
    ImGui::BeginDisabled(a.busy);
    if (Link("Tick newer copies"))
        for (auto& c : a.files.copies)
            for (size_t i = 0; i < c.size(); i++) c[i].picked = i > 0;
    ImGui::EndDisabled();
    if (Table("copies", {{"##", 26}, {"Identical files", 0}, {"Size", 80}, {"Last changed", 120}, {"##s", 50}},
              ListHeight())) {
        ImGuiListClipper k;
        std::vector<std::pair<int, int>> rows;
        for (int g = 0; g < (int)a.files.copies.size(); g++)
            for (int i = 0; i < (int)a.files.copies[g].size(); i++) rows.push_back({g, i});
        k.Begin((int)rows.size());
        while (k.Step())
            for (int r = k.DisplayStart; r < k.DisplayEnd; r++) {
                auto [g, i] = rows[r];
                auto& c = a.files.copies[g];
                size_t left = 0;
                for (auto& f : c) left += !f.picked;
                ImGui::PushID(r);
                FileRow(a, c[i], !c[i].picked && left == 1);
                if (g % 2) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, kUp);
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    Picked pick;
    for (auto& c : a.files.copies)
        for (auto& f : c)
            if (f.picked) pick.push_back({f.path, f.size});
    Footer(a, pick, false);
}

static void Empties(App& a) {
    if (a.empties.empty()) {
        Text("No empty folders in Documents, Downloads, Desktop, Pictures, Videos or Music.", kMuted);
        return;
    }
    if (Table("empty", {{"##", 26}, {"Empty folder", 0}, {"##s", 50}}, ListHeight())) {
        ImGuiListClipper c;
        c.Begin((int)a.empties.size());
        while (c.Step())
            for (int i = c.DisplayStart; i < c.DisplayEnd; i++) {
                auto& [p, on] = a.empties[i];
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(a.busy);
                Check("c", &on);
                ImGui::EndDisabled();
                ImGui::TableNextColumn();
                Text(Fit(U8(p), ImGui::GetContentRegionAvail().x).c_str());
                ImGui::TableNextColumn();
                if (Link("Show")) ShowInFolder(p);
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    std::vector<std::wstring> v;
    for (auto& [p, on] : a.empties)
        if (on) v.push_back(p);
    ImGui::BeginDisabled(a.busy || v.empty());
    if (Button((v.empty() ? std::string("Remove folders") : "Remove " + Plural(v.size(), "folder"))
                   .append("###rm")
                   .c_str()))
        a.ask = Confirm{
            "Remove " + Plural(v.size(), "empty folder") + "?",
            "Each one is checked again first, and kept if there's anything inside.", "Remove", false, [&a, v] {
                a.Start("Removing folders", [&a, v](std::stop_token) {
                    std::vector<std::wstring> gone;
                    for (auto& p : v)
                        if (RemoveEmpty(p)) gone.push_back(p);
                    std::lock_guard l(a.m);
                    if (!gone.empty())
                        a.Log({0, "Removed", Plural(gone.size(), "empty folder"), 0, gone.size(),
                               v.size() - gone.size(), "", Names(gone)});
                    std::erase_if(a.empties,
                                  [&](auto& x) { return std::find(gone.begin(), gone.end(), x.first) != gone.end(); });
                    a.Say("Removed " + Plural(gone.size(), "empty folder") + ".", gone.empty());
                });
            }};
    ImGui::EndDisabled();
    ImGui::SameLine(0, 18 * S);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S);
    bool all = v.size() == a.empties.size();
    if (Link(all ? "Untick all" : "Tick all"))
        for (auto& x : a.empties) x.second = !all;
}

static void Shortcuts(App& a) {
    if (a.shortcuts.empty()) {
        Text("No broken shortcuts on your desktop or Start menu.", kMuted);
        return;
    }
    if (Table("lnk", {{"##", 26}, {"Shortcut", 0}, {"##s", 50}}, ListHeight())) {
        int id = 0;
        for (auto& s : a.shortcuts) {
            ImGui::PushID(id++);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(a.busy);
            Check("c", &s.picked);
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            float w = ImGui::GetContentRegionAvail().x;
            auto n = U8(PathFindFileNameW(s.path.c_str()));
            n.resize(n.size() - 4);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            Text(Fit(n, w).c_str(), kText, bold);
            ImGui::PushFont(nullptr, 14);
            auto t = Fit("Missing: " + U8(s.target), w);
            ImGui::PopFont();
            Text(t.c_str(), kMuted, nullptr, 14);
            ImGui::PopStyleVar();
            ImGui::TableNextColumn();
            if (Link("Show")) ShowInFolder(s.path);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    Picked pick;
    for (auto& s : a.shortcuts)
        if (s.picked) pick.push_back({s.path, 0});
    Footer(a, pick, false);
}

static void Folders(App& a) {
    if (!a.foldersDone) {
        Text(a.busy ? "Still measuring every folder. This can take a minute or two."
                    : "Scan again to measure your folders.",
             kMuted);
        return;
    }
    if (a.inside.empty()) a.inside = a.drives.empty() ? L"C:" : a.drives[0].root.substr(0, 2);
    // Where you are, with each part clickable
    for (size_t at = 0, n = 0; at != std::wstring::npos; n++) {
        auto e = a.inside.find(L'\\', at);
        auto part = U8(a.inside.substr(at, e == std::wstring::npos ? e : e - at));
        if (n) {
            ImGui::SameLine(0, 8 * S);
            Text("›", kMuted);
            ImGui::SameLine(0, 8 * S);
        }
        ImGui::PushID((int)n);
        if (e == std::wstring::npos)
            Text(part.c_str(), kText, bold);
        else if (Link(part.c_str())) {
            a.inside.resize(e);
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
        at = e == std::wstring::npos ? e : e + 1;
    }
    if (a.drives.size() > 1)
        for (auto& d : a.drives) {
            ImGui::SameLine(0, 16 * S);
            if (Link(("Go to " + U8(d.root.substr(0, 2))).c_str())) a.inside = d.root.substr(0, 2);
        }
    auto it = a.folders.find(a.inside);
    if (it == a.folders.end()) {
        Text("There are no more folders to show in here.", kMuted);
        return;
    }
    std::wstring go;
    if (Table("folders", {{"Folder", 0}, {"Size", 90}, {"##bar", 220}, {"##s", 50}},
              std::max(220 * S, ImGui::GetContentRegionAvail().y))) {
        int id = 0;
        double top = (double)it->second[0].size;
        for (auto& f : it->second) {
            if (id >= 100) break;
            ImGui::PushID(id++);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            auto name = Fit(U8(f.path.substr(f.path.rfind(L'\\') + 1)), ImGui::GetContentRegionAvail().x);
            if (a.folders.contains(f.path)) {
                if (Link(name.c_str())) go = f.path;
            } else
                Text(name.c_str());
            ImGui::TableNextColumn();
            Text(Bytes(f.size).c_str(), kText, bold);
            ImGui::TableNextColumn();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8 * S);
            Bar(float(f.size / top), kViolet);
            ImGui::TableNextColumn();
            if (Link("Open")) Open(f.path + L"\\");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (!go.empty()) a.inside = go;
}

void Storage(App& a) {
    float top = ImGui::GetCursorPosY();
    Heading("Storage", nullptr);
    float below = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(top);
    Right(170 * S);
    ImGui::BeginDisabled(a.busy);
    if (Button("Delete a file…", false, 170 * S))
        a.Start("Choosing files", [&a](std::stop_token) {
            auto v = PickFiles(a.wnd);
            std::lock_guard l(a.m);
            AskDelete(a, v);
        });
    ImGui::EndDisabled();
    ImGui::SetCursorPosY(below);
    for (auto& d : a.drives) {
        ImGui::PushID(U8(d.root).c_str());
        float u = 1.f - float(d.free) / float(d.total);
        Text((d.label + " (" + U8(d.root.substr(0, 2)) + ")").c_str(), kText, bold);
        ImGui::SameLine();
        auto t = Bytes(d.free) + " free of " + Bytes(d.total);
        Right(ImGui::CalcTextSize(t.c_str()).x);
        Text(t.c_str(), kMuted);
        Bar(u, u > .9f ? kRed : kViolet);
        ImGui::PopID();
    }
    if (!a.filesDone) {
        NeedScan(a, "Scan to find big files and copies in your personal folders.");
        return;
    }
    static const char* names[] = {"Big files",     "Copies",        "Folders",
                                  "Old downloads", "Empty folders", "Broken shortcuts"};
    a.tab = std::min(a.tab, 5);
    Tabs(names, 6, &a.tab);
    if (a.tab == 2) {
        Folders(a);
        return;
    }
    if (a.tab == 1) {
        Copies(a);
        return;
    }
    if (a.tab >= 3) {
        if (!a.extrasDone)
            Text(a.busy ? "Still looking. This fills in when the scan finishes." : "Scan again to check this.", kMuted);
        else if (a.tab == 3)
            FileList(a, a.downloads, false);
        else if (a.tab == 4)
            Empties(a);
        else
            Shortcuts(a);
        return;
    }
    BeginCard("kinds");
    Text((Bytes(a.files.bytes) + " in your personal files").c_str(), kText, bold);
    std::vector<std::pair<double, ImU32>> seg;
    for (int i = 0; i < KindCount; i++) seg.push_back({(double)a.files.kinds[i], kKinds[i]});
    Segments(seg);
    bool first = true;
    for (int i = 0; i < KindCount; i++)
        if (a.files.kinds[i]) {
            auto t = std::string(kKindNames[i]) + "  " + Bytes(a.files.kinds[i]);
            float w = ImGui::CalcTextSize(t.c_str()).x + 18 * S;
            if (!first) {
                ImGui::SameLine(0, 22 * S);
                if (ImGui::GetContentRegionAvail().x < w) ImGui::NewLine();
            }
            first = false;
            auto p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled({p.x, p.y + 6 * S}, {p.x + 11 * S, p.y + 17 * S}, kKinds[i],
                                                      3 * S);
            ImGui::Dummy({12 * S, 0});
            ImGui::SameLine(0, 6 * S);
            Text(t.c_str(), kMuted, nullptr, 15);
        }
    EndCard();
    FileList(a, a.files.big, true);
}
