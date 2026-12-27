#include "library.h"
#include <algorithm>
#include <filesystem>
namespace fs = std::filesystem;

std::wstring SteamFolder() { return RegText(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath").value_or(L""); }

static std::vector<fs::path> Folders(const fs::path& in) {
    std::vector<fs::path> v;
    std::error_code e, e2;
    for (fs::directory_iterator i(in, fs::directory_options::skip_permission_denied, e), end; !e && i != end;
         i.increment(e))
        if (i->is_directory(e2)) v.push_back(i->path());
    return v;
}

std::vector<FoundWall> GameArt(const std::wstring& steam) {
    std::vector<FoundWall> v;
    std::error_code e;
    if (steam.empty()) return v;
    auto cache = fs::path(steam).make_preferred() / L"appcache" / L"librarycache";
    for (auto& g : SteamGames(steam)) {
        auto id = g.uninstall.substr(g.uninstall.rfind(L'/') + 1);
        std::vector<fs::path> places{cache / id / L"library_hero.jpg", cache / (id + L"_library_hero.jpg")};
        for (auto& d : Folders(cache / id)) places.push_back(d / L"library_hero.jpg");  // Steam has moved it over time
        for (auto& p : places)
            if (fs::is_regular_file(p, e)) {
                v.push_back({g.name, p.wstring()});
                break;
            }
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.name < b.name; });
    return v;
}
