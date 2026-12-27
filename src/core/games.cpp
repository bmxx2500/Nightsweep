#include "games.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
namespace fs = std::filesystem;

static std::string ReadAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

std::string Quoted(const std::string& t, const std::string& key, size_t from) {
    auto k = t.find("\"" + key + "\"", from);
    if (k == std::string::npos) return {};
    size_t i = t.find_first_not_of(" \t\r\n:", k + key.size() + 2);
    std::string o;
    if (i == std::string::npos) return {};
    if (t[i] != '"') {
        auto e = t.find_first_of(",}\r\n ", i);
        return t.substr(i, e == std::string::npos ? e : e - i);
    }  // a JSON number
    for (i++; i < t.size() && t[i] != '"'; i++) {
        if (t[i] == '\\' && i + 1 < t.size()) i++;
        o += t[i];
    }
    return o;
}

static uint64_t Num(const std::string& s) {
    return s.empty() || s.find_first_not_of("0123456789") != std::string::npos || s.size() > 18 ? 0 : std::stoull(s);
}

static std::vector<fs::path> Files(const fs::path& dir, const wchar_t* ext) {
    std::vector<fs::path> o;
    std::error_code e;
    for (fs::directory_iterator i(dir, fs::directory_options::skip_permission_denied, e), end; !e && i != end;
         i.increment(e))
        if (i->path().extension() == ext) o.push_back(i->path());
    return o;
}

std::vector<std::wstring> SteamLibraries(const std::wstring& steam) {
    std::set<std::wstring> libs;
    if (steam.empty()) return {};
    auto text = ReadAll(fs::path(steam) / L"steamapps" / L"libraryfolders.vdf");
    libs.insert(Lower(fs::path(steam).make_preferred().wstring()));
    for (size_t i = 0; (i = text.find("\"path\"", i)) != std::string::npos; i += 6)
        libs.insert(Lower(fs::path(W(Quoted(text, "path", i))).make_preferred().wstring()));
    return {libs.begin(), libs.end()};
}

std::vector<Game> SteamGames(const std::wstring& steam) {
    std::vector<Game> o;
    std::set<std::wstring> seen;
    auto libs = SteamLibraries(steam);
    for (auto& l : libs)
        for (auto& f : Files(fs::path(l) / L"steamapps", L".acf")) {
            auto t = ReadAll(f);
            auto id = Quoted(t, "appid"), name = Quoted(t, "name");
            if (!Num(id) || name.empty() || id == "228980" || !seen.insert(W(id)).second)
                continue;  // 228980 is Steam's shared files, not a game
            Game g{name, "Steam", l + L"\\steamapps\\common\\" + W(Quoted(t, "installdir")),
                   L"steam://uninstall/" + W(id), Num(Quoted(t, "SizeOnDisk"))};
            if (!g.size)
                for (auto& d : {g.folder, l + L"\\steamapps\\downloading\\" + W(id)})
                    if (!d.ends_with(L'\\'))
                        Walk(d, {}, {}, [&](const FileInfo& x) { g.size += x.size; });  // part-way through a download
            if (auto p = Num(Quoted(t, "LastPlayed"))) g.lastPlayed = p * 10'000'000ull + 116'444'736'000'000'000ull;
            o.push_back(g);
        }
    return o;
}

std::vector<Game> EpicGames(const std::wstring& dir) {
    std::vector<Game> o;
    for (auto& f : Files(dir, L".item")) {
        auto t = ReadAll(f);
        auto name = Quoted(t, "DisplayName"), main = Quoted(t, "MainGameAppName");
        if (name.empty() || (!main.empty() && main != Quoted(t, "AppName")))
            continue;  // extras for a game are not games
        o.push_back({name, "Epic", W(Quoted(t, "InstallLocation")), L"com.epicgames.launcher://store/library",
                     Num(Quoted(t, "InstallSize"))});
    }
    return o;
}

std::vector<Game> Games(std::stop_token st) {
    auto o = SteamGames(RegText(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath").value_or(L""));
    if (auto pd = Env(L"ProgramData"); !pd.empty())
        for (auto& g : EpicGames(pd + L"\\Epic\\EpicGamesLauncher\\Data\\Manifests")) o.push_back(g);
    const std::wstring gog = L"SOFTWARE\\GOG.com\\Games";
    for (auto& k : RegSubkeys(HKEY_LOCAL_MACHINE, gog, KEY_WOW64_32KEY)) {
        auto get = [&](const wchar_t* n) {
            return RegText(HKEY_LOCAL_MACHINE, gog + L"\\" + k, n, KEY_WOW64_32KEY).value_or(L"");
        };
        if (auto n = get(L"gameName"), p = get(L"path"); !n.empty() && p.size() > 3 && get(L"dependsOn").empty()) {
            Game g{U8(n), "GOG", p, L"ms-settings:appsfeatures"};
            Walk(p, st, {}, [&](const FileInfo& f) { g.size += f.size; });
            o.push_back(g);
        }
    }
    std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.size > b.size; });
    return o;
}

std::vector<Program> Programs() {
    std::vector<Program> o;
    std::set<std::string> seen;
    const std::wstring base = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

    struct R {
        HKEY h;
        REGSAM v;
    };

    for (auto r :
         {R{HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY}, R{HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY}, R{HKEY_CURRENT_USER, 0}})
        for (auto& k : RegSubkeys(r.h, base, r.v)) {
            auto key = base + L"\\" + k;
            HKEY h;
            if (RegOpenKeyExW(r.h, key.c_str(), 0, KEY_READ | r.v, &h)) continue;
            auto dw = RegDword(h, nullptr, L"EstimatedSize");
            bool hidden = RegDword(h, nullptr, L"SystemComponent").value_or(0) == 1;
            RegCloseKey(h);
            auto n = RegText(r.h, key, L"DisplayName", r.v).value_or(L"");
            if (n.empty() || hidden || k.starts_with(L"Steam App ") || RegText(r.h, key, L"ParentKeyName", r.v) ||
                !seen.insert(U8(n)).second)
                continue;
            Program p{U8(n), U8(RegText(r.h, key, L"Publisher", r.v).value_or(L"")), uint64_t(dw.value_or(0)) * 1024};
            if (auto d = RegText(r.h, key, L"InstallDate", r.v).value_or(L"");
                d.size() == 8 && d.find_first_not_of(L"0123456789") == std::wstring::npos) {
                SYSTEMTIME t{(WORD)_wtoi(d.substr(0, 4).c_str()), (WORD)_wtoi(d.substr(4, 2).c_str()), 0,
                             (WORD)_wtoi(d.substr(6).c_str())};
                FILETIME f;
                if (SystemTimeToFileTime(&t, &f)) p.days = DaysSince(Ticks(f));
            }
            p.uninstall = RegText(r.h, key, L"UninstallString", r.v).value_or(L"");
            p.root = r.h;
            p.key = key;
            p.view = r.v;
            o.push_back(p);
        }
    std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.size > b.size; });
    return o;
}
